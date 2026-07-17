#include "Globals.h"
#include "Logic.h"
#include "Graphics.h"
#include "Network.h"

const uint32_t TICK_RATE = 100;
const uint64_t MS_FOR_HUNGER = 8ULL * 60 * 60 * 1000;
const uint64_t MS_FOR_HAPPINESS = 2ULL * 60 * 60 * 1000;
const uint64_t MS_FOR_SLEEP = 12ULL * 60 * 60 * 1000;
const uint64_t MS_TO_RECHARGE_SLEEP = 12ULL * 60 * 60 * 1000;
const uint64_t FEED_COOLDOWN_MS = 60ULL * 60 * 1000;

BabyState state;
Particle particles[MAX_PARTICLES];
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
SemaphoreHandle_t stateMutex;
std::atomic_bool necesitaGuardarNube{false};
bool esDeNocheGlobal = false;

TaskHandle_t TaskRedHandle = NULL;
unsigned long lastTickTime = 0;
unsigned long lastInteractionTime = 0; 
bool isScreensaverActive = false;
float heartX = 64, heartY = 32;
float heartDx = 1.5, heartDy = 1.5;

bool showPortalInfo = false;
bool portalWasPreviouslyActive = false;
uint32_t portalInfoStartedAt = 0;

void setDisplayContrast(uint8_t contrast) {
    static int lastContrast = -1;
    if (lastContrast == contrast) return;
    display.ssd1306_command(SSD1306_SETCONTRAST);
    display.ssd1306_command(contrast);
    lastContrast = contrast;
}

void drawWifiPortalScreen() {
    const bool showCredentials = (uint32_t)(millis() - portalInfoStartedAt) >= 3000UL;
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.drawRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
    if (!showCredentials) {
        drawText("CONFIGURAR WIFI", 19, 9, 1);
        drawText("SSID:", 5, 27, 1);
        drawText(wifiPortalSsid(), 12, 43, 1);
    } else {
        drawText("CLAVE:", 5, 7, 1);
        drawText(wifiPortalPassword(), 5, 19, 1);
        drawText("IP:", 5, 37, 1);
        drawText("192.168.4.1", 5, 49, 1);
    }
    display.display();
}

void requestPortalInfo() {
    showPortalInfo = true;
    portalInfoStartedAt = millis();
}

void handleButtons(bool wifiConnected, bool portalActive, bool startupResolved) {
    static unsigned long lastBtnPress = 0;
    static bool mHoldTracking = false;
    static bool mLongPressHandled = false;
    static bool mShortActionSuppressed = false;
    static bool suppressMUntilRelease = false;
    static bool actionsArmed = false;
    static uint32_t mPressedAt = 0;
    const uint32_t now = millis();
    bool a = digitalRead(BTN_A_PIN) == LOW;
    bool b = digitalRead(BTN_B_PIN) == LOW; 
    bool p = digitalRead(BTN_P_PIN) == LOW;
    bool z = digitalRead(BTN_Z_PIN) == LOW; 
    bool m = digitalRead(BTN_M_PIN) == LOW;

    const bool manualPortalInfoAllowed = !wifiConnected && portalActive;
    const bool anyButtonPressed = a || b || p || z || m;
    if (anyButtonPressed) lastInteractionTime = now;

    bool actionsJustArmed = false;
    if (!startupResolved) {
        actionsArmed = false;
    } else if (!actionsArmed && !anyButtonPressed) {
        actionsArmed = true;
        actionsJustArmed = true;
    }
    const bool shortActionsAllowed = startupResolved && actionsArmed && !actionsJustArmed;

    if (isScreensaverActive && anyButtonPressed) {
        isScreensaverActive = false;
        lastBtnPress = now;
        if (manualPortalInfoAllowed && m) {
            mHoldTracking = true;
            mLongPressHandled = false;
            mShortActionSuppressed = true;
            mPressedAt = now;
        }
        return;
    }

    if (manualPortalInfoAllowed) {
        if (m) {
            if (!mHoldTracking) {
                mHoldTracking = true;
                mLongPressHandled = false;
                mShortActionSuppressed = false;
                mPressedAt = now;
            } else if (!mLongPressHandled && (uint32_t)(now - mPressedAt) >= 3000UL) {
                requestPortalInfo();
                mLongPressHandled = true;
                suppressMUntilRelease = true;
            }
        } else if (mHoldTracking) {
            if (shortActionsAllowed && !mLongPressHandled && !mShortActionSuppressed) {
                triggerAction(5);
                lastBtnPress = now;
            }
            mHoldTracking = false;
            mLongPressHandled = false;
            mShortActionSuppressed = false;
            suppressMUntilRelease = false;
        }
    } else if (mHoldTracking) {
        if (m) suppressMUntilRelease = true;
        mHoldTracking = false;
        mLongPressHandled = false;
        mShortActionSuppressed = false;
    }

    if (suppressMUntilRelease && !m) suppressMUntilRelease = false;
    if (!shortActionsAllowed) return;
    if (now - lastBtnPress < 200) return;
    if (a || b || p || z || m) {
        if (a) { triggerAction(1); lastBtnPress = now; }
        else if (b) { triggerAction(2); lastBtnPress = now; }
        else if (p) { triggerAction(3); lastBtnPress = now; }
        else if (z) { triggerAction(4); lastBtnPress = now; }
        else if (m && !manualPortalInfoAllowed && !suppressMUntilRelease) {
            triggerAction(5);
            lastBtnPress = now;
        }
    }
}

