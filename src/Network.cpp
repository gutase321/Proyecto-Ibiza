#include "Network.h"
#include "AppConfig.h"
#include "ConnectivityManager.h"
#include "Logic.h"
#include "StateStorage.h"
#include <Firebase_ESP_Client.h>
#include <WiFi.h>
#include <math.h>
#include <sys/time.h>

namespace {
constexpr char STATE_PATH[] = "/pets/" PET_ID "/state";
constexpr uint64_t VALID_EPOCH_MS = 1600000000000ULL;
constexpr uint64_t MAX_REASONABLE_EPOCH_MS = 4102444800000ULL;
constexpr uint64_t MAX_REASONABLE_UPTIME_MS = 5ULL * 365 * 24 * 60 * 60 * 1000;
constexpr uint64_t MAX_FUTURE_SKEW_MS = 24ULL * 60 * 60 * 1000;
constexpr double MAX_EXACT_JSON_INTEGER = 9007199254740991.0;
constexpr int64_t MAX_DIAPER_REMAINING_MS = 30LL * 24 * 60 * 60 * 1000;
constexpr uint32_t LOCAL_CHECKPOINT_MS = 5UL * 60 * 1000;
constexpr uint32_t FIREBASE_RETRY_MS = 5000;

ConnectivityManager connectivity;
FirebaseData fbdo;
FirebaseData streamData;
FirebaseAuth auth;
FirebaseConfig firebaseConfig;

bool firebaseStarted = false;
bool streamStarted = false;
bool initialSyncComplete = false;
bool clockConfigured = false;
bool previouslyConnected = false;
uint32_t lastFirebaseAttempt = 0;
uint32_t lastCheckpoint = 0;
uint32_t lastFirebaseOperationAttempt = 0;
bool firebaseOperationAttempted = false;
std::atomic_uint32_t localSaveGeneration{0};
std::atomic_uint32_t persistedLocalGeneration{0};
std::atomic_bool uiWifiConnected{false};
std::atomic<StartupResolutionState> startupResolution{StartupResolutionState::RESOLVING};
uint32_t nextLocalSaveAttempt = 0;
uint32_t localRevisionCounter = 0;

bool runtimeStatusInitialized = false;
bool lastWifiConnected = false;
bool lastPortalActive = false;
bool lastFirebaseReady = false;
uint32_t lastPeriodicStatus = 0;
int lastTokenStatus = -1;
bool tokenRefreshInProgress = false;
bool rtdbConnected = false;
uint64_t lastSentActionId = 0;
uint64_t lastReceivedActionId = 0;
String lastUploadError;
String lastDownloadError;
String lastStreamError;

void markStartupOfflineReady() {
    StartupResolutionState expected = StartupResolutionState::RESOLVING;
    if (startupResolution.compare_exchange_strong(expected, StartupResolutionState::OFFLINE_READY)) {
        Serial.println("Inicio: estado local habilitado en modo offline");
    }
}

void markStartupOnlineReady() {
    const StartupResolutionState previous = startupResolution.exchange(StartupResolutionState::ONLINE_READY);
    if (previous != StartupResolutionState::ONLINE_READY) {
        Serial.println("Inicio: comparacion local/remota completada");
    }
}

void reportTokenError(const char *message, int code) {
    String error = message ? message : "";
    error.toUpperCase();
    if (error.indexOf("INVALID_LOGIN_CREDENTIALS") >= 0) {
        Serial.printf("Firebase: autenticacion fallida - usuario o contrasena incorrectos (codigo %d)\n", code);
    } else if (error.indexOf("INVALID_PASSWORD") >= 0) {
        Serial.printf("Firebase: autenticacion fallida - contrasena incorrecta (codigo %d)\n", code);
    } else if (error.indexOf("EMAIL_NOT_FOUND") >= 0 || error.indexOf("INVALID_EMAIL") >= 0 ||
               error.indexOf("USER_DISABLED") >= 0) {
        Serial.printf("Firebase: autenticacion fallida - usuario incorrecto o deshabilitado (codigo %d)\n", code);
    } else if (error.indexOf("API_KEY_INVALID") >= 0 || error.indexOf("INVALID_API_KEY") >= 0) {
        Serial.printf("Firebase: autenticacion fallida - API Key incorrecta (codigo %d)\n", code);
    } else {
        Serial.printf("Firebase: autenticacion fallida (codigo %d): %s\n", code,
                      message && message[0] ? message : "sin detalle");
    }
}

void firebaseTokenStatusCallback(TokenInfo info) {
    const int currentStatus = (int)info.status;
    if (currentStatus == lastTokenStatus) return;
    lastTokenStatus = currentStatus;

    switch (info.status) {
    case token_status_on_request:
    case token_status_on_initialize:
        Serial.println("Firebase: esperando autenticacion");
        break;
    case token_status_on_refresh:
        tokenRefreshInProgress = true;
        Serial.println("Firebase: renovando token");
        break;
    case token_status_ready:
        if (tokenRefreshInProgress) {
            Serial.println("Firebase: token renovado");
            tokenRefreshInProgress = false;
        } else {
            Serial.println("Firebase: autenticacion correcta");
        }
        break;
    case token_status_error:
        reportTokenError(info.error.message.c_str(), info.error.code);
        markStartupOfflineReady();
        break;
    default:
        break;
    }
}

void markRtdbConnected() {
    if (!rtdbConnected) {
        rtdbConnected = true;
        Serial.println("Firebase: conectado a RTDB");
    }
}

void reportRtdbFailure(const char *operation, const String &reason, String &lastError) {
    if (lastError == reason) return;
    lastError = reason;
    rtdbConnected = false;
    String upper = reason;
    upper.toUpperCase();
    if (upper.indexOf("PERMISSION_DENIED") >= 0 || upper.indexOf("PERMISSION DENIED") >= 0) {
        Serial.printf("Firebase: %s - reglas RTDB rechazaron la operacion: %s\n", operation, reason.c_str());
    } else if (upper.indexOf("HOST") >= 0 || upper.indexOf("DNS") >= 0 ||
               upper.indexOf("NOT FOUND") >= 0 || upper.indexOf("BAD REQUEST") >= 0) {
        Serial.printf("Firebase: %s - URL de RTDB incorrecta o inaccesible: %s\n", operation, reason.c_str());
    } else {
        Serial.printf("Firebase: %s: %s\n", operation, reason.c_str());
    }
}

bool firebaseIsReadyNow() {
    return connectivity.connected() && firebaseStarted && Firebase.ready();
}

void updateRuntimeDiagnostics() {
    const bool wifiConnected = connectivity.connected();
    const bool portalActive = connectivity.portalActive();
    const bool firebaseReady = firebaseIsReadyNow();

    if (!runtimeStatusInitialized || wifiConnected != lastWifiConnected) {
        Serial.printf("CAMBIO WiFi = %s\n", wifiConnected ? "CONECTADO" : "DESCONECTADO");
        lastWifiConnected = wifiConnected;
    }
    if (!runtimeStatusInitialized || portalActive != lastPortalActive) {
        Serial.printf("CAMBIO Portal = %s\n", portalActive ? "ABIERTO" : "CERRADO");
        lastPortalActive = portalActive;
    }
    if (!runtimeStatusInitialized || firebaseReady != lastFirebaseReady) {
        Serial.printf("CAMBIO Firebase = %s\n", firebaseReady ? "LISTO" : "NO LISTO");
        lastFirebaseReady = firebaseReady;
    }
    runtimeStatusInitialized = true;

    const uint32_t now = millis();
    if ((uint32_t)(now - lastPeriodicStatus) >= 10000) {
        lastPeriodicStatus = now;
        const String ip = wifiConnected ? WiFi.localIP().toString()
                                        : (portalActive ? WiFi.softAPIP().toString() : String("0.0.0.0"));
        const int32_t rssi = wifiConnected ? WiFi.RSSI() : 0;
        Serial.printf("STATUS WiFi=%s IP=%s RSSI=%ld Portal=%s Firebase=%s\n",
                      wifiConnected ? "CONECTADO" : "DESCONECTADO", ip.c_str(), (long)rssi,
                      portalActive ? "SI" : "NO", firebaseReady ? "LISTO" : "NO LISTO");
    }
}

uint32_t deviceId() {
    const uint64_t mac = ESP.getEfuseMac();
    uint32_t id = (uint32_t)mac ^ (uint32_t)(mac >> 32);
    return id == 0 ? 1 : id;
}

uint64_t actionId(const BabyState &value) {
    return ((uint64_t)value.revisionDevice << 32) | value.revisionSequence;
}

int compareRevision(const BabyState &left, const BabyState &right) {
    if (left.revisionTimestamp != right.revisionTimestamp) return left.revisionTimestamp > right.revisionTimestamp ? 1 : -1;
    if (left.revisionSequence != right.revisionSequence) return left.revisionSequence > right.revisionSequence ? 1 : -1;
    if (left.revisionDevice != right.revisionDevice) return left.revisionDevice > right.revisionDevice ? 1 : -1;
    return 0;
}

bool validRevision(const BabyState &value) {
    return value.revisionTimestamp > 0 && value.revisionSequence > 0 && value.revisionDevice > 0;
}

void advanceRevision(BabyState &value) {
    const uint64_t now = getNowMs();
    const uint64_t previousTimestamp = value.revisionTimestamp;
    value.revisionTimestamp = max(now, previousTimestamp);
    const uint32_t sequenceBase = max(localRevisionCounter, value.revisionSequence);
    const bool counterWrapped = sequenceBase == UINT32_MAX;
    localRevisionCounter = counterWrapped ? 1 : sequenceBase + 1U;
    value.revisionSequence = localRevisionCounter;
    if (counterWrapped && value.revisionTimestamp <= previousTimestamp) {
        value.revisionTimestamp = previousTimestamp + 1ULL;
    }
    value.revisionDevice = deviceId();
    value.lastRemoteActId = actionId(value);
}

bool validTimestamp(uint64_t value, bool allowZero = false) {
    if (value == 0) return allowZero;
    if (value < VALID_EPOCH_MS) return value <= MAX_REASONABLE_UPTIME_MS;
    const uint64_t now = getNowMs();
    if (now < VALID_EPOCH_MS) return value <= MAX_REASONABLE_EPOCH_MS;
    return value <= now + MAX_FUTURE_SKEW_MS;
}

bool readNumber(FirebaseJson &json, const char *key, double &out) {
    FirebaseJsonData data;
    json.get(data, key);
    if (!data.success) return false;
    out = data.to<double>();
    return isfinite(out);
}

bool readBool(FirebaseJson &json, const char *key, bool &out) {
    FirebaseJsonData data;
    json.get(data, key);
    if (!data.success) return false;
    out = data.to<bool>();
    return true;
}

uint32_t stableStringId(const String &text) {
    uint32_t hash = 2166136261UL;
    for (size_t i = 0; i < text.length(); ++i) {
        hash ^= (uint8_t)text[i];
        hash *= 16777619UL;
    }
    return hash == 0 ? 1 : hash;
}

void stateToJson(const BabyState &snapshot, FirebaseJson &json) {
    json.set("birth", (double)snapshot.birthTime);
    json.set("full", snapshot.fullness);
    json.set("happ", snapshot.happiness);
    json.set("slp", snapshot.sleep);
    json.set("isSlp", snapshot.isSleeping);
    json.set("lstFd", (double)snapshot.lastFeedTime);
    json.set("lstPt", (double)snapshot.lastPetTime);
    json.set("dirty", snapshot.isDiaperDirty);
    json.set("dprRmn", (double)snapshot.diaperAwakeTimeRemaining);
    json.set("lstDpr", (double)snapshot.lastDiaperChangeTime);
    json.set("lstUpd", (double)snapshot.lastUpdateTime);
    json.set("revTs", (double)snapshot.revisionTimestamp);
    json.set("revSeq", snapshot.revisionSequence);
    json.set("revDev", snapshot.revisionDevice);
    json.set("actor", WiFi.macAddress());
    char actIdText[18];
    snprintf(actIdText, sizeof(actIdText), "%08lX%08lX",
             (unsigned long)snapshot.revisionDevice, (unsigned long)snapshot.revisionSequence);
    json.set("actId", actIdText);
}

bool jsonToValidatedState(FirebaseJson &json, const BabyState &base, BabyState &target) {
    target = base;
    double birth, fullness, happiness, sleep, lastFeed, lastPet;
    double diaperRemaining, lastDiaper, lastUpdate;
    bool sleeping, dirty;
    if (!readNumber(json, "birth", birth) || !readNumber(json, "full", fullness) ||
        !readNumber(json, "happ", happiness) || !readNumber(json, "slp", sleep) ||
        !readBool(json, "isSlp", sleeping) || !readNumber(json, "lstFd", lastFeed) ||
        !readNumber(json, "lstPt", lastPet) || !readBool(json, "dirty", dirty) ||
        !readNumber(json, "dprRmn", diaperRemaining) || !readNumber(json, "lstDpr", lastDiaper) ||
        !readNumber(json, "lstUpd", lastUpdate)) {
        Serial.println("Firebase: estado ignorado; faltan campos obligatorios");
        return false;
    }

    if (fullness < 0 || fullness > 100 || happiness < 0 || happiness > 100 || sleep < 0 || sleep > 100 ||
        birth < 0 || birth > MAX_EXACT_JSON_INTEGER ||
        lastFeed < 0 || lastFeed > MAX_EXACT_JSON_INTEGER ||
        lastPet < 0 || lastPet > MAX_EXACT_JSON_INTEGER ||
        lastDiaper < 0 || lastDiaper > MAX_EXACT_JSON_INTEGER ||
        lastUpdate < 0 || lastUpdate > MAX_EXACT_JSON_INTEGER ||
        floor(birth) != birth || floor(lastFeed) != lastFeed || floor(lastPet) != lastPet ||
        floor(lastDiaper) != lastDiaper || floor(lastUpdate) != lastUpdate ||
        diaperRemaining < -MAX_DIAPER_REMAINING_MS || diaperRemaining > MAX_DIAPER_REMAINING_MS) {
        Serial.println("Firebase: estado ignorado; valores fuera de rango");
        return false;
    }

    const uint64_t birthMs = (uint64_t)birth;
    const uint64_t feedMs = (uint64_t)lastFeed;
    const uint64_t petMs = (uint64_t)lastPet;
    const uint64_t diaperMs = (uint64_t)lastDiaper;
    const uint64_t updateMs = (uint64_t)lastUpdate;
    if (!validTimestamp(birthMs) || !validTimestamp(feedMs, true) || !validTimestamp(petMs, true) ||
        !validTimestamp(diaperMs) || !validTimestamp(updateMs)) {
        Serial.println("Firebase: estado ignorado; timestamps no razonables");
        return false;
    }
    if (birthMs > updateMs + MAX_FUTURE_SKEW_MS) {
        Serial.println("Firebase: estado ignorado; nacimiento posterior a la actualizacion");
        return false;
    }

    target.birthTime = birthMs;
    target.fullness = (float)fullness;
    target.happiness = (float)happiness;
    target.sleep = (float)sleep;
    target.isSleeping = sleeping;
    target.lastFeedTime = feedMs;
    target.lastPetTime = petMs;
    target.isDiaperDirty = dirty;
    target.diaperAwakeTimeRemaining = (int64_t)diaperRemaining;
    target.lastDiaperChangeTime = diaperMs;
    target.lastUpdateTime = updateMs;

    double revisionTimestamp, revisionSequence, revisionDevice;
    const bool hasRevTs = readNumber(json, "revTs", revisionTimestamp);
    const bool hasRevSeq = readNumber(json, "revSeq", revisionSequence);
    const bool hasRevDev = readNumber(json, "revDev", revisionDevice);
    if (hasRevTs && hasRevSeq && hasRevDev && revisionTimestamp > 0 &&
        revisionTimestamp <= MAX_EXACT_JSON_INTEGER && floor(revisionTimestamp) == revisionTimestamp &&
        revisionSequence >= 1 && revisionSequence <= UINT32_MAX && floor(revisionSequence) == revisionSequence &&
        revisionDevice >= 1 && revisionDevice <= UINT32_MAX && floor(revisionDevice) == revisionDevice) {
        target.revisionTimestamp = (uint64_t)revisionTimestamp;
        target.revisionSequence = (uint32_t)revisionSequence;
        target.revisionDevice = (uint32_t)revisionDevice;
    } else if (!hasRevTs && !hasRevSeq && !hasRevDev) {
        FirebaseJsonData actor;
        json.get(actor, "actor");
        target.revisionTimestamp = updateMs;
        target.revisionSequence = 1;
        target.revisionDevice = actor.success ? stableStringId(actor.to<String>()) : 1;
        Serial.println("Firebase: estado legado migrado a revision determinista");
    } else {
        Serial.println("Firebase: estado ignorado; revision incompleta o invalida");
        return false;
    }

    if (!validTimestamp(target.revisionTimestamp) || !validRevision(target)) {
        Serial.println("Firebase: estado ignorado; revision no razonable");
        return false;
    }

    target.lastRemoteActId = actionId(target);
    target.currentAction = 0;
    target.actionTimer = 0;
    return true;
}

bool copyLocalState(BabyState &snapshot) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) != pdTRUE) return false;
    snapshot = state;
    xSemaphoreGive(stateMutex);
    return true;
}

