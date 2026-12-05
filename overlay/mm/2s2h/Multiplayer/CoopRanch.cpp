#include "2s2h/Multiplayer/CoopInternal.h"

namespace coop {

bool RanchEnabled() {
    // A configured joining seat must wait for the host even before WELCOME;
    // otherwise its stale save can enter the native terminal failure action.
    return gSyncMode == 1 && SaveReady() && (gCoopConfigured || gIsHost || gWelcome);
}

void ApplyRanchProgress() {
    if (gSyncMode != 1 || !SaveReady() || !gRanchKnown) return;
    for (int i = 0; i < RanchSync::kAliens; ++i) {
        ALIEN_SET_SPAWN_TIME_OFFSET(i, gRanch.spawnOffset[i]);
    }
    ALIEN_SET_KILL_COUNT(gRanch.kills);
    if (gRanch.phase != RanchSync::Success && gRanch.phase != RanchSync::Failure) return;
    // An older screen's week-flag OR must never produce both outcomes.
    const int flags[] = {WEEKEVENTREG_DEFENDED_AGAINST_ALIENS, WEEKEVENTREG_FAILED_TO_DEFEND_AGAINST_ALIENS};
    for (int flag : flags) {
        int index = flag >> 8;
        uint8_t mask = flag & 0xFF;
        auto& week = gSaveContext.save.saveInfo.weekEventReg[index];
        bool set = flag == WEEKEVENTREG_DEFENDED_AGAINST_ALIENS ? gRanch.phase == RanchSync::Success
                                                            : gRanch.phase == RanchSync::Failure;
        week = set ? week | mask : week & static_cast<uint8_t>(~mask);
        gWeekSeen[index] = week;
        gWeekKeepClear[index] &= static_cast<uint8_t>(~mask);
    }
}

RanchRequest MakeRanchRequest(int count, bool defending, int hitLane = -1, uint32_t generation = 0) {
    RanchRequest request = {};
    request.cycleEpoch = gCycleEpoch;
    request.slot = gLocalSlot;
    request.count = count;
    request.defending = defending;
    request.hitLane = hitLane;
    request.generation = generation;
    request.kills = std::min<int>(ALIEN_GET_KILL_COUNT(), RanchSync::kMaxKills);
    request.phase = CHECK_WEEKEVENTREG(WEEKEVENTREG_DEFENDED_AGAINST_ALIENS) ? RanchSync::Success
                    : CHECK_WEEKEVENTREG(WEEKEVENTREG_FAILED_TO_DEFEND_AGAINST_ALIENS) ? RanchSync::Failure
                                                                                  : RanchSync::Waiting;
    for (int i = 0; i < RanchSync::kAliens; ++i) request.spawnOffset[i] = ALIEN_GET_SPAWN_TIME_OFFSET(i);
    return request;
}

void SendRanchState() {
    if (!gIsHost || !gRanchKnown) return;
    RanchPacket packet = {};
    packet.cycleEpoch = gCycleEpoch;
    packet.state = gRanch;
    SendPacket(PKT_RANCH_STATE, packet);
}

void AcceptRanchRequest(const RanchRequest& request) {
    if (!gIsHost || !RanchEnabled() || request.slot >= MM_COOP_SLOTS ||
        request.cycleEpoch != gCycleEpoch || request.count == 0 || request.count > RanchSync::kAliens ||
        request.kills > RanchSync::kMaxKills || request.phase < RanchSync::Waiting ||
        request.phase > RanchSync::Failure || request.hitLane < -1 || request.hitLane >= request.count) return;
    if (!gRanchKnown) {
        RanchRequest local = MakeRanchRequest(request.count, false);
        RanchSync::State seed;
        seed.revision = 1;
        seed.count = request.count;
        seed.kills = std::max(local.kills, request.kills);
        seed.phase = local.phase == RanchSync::Success || request.phase == RanchSync::Success ? RanchSync::Success
                     : local.phase == RanchSync::Failure || request.phase == RanchSync::Failure ? RanchSync::Failure
                                                                                              : RanchSync::Waiting;
        for (int i = 0; i < RanchSync::kAliens; ++i) {
            seed.spawnOffset[i] = std::max(local.spawnOffset[i], request.spawnOffset[i]);
        }
        if (!RanchSync::Valid(seed)) return;
        // Loading the ranch after the event cannot turn an unattended night
        // into a win. A mission already running is finished by Advance instead.
        if (seed.phase == RanchSync::Waiting &&
            (CURRENT_DAY > 1 || (CURRENT_DAY == 1 && CURRENT_TIME >= RanchSync::kEnd &&
                                 CURRENT_TIME < RanchSync::Clock(6, 0)))) seed.phase = RanchSync::Failure;
        gRanch = seed;
        gRanchKnown = true;
    }
    if (request.defending) {
        gRanchDefenderSeen = true;
        gRanchDefenderFrame = gCoopFrame;
        if (gRanch.phase == RanchSync::Waiting) RanchSync::Advance(gRanch, CURRENT_DAY, CURRENT_TIME, true);
    }
    if (request.hitLane >= 0) {
        RanchSync::Hit(gRanch, request.hitLane, request.generation, CURRENT_DAY, CURRENT_TIME);
    }
    ApplyRanchProgress();
    SendRanchState();
}

void AcceptRanchState(const RanchPacket& packet) {
    if (gIsHost || gSyncMode != 1 || packet.cycleEpoch != gCycleEpoch || !RanchSync::Valid(packet.state) ||
        (gRanchKnown && packet.state.revision < gRanch.revision)) return;
    gRanch = packet.state;
    gRanchKnown = true;
    ApplyRanchProgress();
}

void PublishRanch() {
    if (!RanchEnabled() || !gRanchKnown) return;
    bool changed = gIsHost && RanchSync::Advance(gRanch, CURRENT_DAY, CURRENT_TIME,
                          gRanchDefenderSeen && gCoopFrame - gRanchDefenderFrame < 30);
    ApplyRanchProgress();
    // Periodic snapshots restore joiners and reconnects, including players
    // outside the ranch. Hits and results are also sent immediately.
    if (gIsHost && (changed || gCoopFrame % 10 == 0)) SendRanchState();
}

int RanchInvasionState(int count, bool defending) {
    if (!RanchEnabled() || count < 1 || count > RanchSync::kAliens) return -1;
    if (!gRanchKnown) gRanch.count = count;
    if (!gRanchRequested || gCoopFrame - gRanchRequestFrame >= 10) {
        RanchRequest request = MakeRanchRequest(count, defending);
        if (gIsHost) AcceptRanchRequest(request);
        else SendPacket(PKT_RANCH_REQUEST, request);
        gRanchRequestFrame = gCoopFrame;
        gRanchRequested = true;
    }
    ApplyRanchProgress();
    if (gRanchKnown && gRanch.phase != RanchSync::Waiting) return gRanch.phase;
    if (CHECK_WEEKEVENTREG(WEEKEVENTREG_DEFENDED_AGAINST_ALIENS)) return RanchSync::Success;
    // While awaiting the host, keep the handler alive so it can receive the
    // result. A stale local save must not enter its terminal failure action.
    return CURRENT_DAY == 1 && (CURRENT_TIME < RanchSync::kStart || CURRENT_TIME >= RanchSync::Clock(6, 0))
               ? RanchSync::Waiting : RanchSync::Active;
}

int RanchAlienSync(int index, uint32_t* generation) {
    if (!RanchEnabled() || index < 0 || index >= RanchSync::kAliens) return false;
    if (gRanchKnown) {
        ApplyRanchProgress();
        *generation = gRanch.generation[index];
    }
    return true;
}

int RanchAlienHit(int index, uint32_t generation) {
    if (!RanchEnabled() || index < 0 || index >= gRanch.count) return false;
    RanchRequest request = MakeRanchRequest(gRanch.count, true, index, generation);
    if (gIsHost) AcceptRanchRequest(request);
    else SendPacket(PKT_RANCH_REQUEST, request);
    return true;
}

} // namespace coop
