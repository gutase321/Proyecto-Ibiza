#include "StateStorage.h"
#include <Preferences.h>

namespace {
constexpr uint32_t STORAGE_MAGIC = 0x42414259;
constexpr uint16_t STORAGE_VERSION = 2;
SemaphoreHandle_t storageMutex = nullptr;

class StorageGuard {
public:
    StorageGuard() : locked_(false) {
        if (storageMutex == nullptr) storageMutex = xSemaphoreCreateMutex();
        if (storageMutex != nullptr) locked_ = xSemaphoreTake(storageMutex, portMAX_DELAY) == pdTRUE;
    }
    ~StorageGuard() {
        if (locked_) xSemaphoreGive(storageMutex);
    }
    explicit operator bool() const { return locked_; }

private:
    bool locked_;
};

struct StoredStateV1 {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    uint64_t birthTime;
    float fullness;
    float happiness;
    float sleep;
    bool isSleeping;
    bool isDiaperDirty;
    uint16_t padding;
    uint64_t lastUpdateTime;
    uint64_t lastFeedTime;
    uint64_t lastPetTime;
    int64_t diaperAwakeTimeRemaining;
    uint64_t lastDiaperChangeTime;
    uint64_t lastRemoteActId;
};

struct StoredStateV2 {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    uint64_t birthTime;
    float fullness;
    float happiness;
    float sleep;
    bool isSleeping;
    bool isDiaperDirty;
    uint16_t padding;
    uint64_t lastUpdateTime;
    uint64_t lastFeedTime;
    uint64_t lastPetTime;
    int64_t diaperAwakeTimeRemaining;
    uint64_t lastDiaperChangeTime;
    uint64_t lastRemoteActId;
    uint64_t revisionTimestamp;
    uint32_t revisionSequence;
    uint32_t revisionDevice;
};

StoredStateV2 toStored(const BabyState &s) {
    StoredStateV2 out{};
    out.magic = STORAGE_MAGIC;
    out.version = STORAGE_VERSION;
    out.birthTime = s.birthTime;
    out.fullness = s.fullness;
    out.happiness = s.happiness;
    out.sleep = s.sleep;
    out.isSleeping = s.isSleeping;
    out.isDiaperDirty = s.isDiaperDirty;
    out.lastUpdateTime = s.lastUpdateTime;
    out.lastFeedTime = s.lastFeedTime;
    out.lastPetTime = s.lastPetTime;
    out.diaperAwakeTimeRemaining = s.diaperAwakeTimeRemaining;
    out.lastDiaperChangeTime = s.lastDiaperChangeTime;
    out.lastRemoteActId = s.lastRemoteActId;
    out.revisionTimestamp = s.revisionTimestamp;
    out.revisionSequence = s.revisionSequence;
    out.revisionDevice = s.revisionDevice;
    return out;
}

bool sameStoredState(const StoredStateV2 &a, const StoredStateV2 &b) {
    return a.magic == b.magic && a.version == b.version &&
           a.birthTime == b.birthTime && a.fullness == b.fullness &&
           a.happiness == b.happiness && a.sleep == b.sleep &&
           a.isSleeping == b.isSleeping && a.isDiaperDirty == b.isDiaperDirty &&
           a.lastUpdateTime == b.lastUpdateTime && a.lastFeedTime == b.lastFeedTime &&
           a.lastPetTime == b.lastPetTime &&
           a.diaperAwakeTimeRemaining == b.diaperAwakeTimeRemaining &&
           a.lastDiaperChangeTime == b.lastDiaperChangeTime &&
           a.lastRemoteActId == b.lastRemoteActId &&
           a.revisionTimestamp == b.revisionTimestamp &&
           a.revisionSequence == b.revisionSequence &&
           a.revisionDevice == b.revisionDevice;
}

int compareStoredRevision(const StoredStateV2 &left, const StoredStateV2 &right) {
    if (left.revisionTimestamp != right.revisionTimestamp) return left.revisionTimestamp > right.revisionTimestamp ? 1 : -1;
    if (left.revisionSequence != right.revisionSequence) return left.revisionSequence > right.revisionSequence ? 1 : -1;
    if (left.revisionDevice != right.revisionDevice) return left.revisionDevice > right.revisionDevice ? 1 : -1;
    return 0;
}

void restoreCommon(BabyState &target, const StoredStateV1 &stored) {
    target.birthTime = stored.birthTime;
    target.fullness = stored.fullness;
    target.happiness = stored.happiness;
    target.sleep = stored.sleep;
    target.isSleeping = stored.isSleeping;
    target.isDiaperDirty = stored.isDiaperDirty;
    target.lastUpdateTime = stored.lastUpdateTime;
    target.lastFeedTime = stored.lastFeedTime;
    target.lastPetTime = stored.lastPetTime;
    target.diaperAwakeTimeRemaining = stored.diaperAwakeTimeRemaining;
    target.lastDiaperChangeTime = stored.lastDiaperChangeTime;
    target.lastRemoteActId = stored.lastRemoteActId;
    target.currentAction = 0;
    target.actionTimer = 0;
    target.remoteActionTimer = 0;
}

void restoreCommon(BabyState &target, const StoredStateV2 &stored) {
    target.birthTime = stored.birthTime;
    target.fullness = stored.fullness;
    target.happiness = stored.happiness;
    target.sleep = stored.sleep;
    target.isSleeping = stored.isSleeping;
    target.isDiaperDirty = stored.isDiaperDirty;
    target.lastUpdateTime = stored.lastUpdateTime;
    target.lastFeedTime = stored.lastFeedTime;
    target.lastPetTime = stored.lastPetTime;
    target.diaperAwakeTimeRemaining = stored.diaperAwakeTimeRemaining;
    target.lastDiaperChangeTime = stored.lastDiaperChangeTime;
    target.lastRemoteActId = stored.lastRemoteActId;
    target.currentAction = 0;
    target.actionTimer = 0;
    target.remoteActionTimer = 0;
}
}