bool pushLocalState(bool *remoteUnavailable = nullptr) {
    if (remoteUnavailable) *remoteUnavailable = false;
    BabyState snapshot{};
    if (!copyLocalState(snapshot) || !validRevision(snapshot)) return false;

    FirebaseJson json;
    stateToJson(snapshot, json);
    if (!Firebase.RTDB.setJSON(&fbdo, STATE_PATH, &json)) {
        if (remoteUnavailable) *remoteUnavailable = true;
        const String reason = fbdo.errorReason();
        reportRtdbFailure("fallo de subida", reason, lastUploadError);
        necesitaGuardarNube.store(true);
        if (!saveStateToStorage(snapshot, true)) {
            Serial.println("NVS: no se pudo conservar pendingCloudSync tras el fallo");
        }
        return false;
    }
    lastUploadError = "";
    markRtdbConnected();
    const uint64_t sentActionId = actionId(snapshot);
    if (sentActionId != lastSentActionId) {
        lastSentActionId = sentActionId;
        Serial.println("Firebase: estado enviado");
    }

    BabyState confirmed{};
    bool shouldConfirmStorage = false;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (compareRevision(state, snapshot) == 0) {
            necesitaGuardarNube.store(false);
            confirmed = state;
            shouldConfirmStorage = true;
        }
        xSemaphoreGive(stateMutex);
    }
    if (!shouldConfirmStorage) return false;
    if (!saveStateToStorage(confirmed, false)) {
        Serial.println("NVS: no se pudo confirmar la subida; se revalidara tras reiniciar");
        necesitaGuardarNube.store(true);
        return false;
    }
    return true;
}

