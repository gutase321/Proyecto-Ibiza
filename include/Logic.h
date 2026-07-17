#pragma once
#include "Globals.h"

void setInitialDefaults();
void applyDecay(int64_t msElapsed);
void triggerAction(int actionType);
void logicUpdate(bool renderFrame = true, const char *networkIndicator = nullptr);
void spawnParticle(char type, float x, float y);
bool convertStateClockToEpoch(BabyState &value, uint64_t epochNow);