bool loadStateFromStorage(BabyState &target) {
    StorageGuard guard;
    if (!guard) return false;
    Preferences prefs;
    if (!prefs.begin("baby-state", true)) return false;
    const size_t length = prefs.getBytesLength("snapshot");

    if (length == sizeof(StoredStateV2)) {
        StoredStateV2 stored{};
        const size_t read = prefs.getBytes("snapshot", &stored, sizeof(stored));
        prefs.end();
        if (read != sizeof(stored) || stored.magic != STORAGE_MAGIC || stored.version != STORAGE_VERSION) return false;
        restoreCommon(target, stored);
        target.revisionTimestamp = stored.revisionTimestamp;
        target.revisionSequence = stored.revisionSequence;
        target.revisionDevice = stored.revisionDevice;
        return true;
    }

    if (length == sizeof(StoredStateV1)) {
        StoredStateV1 legacy{};
        const size_t read = prefs.getBytes("snapshot", &legacy, sizeof(legacy));
        prefs.end();
        if (read != sizeof(legacy) || legacy.magic != STORAGE_MAGIC || legacy.version != 1) return false;
        restoreCommon(target, legacy);
        target.revisionTimestamp = legacy.lastUpdateTime;
        target.revisionSequence = 0;
        target.revisionDevice = 0;
        Serial.println("NVS: snapshot v1 migrado; se generara una revision local");
        return true;
    }

    prefs.end();
    return false;
}

bool saveStateToStorage(const BabyState &source, bool pendingCloudSync, uint32_t localSequence) {
    const StoredStateV2 stored = toStored(source);
    StorageGuard guard;
    if (!guard) return false;
    Preferences prefs;
    if (!prefs.begin("baby-state", false)) return false;

    StoredStateV2 previous{};
    const bool hasPrevious = prefs.getBytesLength("snapshot") == sizeof(previous) &&
                             prefs.getBytes("snapshot", &previous, sizeof(previous)) == sizeof(previous);
    const bool previousPending = prefs.getBool("pending", false);
    const uint32_t previousLocalSequence = prefs.getUInt("localSeq", 0);
    const int revisionOrder = hasPrevious ? compareStoredRevision(stored, previous) : 1;
    const bool staleSnapshot = hasPrevious && revisionOrder < 0;
    bool ok = true;
    const bool snapshotIsAtLeastAsCurrent = !hasPrevious || revisionOrder > 0 ||
                                            stored.lastUpdateTime >= previous.lastUpdateTime;
    if (!staleSnapshot && snapshotIsAtLeastAsCurrent && (!hasPrevious || !sameStoredState(previous, stored))) {
        ok = prefs.putBytes("snapshot", &stored, sizeof(stored)) == sizeof(stored);
    }
    if (!staleSnapshot && ok && previousPending != pendingCloudSync) {
        ok = prefs.putBool("pending", pendingCloudSync);
    }
    if (ok && localSequence != 0 && previousLocalSequence != localSequence) {
        ok = prefs.putUInt("localSeq", localSequence) == sizeof(localSequence);
    }
    prefs.end();
    return ok;
}

bool hasPendingCloudSync() {
    StorageGuard guard;
    if (!guard) return false;
    Preferences prefs;
    if (!prefs.begin("baby-state", true)) return false;
    const bool pending = prefs.getBool("pending", false);
    prefs.end();
    return pending;
}

uint32_t loadLocalRevisionSequence() {
    StorageGuard guard;
    if (!guard) return 0;
    Preferences prefs;
    if (!prefs.begin("baby-state", true)) return 0;
    const uint32_t sequence = prefs.getUInt("localSeq", 0);
    prefs.end();
    return sequence;
}