bool adoptRemoteIfNewer(const BabyState &incoming) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    const int order = compareRevision(incoming, state);
    BabyState adopted{};
    bool reportReceived = false;
    if (order > 0) {
        const bool fromAnotherDevice = incoming.revisionDevice != deviceId();
        state = incoming;
        if (fromAnotherDevice) state.remoteActionTimer = 40;
        necesitaGuardarNube.store(false);
        adopted = state;
        const uint64_t receivedActionId = actionId(incoming);
        if (receivedActionId != lastReceivedActionId) {
            lastReceivedActionId = receivedActionId;
            reportReceived = true;
        }
    }
    xSemaphoreGive(stateMutex);
    if (reportReceived) Serial.println("Firebase: estado recibido");
    if (order > 0) {
        if (!saveStateToStorage(adopted, false)) {
            Serial.println("NVS: no se pudo persistir la revision remota");
            return false;
        }
        return true;
    }
    return false;
}

bool fetchRemote(BabyState &remote, bool &cloudEmpty, bool &invalidData,
                 bool *remoteUnavailable = nullptr) {
    cloudEmpty = false;
    invalidData = false;
    if (remoteUnavailable) *remoteUnavailable = false;
    if (!Firebase.RTDB.getJSON(&fbdo, STATE_PATH)) {
        if (remoteUnavailable) *remoteUnavailable = true;
        const String reason = fbdo.errorReason();
        reportRtdbFailure("fallo de descarga", reason, lastDownloadError);
        return false;
    }
    lastDownloadError = "";
    markRtdbConnected();
    if (fbdo.dataType() == "null") {
        cloudEmpty = true;
        return true;
    }

    BabyState base{};
    if (!copyLocalState(base)) return false;
    FirebaseJson &json = fbdo.jsonObject();
    const bool valid = jsonToValidatedState(json, base, remote);
    invalidData = !valid;
    return valid;
}

