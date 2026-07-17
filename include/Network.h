#pragma once
#include "Globals.h"

enum class StartupResolutionState : uint8_t {
    RESOLVING,
    ONLINE_READY,
    OFFLINE_READY
};

bool loadBabyState();
void saveBabyState(); 
void saveBabyStateCheckpoint();
void flushPendingBabyState();
void tareaRedFirebase(void * pvParameters);
void requestCloudReset();
bool isWifiPortalActive();
bool isWifiConnected();
StartupResolutionState getStartupResolutionState();
const char *wifiPortalSsid();
const char *wifiPortalPassword();
