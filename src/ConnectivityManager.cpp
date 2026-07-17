#include "ConnectivityManager.h"
#include "AppConfig.h"
#include <Preferences.h>
#include <WiFi.h>

namespace {
constexpr uint32_t CONNECT_TIMEOUT_MS = 15000;
constexpr uint32_t PORTAL_LIFETIME_MS = 5UL * 60 * 1000;
constexpr uint32_t PORTAL_REOPEN_DELAY_MS = 60UL * 1000;
constexpr uint32_t MAX_RECONNECT_DELAY_MS = 30000;
constexpr uint32_t RESPONSE_GRACE_MS = 250;
}

ConnectivityManager::ConnectivityManager()
    : server_(80), routesConfigured_(false), portalActive_(false), wasConnected_(false),
      connectionAttemptActive_(false), credentialsSubmitted_(false), connectionStartedAt_(0),
      nextReconnectAt_(0), reconnectDelayMs_(1000), portalStartedAt_(0),
      nextPortalAllowedAt_(0), portalStopAt_(0), offlineSince_(0) {}

void ConnectivityManager::loadCredentials() {
    Preferences prefs;
    if (prefs.begin("wifi-config", true)) {
        ssid_ = prefs.getString("ssid", DEFAULT_WIFI_SSID);
        password_ = prefs.getString("password", DEFAULT_WIFI_PASSWORD);
        prefs.end();
    } else {
        ssid_ = DEFAULT_WIFI_SSID;
        password_ = DEFAULT_WIFI_PASSWORD;
    }
    const bool passwordValid = password_.isEmpty() || (password_.length() >= 8 && password_.length() <= 63);
    if (ssid_.length() > 32 || !passwordValid) {
        Serial.println("Wi-Fi: credenciales persistentes invalidas; se habilitara el portal");
        ssid_ = "";
        password_ = "";
    }
}

void ConnectivityManager::begin() {
    loadCredentials();
    char suffix[9];
    snprintf(suffix, sizeof(suffix), "%08lX", (unsigned long)((uint32_t)ESP.getEfuseMac()));
    apSsid_ = "IBIZA-" + String(suffix + 2);
    apPassword_ = "Ibi-" + String(suffix + 2);
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.mode(WIFI_STA);
    offlineSince_ = millis();
    if (!ssid_.isEmpty()) connectNow();
}

void ConnectivityManager::connectNow() {
    if (ssid_.isEmpty() || connectionAttemptActive_) return;
    WiFi.begin(ssid_.c_str(), password_.c_str());
    connectionStartedAt_ = millis();
    connectionAttemptActive_ = true;
    Serial.printf("Conectando a Wi-Fi '%s'...\n", ssid_.c_str());
}

void ConnectivityManager::configureRoutes() {
    if (routesConfigured_) return;
    server_.on("/", HTTP_GET, [this]() {
        const String page =
            "<!doctype html><html><head><meta name='viewport' content='width=device-width'>"
            "<title>IBIZA Wi-Fi</title></head><body><h2>Configurar Wi-Fi</h2>"
            "<form method='post' action='/save'><label>Red (SSID)</label><br>"
            "<input name='ssid' maxlength='32' required><br><label>Contrasena</label><br>"
            "<input name='password' type='password' minlength='8' maxlength='63'><br><br>"
            "<small>Deja la contrasena vacia solo para redes abiertas.</small><br><br>"
            "<button type='submit'>Guardar y conectar</button></form></body></html>";
        server_.send(200, "text/html; charset=utf-8", page);
    });
    server_.on("/save", HTTP_POST, [this]() {
        const String newSsid = server_.arg("ssid");
        const String newPassword = server_.arg("password");
        const bool passwordLengthValid = newPassword.isEmpty() || (newPassword.length() >= 8 && newPassword.length() <= 63);
        if (newSsid.isEmpty() || newSsid.length() > 32 || !passwordLengthValid) {
            server_.send(400, "text/plain", "SSID o longitud de contrasena no validos");
            return;
        }

        Preferences prefs;
        if (!prefs.begin("wifi-config", false)) {
            server_.send(500, "text/plain", "No se pudo abrir el almacenamiento");
            return;
        }
        prefs.putString("ssid", newSsid);
        prefs.putString("password", newPassword);
        const bool ssidSaved = prefs.getString("ssid", "") == newSsid;
        const bool passwordSaved = prefs.getString("password", "") == newPassword;
        prefs.end();
        if (!ssidSaved || !passwordSaved) {
            server_.send(500, "text/plain", "No se pudieron guardar las credenciales");
            return;
        }

        ssid_ = newSsid;
        password_ = newPassword;
        reconnectDelayMs_ = 1000;
        credentialsSubmitted_ = true;
        portalStopAt_ = millis() + RESPONSE_GRACE_MS;
        server_.send(200, "text/html", "<h3>Guardado. Intentando conectar...</h3>");
    });
    server_.onNotFound([this]() {
        server_.sendHeader("Location", "/", true);
        server_.send(302, "text/plain", "");
    });
    routesConfigured_ = true;
}