bool synchronizeInitialState(bool &remoteUnavailable) {
    BabyState remote{};
    bool cloudEmpty = false;
    bool invalidData = false;
    remoteUnavailable = false;
    if (!fetchRemote(remote, cloudEmpty, invalidData, &remoteUnavailable)) {
        if (invalidData) {
            Serial.println("Firebase: reemplazando estado remoto corrupto por la copia local valida");
            necesitaGuardarNube.store(true);
            return pushLocalState(&remoteUnavailable);
        }
        return false;
    }
    if (cloudEmpty) {
        necesitaGuardarNube.store(true);
        return pushLocalState(&remoteUnavailable);
    }

    BabyState local{};
    if (!copyLocalState(local)) return false;
    const int order = compareRevision(local, remote);
    if (order > 0) return pushLocalState(&remoteUnavailable);
    if (order < 0) {
        return adoptRemoteIfNewer(remote);
    }

    BabyState confirmed{};
    bool shouldConfirmStorage = false;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        if (compareRevision(state, local) == 0) {
            necesitaGuardarNube.store(false);
            confirmed = state;
            shouldConfirmStorage = true;
        }
        xSemaphoreGive(stateMutex);
    }
    if (!shouldConfirmStorage) return false;
    if (!saveStateToStorage(confirmed, false)) {
        Serial.println("NVS: no se pudo limpiar pendingCloudSync");
        return false;
    }
    Serial.println("Firebase: revisiones iguales; no se requiere escritura");
    return true;
}

