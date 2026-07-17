#include "Logic.h"
#include "Network.h" 
#include "Graphics.h"
#include <sys/time.h>

namespace {
portMUX_TYPE fallbackClockMux = portMUX_INITIALIZER_UNLOCKED;
uint32_t lastFallbackMillis = 0;
uint64_t fallbackMillisHigh = 0;
uint64_t fallbackMillisOffset = 0;
}

uint64_t getNowMs() {
    timeval now{};
    gettimeofday(&now, nullptr);
    if (now.tv_sec >= 1600000000) {
        return (uint64_t)now.tv_sec * 1000ULL + (uint64_t)now.tv_usec / 1000ULL;
    }
    portENTER_CRITICAL(&fallbackClockMux);
    const uint32_t currentMillis = millis();
    if (currentMillis < lastFallbackMillis) fallbackMillisHigh += (1ULL << 32);
    lastFallbackMillis = currentMillis;
    const uint64_t extendedMillis = fallbackMillisOffset + fallbackMillisHigh + currentMillis;
    portEXIT_CRITICAL(&fallbackClockMux);
    return extendedMillis;
}

void restoreFallbackClock(uint64_t savedTimestamp) {
    portENTER_CRITICAL(&fallbackClockMux);
    const uint32_t currentMillis = millis();
    if (currentMillis < lastFallbackMillis) fallbackMillisHigh += (1ULL << 32);
    lastFallbackMillis = currentMillis;
    const uint64_t rawUptime = fallbackMillisHigh + currentMillis;
    fallbackMillisOffset = savedTimestamp > rawUptime ? savedTimestamp - rawUptime : 0;
    portEXIT_CRITICAL(&fallbackClockMux);
}

uint64_t elapsedSinceMs(uint64_t timestamp) {
    const uint64_t now = getNowMs();
    return now >= timestamp ? now - timestamp : 0;
}

bool convertStateClockToEpoch(BabyState &value, uint64_t epochNow) {
    constexpr uint64_t VALID_EPOCH_MS = 1600000000000ULL;
    if (epochNow < VALID_EPOCH_MS || value.lastUpdateTime >= VALID_EPOCH_MS) return false;
    const uint64_t offset = epochNow >= value.lastUpdateTime ? epochNow - value.lastUpdateTime : 0;
    auto translate = [offset](uint64_t timestamp) -> uint64_t {
        return timestamp == 0 ? 0 : timestamp + offset;
    };
    value.birthTime = translate(value.birthTime);
    value.lastFeedTime = translate(value.lastFeedTime);
    value.lastPetTime = translate(value.lastPetTime);
    value.lastDiaperChangeTime = translate(value.lastDiaperChangeTime);
    value.showCooldownTimerUntil = translate(value.showCooldownTimerUntil);
    value.lastUpdateTime = epochNow;
    return true;
}

void setInitialDefaults() {
    state = {};
    const uint64_t now = getNowMs();
    state.birthTime = now;
    state.fullness = 100;
    state.happiness = 100;
    state.sleep = 100;
    state.isSleeping = false;
    state.isCrying = false;
    state.viewMode = 0;
    state.tickCounter = 0;
    state.lastFeedTime = 0;
    state.lastPetTime = 0;
    state.isDiaperDirty = false;
    state.lastDiaperChangeTime = now;
    state.diaperAwakeTimeRemaining = 21600000 + random(0, 7200000);
    state.lastUpdateTime = now;
    state.currentAction = 0;
    state.actionTimer = 0;
    state.showCooldownTimerUntil = 0;
    state.lastRemoteActId = 0;
    state.remoteActionTimer = 0;
    state.loveTimer = 0;
    state.revisionTimestamp = 0;
    state.revisionSequence = 0;
    state.revisionDevice = 0;
}

void applyDecay(int64_t msElapsed) {
    if (msElapsed <= 0) return;
    float dt = (float)msElapsed;
    if (state.isSleeping) {
        state.sleep = min(100.0f, state.sleep + (dt / MS_TO_RECHARGE_SLEEP) * 100);
        state.fullness = max(0.0f, state.fullness - (dt / (MS_FOR_HUNGER * 4)) * 100);
        if (!state.isDiaperDirty) {
            state.diaperAwakeTimeRemaining -= (msElapsed / 4);
            if (state.diaperAwakeTimeRemaining <= 0) state.isDiaperDirty = true;
        }
        if (state.fullness <= 20 || state.isDiaperDirty) state.isSleeping = false;
    } else {
        state.sleep = max(0.0f, state.sleep - (dt / MS_FOR_SLEEP) * 100);
        state.fullness = max(0.0f, state.fullness - (dt / MS_FOR_HUNGER) * 100);
        state.happiness = max(0.0f, state.happiness - (dt / MS_FOR_HAPPINESS) * 100);
        if (!state.isDiaperDirty) {
            state.diaperAwakeTimeRemaining -= msElapsed;
            if (state.diaperAwakeTimeRemaining <= 0) state.isDiaperDirty = true;
        }
    }
}