void ConnectivityManager::startPortal() {
    const uint32_t now = millis();
    if (portalActive_.load() || (int32_t)(now - nextPortalAllowedAt_) < 0) return;
    configureRoutes();
    WiFi.mode(WIFI_AP_STA);
    if (!WiFi.softAP(apSsid_.c_str(), apPassword_.c_str())) {
        Serial.println("Portal Wi-Fi: no se pudo iniciar el punto de acceso");
        nextPortalAllowedAt_ = now + PORTAL_REOPEN_DELAY_MS;
        return;
    }
    dns_.start(53, "*", WiFi.softAPIP());
    server_.begin();
    portalActive_.store(true);
    portalStartedAt_ = now;
    Serial.printf("Portal Wi-Fi SSID: %s\n", apSsid_.c_str());
    Serial.printf("Portal Wi-Fi clave temporal: %s\n", apPassword_.c_str());
    Serial.printf("Portal Wi-Fi IP: %s\n", WiFi.softAPIP().toString().c_str());
}

void ConnectivityManager::stopPortal() {
    if (!portalActive_.load()) return;
    dns_.stop();
    server_.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    portalActive_.store(false);
}

void ConnectivityManager::update() {
    const uint32_t now = millis();
    if (portalActive_.load()) {
        dns_.processNextRequest();
        server_.handleClient();
    }

    if (credentialsSubmitted_ && (int32_t)(now - portalStopAt_) >= 0) {
        credentialsSubmitted_ = false;
        stopPortal();
        WiFi.disconnect(false, false);
        connectionAttemptActive_ = false;
        nextReconnectAt_ = now;
    }

    const bool isConnected = WiFi.status() == WL_CONNECTED;
    if (isConnected) {
        connectionAttemptActive_ = false;
        if (!wasConnected_) {
            reconnectDelayMs_ = 1000;
            stopPortal();
        }
        wasConnected_ = true;
        return;
    }

    if (wasConnected_) {
        wasConnected_ = false;
        offlineSince_ = now;
        nextReconnectAt_ = now;
    }

    if (connectionAttemptActive_ && (uint32_t)(now - connectionStartedAt_) >= CONNECT_TIMEOUT_MS) {
        connectionAttemptActive_ = false;
        WiFi.disconnect(false, false);
        nextReconnectAt_ = now + reconnectDelayMs_;
        reconnectDelayMs_ = min(reconnectDelayMs_ * 2U, MAX_RECONNECT_DELAY_MS);
        startPortal();
    }

    if (portalActive_.load() && (uint32_t)(millis() - portalStartedAt_) >= PORTAL_LIFETIME_MS) {
        stopPortal();
        nextPortalAllowedAt_ = now + PORTAL_REOPEN_DELAY_MS;
        Serial.println("Portal Wi-Fi cerrado por inactividad; podra reabrirse en 60 segundos");
    }

    if (!portalActive_.load() && ssid_.isEmpty() &&
        (uint32_t)(now - offlineSince_) >= CONNECT_TIMEOUT_MS &&
        (int32_t)(now - nextPortalAllowedAt_) >= 0) {
        startPortal();
    }

    if (!ssid_.isEmpty() && !connectionAttemptActive_ && (int32_t)(now - nextReconnectAt_) >= 0) {
        connectNow();
    }
}

bool ConnectivityManager::connected() const { return WiFi.status() == WL_CONNECTED; }
bool ConnectivityManager::initialConnectionAttemptResolved() const {
    return connected() || (uint32_t)(millis() - offlineSince_) >= CONNECT_TIMEOUT_MS;
}
bool ConnectivityManager::portalActive() const { return portalActive_.load(); }
const char *ConnectivityManager::portalSsid() const { return apSsid_.c_str(); }
const char *ConnectivityManager::portalPassword() const { return apPassword_.c_str(); }