void normalizeClockAfterNtp() {
    const uint64_t now = getNowMs();
    if (now < VALID_EPOCH_MS) return;
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;
    if (convertStateClockToEpoch(state, now)) {
        saveBabyState();
    }
    xSemaphoreGive(stateMutex);
}

void checkpointLocalState() {
    const uint32_t now = millis();
    if ((uint32_t)(now - lastCheckpoint) < LOCAL_CHECKPOINT_MS) return;
    BabyState snapshot{};
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;
    snapshot = state;
    xSemaphoreGive(stateMutex);
    if (!saveStateToStorage(snapshot, necesitaGuardarNube.load())) {
        Serial.println("NVS: error guardando checkpoint local");
    }
    lastCheckpoint = now;
}

void applyStreamEvent() {
    if (!streamData.streamAvailable()) return;
    BabyState remote{};
    bool cloudEmpty = false;
    bool invalidData = false;
    if (!fetchRemote(remote, cloudEmpty, invalidData)) {
        Serial.println("Firebase: evento de stream ignorado por datos invalidos");
        return;
    }
    if (!cloudEmpty) adoptRemoteIfNewer(remote);
}
}

void saveBabyState() {
    state.lastUpdateTime = getNowMs();
    advanceRevision(state);
    necesitaGuardarNube.store(true);
    localSaveGeneration.fetch_add(1);
}