void spawnParticle(char type, float x, float y) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (!particles[i].active) {
            particles[i].active = true;
            particles[i].type = type; particles[i].x = x; particles[i].y = y; 
            particles[i].life = (type == 's') ? 40 : 30; particles[i].maxLife = particles[i].life; 
            float rndX = (random(0, 100) / 100.0) - 0.5;
            float rndY = (random(0, 100) / 100.0); 
            particles[i].vx = (type == 's') ? rndX * 0.4 : rndX * 1.5; 
            particles[i].vy = (type == 's') ? (rndY * -0.4) - 0.2 : (rndY * -0.8) - 0.4; break;
        }
    }
}

void triggerAction(int actionType) {
    uint64_t now = getNowMs();
    if (actionType != 5 && state.currentAction != 0) return;
    if (actionType == 5) { 
        state.viewMode = state.viewMode == 0 ? 1 : 0; 
        if (state.viewMode == 1) {
            display.clearDisplay();
            drawText("Cargando datos...", 15, 30, 1); display.display();
        }
    } else if (actionType == 1) { 
        if (state.isSleeping) return;
        state.happiness = min(100.0f, state.happiness + 5); state.lastPetTime = now;
        state.currentAction = 2; state.actionTimer = 25; state.viewMode = 0;
        if (random(0, 100) < 10) state.loveTimer = 40;
        saveBabyState();
    } else if (actionType == 2) { 
        if (state.isSleeping) return;
        if (elapsedSinceMs(state.lastFeedTime) < FEED_COOLDOWN_MS) {
            state.currentAction = 3;
            state.actionTimer = 15; state.viewMode = 0; 
            state.showCooldownTimerUntil = now + 5000;
            return;
        }
        state.fullness = min(100.0f, state.fullness + 25);
        state.lastFeedTime = now; 
        state.currentAction = 1;
        state.actionTimer = 40;
        state.viewMode = 0; 
        if (random(0, 100) < 10) state.loveTimer = 40;
        saveBabyState(); 
    } else if (actionType == 3) { 
        if (state.isSleeping) return;
        if (!state.isDiaperDirty) { state.currentAction = 3; state.actionTimer = 15;
        state.viewMode = 0; return;
        } 
        state.isDiaperDirty = false;
        state.lastDiaperChangeTime = now;
        state.diaperAwakeTimeRemaining = 21600000 + random(0, 7200000);
        state.currentAction = 4; state.actionTimer = 30; state.viewMode = 0; 
        if (random(0, 100) < 10) state.loveTimer = 40;
        saveBabyState();
    } else if (actionType == 4) { 
    if (!state.isSleeping) {
        state.isSleeping = true;
    } else { 
        state.isSleeping = false;
    }
        state.viewMode = 0; saveBabyState();
    }
    render(); 
}

void logicUpdate(bool renderFrame, const char *networkIndicator) {
    state.tickCounter++;
    int ldrValue = analogRead(LDR_PIN);
    esDeNocheGlobal = (ldrValue < 600);

    uint64_t currentTime = getNowMs();

    if (convertStateClockToEpoch(state, currentTime)) {
        saveBabyState();
        if (renderFrame) render(networkIndicator);
        return;
    }
    if (currentTime < state.lastUpdateTime) {
        state.lastUpdateTime = currentTime;
        saveBabyStateCheckpoint();
        return;
    }
    const uint64_t elapsedUnsigned = currentTime - state.lastUpdateTime;
    const int64_t elapsed = elapsedUnsigned > (uint64_t)INT64_MAX ? INT64_MAX : (int64_t)elapsedUnsigned;

    state.lastUpdateTime = currentTime;
    const bool wasSleeping = state.isSleeping;
    const bool wasDiaperDirty = state.isDiaperDirty;
    applyDecay(elapsed);
    if (state.isSleeping != wasSleeping || state.isDiaperDirty != wasDiaperDirty) {
        saveBabyState();
    } else if (elapsed > 60000) {
        saveBabyStateCheckpoint();
    }
    if (state.remoteActionTimer > 0) { state.remoteActionTimer--; } 
    if (state.actionTimer > 0) { state.actionTimer--;
        if (state.actionTimer <= 0) state.currentAction = 0; } 
        if (state.loveTimer > 0) { state.loveTimer--; }
    if (state.isSleeping && (state.fullness <= 20 || state.isDiaperDirty)) { state.isSleeping = false;
        saveBabyState(); } 
    if ((state.fullness <= 20 || state.happiness <= 20 || state.isDiaperDirty) && state.currentAction == 0 && !state.isSleeping) {
        state.isCrying = true;
    } else { state.isCrying = false; } 
    if (renderFrame) render(networkIndicator); 
}
