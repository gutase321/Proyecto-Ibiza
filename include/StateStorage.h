#pragma once

#include "Globals.h"

bool loadStateFromStorage(BabyState &target);
bool saveStateToStorage(const BabyState &source, bool pendingCloudSync, uint32_t localSequence = 0);
bool hasPendingCloudSync();
uint32_t loadLocalRevisionSequence();