void saveBabyStateCheckpoint() {
    localSaveGeneration.fetch_add(1);
}

void flushPendingBabyState() {
    const uint32_t now = millis();
    if (nextLocalSaveAttempt != 0 && (int32_t)(now - nextLocalSaveAttempt) < 0) return;

    for (uint8_t attempt = 0; attempt < 2; ++attempt) {
        const uint32_t generation = localSaveGeneration.load();
        if (generation == persistedLocalGeneration.load()) return;

        BabyState snapshot{};
        uint32_t localSequence = 0;
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(15)) != pdTRUE) return;
        snapshot = state;
        localSequence = localRevisionCounter;
        xSemaphoreGive(stateMutex);

        const bool pendingCloudSync = necesitaGuardarNube.load();
        if (!saveStateToStorage(snapshot, pendingCloudSync, localSequence)) {
            Serial.println("NVS: error guardando estado local pendiente");
            nextLocalSaveAttempt = now + 1000;
            return;
        }
        nextLocalSaveAttempt = 0;

        bool consistent = false;
        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
            consistent = compareRevision(state, snapshot) == 0 &&
                         localSaveGeneration.load() == generation &&
                         necesitaGuardarNube.load() == pendingCloudSync;
            if (consistent) persistedLocalGeneration.store(generation);
            xSemaphoreGive(stateMutex);
        }
        if (consistent) return;
    }
}

bool loadBabyState() {
    const bool loaded = loadStateFromStorage(state);
    localRevisionCounter = max(loadLocalRevisionSequence(), state.revisionSequence);
    if (!loaded) {
        saveBabyState();
        return false;
    }

    if (state.lastUpdateTime >= VALID_EPOCH_MS) {
        timeval restoredTime{};
        restoredTime.tv_sec = state.lastUpdateTime / 1000ULL;
        restoredTime.tv_usec = (state.lastUpdateTime % 1000ULL) * 1000ULL;
        settimeofday(&restoredTime, nullptr);
    } else if (state.lastUpdateTime > 0) {
        restoreFallbackClock(state.lastUpdateTime);
    }
    if (!validRevision(state)) {
        saveBabyState();
    } else {
        necesitaGuardarNube.store(hasPendingCloudSync());
    }
    return true;
}

void requestCloudReset() {
    necesitaGuardarNube.store(true);
    initialSyncComplete = false;
}