bool confirmStartupReset() {
    if (digitalRead(BTN_M_PIN) != LOW) return false;
    constexpr uint32_t RESET_HOLD_MS = 5000;
    const uint32_t startedAt = millis();
    while (digitalRead(BTN_M_PIN) == LOW) {
        const uint32_t elapsed = millis() - startedAt;
        display.clearDisplay();
        display.drawRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
        drawText("RESET: M 5 SEG", 19, 15, 1);
        drawText("Suelta para cancelar", 7, 29, 1);
        display.drawRect(12, 45, 104, 8, SSD1306_WHITE);
        const uint32_t progress = min(elapsed, RESET_HOLD_MS);
        display.fillRect(14, 47, (100UL * progress) / RESET_HOLD_MS, 4, SSD1306_WHITE);
        display.display();
        if (elapsed >= RESET_HOLD_MS) {
            display.clearDisplay();
            drawText("RESET CONFIRMADO", 17, 27, 1);
            display.display();
            delay(500);
            return true;
        }
        delay(50);
    }
    display.clearDisplay();
    drawText("Reset cancelado", 22, 27, 1);
    display.display();
    delay(400);
    return false;
}

void setup() {
    Serial.begin(115200);
    randomSeed(esp_random());
    stateMutex = xSemaphoreCreateMutex();
    pinMode(LDR_PIN, INPUT); pinMode(BTN_A_PIN, INPUT_PULLUP); pinMode(BTN_B_PIN, INPUT_PULLUP); 
    pinMode(BTN_P_PIN, INPUT_PULLUP);
    pinMode(BTN_Z_PIN, INPUT_PULLUP); pinMode(BTN_M_PIN, INPUT_PULLUP); 
    delay(100);
    Wire.begin(SDA_PIN, SCL_PIN); Wire.setClock(400000);
    if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { Serial.println(F("Error: SSD1306 no encontrado")); for(;;); }
    
    display.clearDisplay(); display.setTextColor(SSD1306_WHITE); display.display(); delay(50);
    setInitialDefaults();
    const bool cacheLoaded = loadBabyState();
    Serial.println(cacheLoaded ? "Estado restaurado desde cache local" : "Sin cache local; usando estado inicial");
    if (confirmStartupReset()) {
        const uint64_t previousRevisionTimestamp = state.revisionTimestamp;
        const uint32_t previousRevisionSequence = state.revisionSequence;
        const uint32_t previousRevisionDevice = state.revisionDevice;
        setInitialDefaults();
        state.revisionTimestamp = previousRevisionTimestamp;
        state.revisionSequence = previousRevisionSequence;
        state.revisionDevice = previousRevisionDevice;
        saveBabyState();
        requestCloudReset();
        Serial.println("Reset local confirmado; se sincronizara cuando Firebase este disponible");
    }
    flushPendingBabyState();
    render();
    xTaskCreatePinnedToCore(tareaRedFirebase, "TaskRed", 16384, NULL, 1, &TaskRedHandle, 0);
}

void loop() {
    if (millis() - lastInteractionTime > 120000) {
        if (!isScreensaverActive) {
            isScreensaverActive = true;
        }
    }
    
    if (millis() - lastTickTime >= TICK_RATE) {
        lastTickTime = millis();

        if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
            
            const bool wifiConnected = isWifiConnected();
            const bool portalActive = isWifiPortalActive();
            const bool startupResolved = getStartupResolutionState() != StartupResolutionState::RESOLVING;
            if (portalActive && !portalWasPreviouslyActive) requestPortalInfo();
            portalWasPreviouslyActive = portalActive;
            if (!portalActive) showPortalInfo = false;
            if (showPortalInfo && (uint32_t)(millis() - portalInfoStartedAt) >= 5000UL) {
                showPortalInfo = false;
            }

            handleButtons(wifiConnected, portalActive, startupResolved);

            if (showPortalInfo) {
                setDisplayContrast(127);
                logicUpdate(false);
                drawWifiPortalScreen();
            } else if (isScreensaverActive) { 
                setDisplayContrast(0);
                drawScreensaver();
            } else {
                setDisplayContrast(127);
                const char *networkIndicator = wifiConnected ? nullptr : (portalActive ? "AP" : "OFF");
                logicUpdate(true, networkIndicator);
            }
            
            xSemaphoreGive(stateMutex); 
            flushPendingBabyState();
        }
    }
}