bool isWifiPortalActive() { return connectivity.portalActive(); }
bool isWifiConnected() { return uiWifiConnected.load(); }
StartupResolutionState getStartupResolutionState() { return startupResolution.load(); }
const char *wifiPortalSsid() { return connectivity.portalSsid(); }
const char *wifiPortalPassword() { return connectivity.portalPassword(); }

void tareaRedFirebase(void *pvParameters) {
    (void)pvParameters;
    connectivity.begin();
    lastCheckpoint = millis();

    for (;;) {
        connectivity.update();
        uiWifiConnected.store(connectivity.connected());
        updateRuntimeDiagnostics();
        checkpointLocalState();
        const bool online = connectivity.connected();

        if (!online) {
            if (connectivity.initialConnectionAttemptResolved()) markStartupOfflineReady();
            if (previouslyConnected) {
                streamStarted = false;
                initialSyncComplete = false;
            }
            previouslyConnected = false;
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        previouslyConnected = true;

        if (!clockConfigured) {
            configTime(-21600, 0, "pool.ntp.org", "time.nist.gov");
            clockConfigured = true;
        }

        if (!firebaseStarted) {
            firebaseConfig.api_key = FIREBASE_API_KEY;
            firebaseConfig.database_url = FIREBASE_DATABASE_URL;
            if (FIREBASE_USE_TEST_MODE) {
                firebaseConfig.signer.test_mode = true;
                Serial.println("ADVERTENCIA: Firebase test_mode esta habilitado explicitamente");
            } else {
                auth.user.email = FIREBASE_USER_EMAIL;
                auth.user.password = FIREBASE_USER_PASSWORD;
                firebaseConfig.token_status_callback = firebaseTokenStatusCallback;
                if (strlen(FIREBASE_USER_EMAIL) == 0) {
                    Serial.println("Firebase: FIREBASE_USER_EMAIL no configurado");
                }
                if (strlen(FIREBASE_USER_PASSWORD) == 0) {
                    Serial.println("Firebase: FIREBASE_USER_PASSWORD no configurado");
                }
                Serial.println("Firebase: esperando autenticacion Email/Password");
            }
            Firebase.begin(&firebaseConfig, &auth);
            Firebase.reconnectWiFi(false);
            firebaseStarted = true;
            Serial.println("Firebase: iniciado");
            updateRuntimeDiagnostics();
        }

        normalizeClockAfterNtp();
        if (!Firebase.ready()) {
            updateRuntimeDiagnostics();
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        const uint32_t operationNow = millis();
        const bool operationDue = !firebaseOperationAttempted ||
                                  (uint32_t)(operationNow - lastFirebaseOperationAttempt) >= 1000;
        if (!initialSyncComplete && operationDue) {
            firebaseOperationAttempted = true;
            lastFirebaseOperationAttempt = operationNow;
            bool remoteUnavailable = false;
            initialSyncComplete = synchronizeInitialState(remoteUnavailable);
            if (initialSyncComplete) {
                markStartupOnlineReady();
            } else if (remoteUnavailable) {
                markStartupOfflineReady();
            }
        } else if (initialSyncComplete && operationDue &&
                   (necesitaGuardarNube.load() || hasPendingCloudSync())) {
            firebaseOperationAttempted = true;
            lastFirebaseOperationAttempt = operationNow;
            pushLocalState();
        }

        if (initialSyncComplete && !streamStarted && (uint32_t)(millis() - lastFirebaseAttempt) >= FIREBASE_RETRY_MS) {
            lastFirebaseAttempt = millis();
            streamStarted = Firebase.RTDB.beginStream(&streamData, STATE_PATH);
            if (streamStarted) {
                lastStreamError = "";
                markRtdbConnected();
            } else {
                const String reason = streamData.errorReason();
                reportRtdbFailure("fallo de stream", reason, lastStreamError);
            }
        }

        if (streamStarted) {
            if (Firebase.RTDB.readStream(&streamData)) {
                lastStreamError = "";
                markRtdbConnected();
                applyStreamEvent();
            } else if (streamData.streamTimeout()) {
                const String timeoutReason = "timeout";
                reportRtdbFailure("stream temporalmente sin datos", timeoutReason, lastStreamError);
            } else if (!streamData.errorReason().isEmpty()) {
                const String reason = streamData.errorReason();
                reportRtdbFailure("fallo de stream", reason, lastStreamError);
            }
        }
        updateRuntimeDiagnostics();
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
