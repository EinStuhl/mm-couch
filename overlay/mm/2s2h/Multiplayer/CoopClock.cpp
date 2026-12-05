#include "2s2h/Multiplayer/CoopInternal.h"

namespace coop {

void RememberClock() {
    gClockTime = gSaveContext.save.time;
    gClockDay = gSaveContext.save.day;
    gClockSpeed = gSaveContext.save.timeSpeedOffset;
    gClockInit = true;
}

void ApplyTime(const TimePacket& packet) {
    if (gSyncMode != 1 || gPlayState == nullptr) {
        return;
    }
    if (packet.cycleEpoch < gCycleEpoch) {
        return;
    }
    ApplyRemoteCycle(packet.cycleEpoch);
    if (packet.clockGen < gClockGen) {
        return;
    }
    bool jump = packet.jump != 0;
    if (gIsHost && !jump) {
        return;
    }
    if (!jump && gPlayState->csCtx.state != CS_STATE_IDLE) {
        return;
    }
    Player* player = GET_PLAYER(gPlayState);
    if (!jump && player != nullptr && player->csAction != PLAYER_CSACTION_NONE) {
        return;
    }
    if (packet.clockGen > gClockGen) {
        gClockGen = packet.clockGen;
    }
    gApplyingRemoteTime = true;
    if (packet.day == gSaveContext.save.day + 1) {
        Sram_IncrementDay();
    }
    gSaveContext.save.time = packet.time;
    gSaveContext.save.day = packet.day;
    gSaveContext.save.isNight = packet.isNight;
    gSaveContext.save.timeSpeedOffset = packet.timeSpeed;
    RememberClock();
    gApplyingRemoteTime = false;
    if (gIsHost && jump) {
        gLastTimeHash = 0;
    }
}

void PublishClock(bool jump) {
    if (gSyncMode != 1 || !SaveReady()) {
        return;
    }
    if (!gIsHost && !jump) {
        return;
    }
    TimePacket time = {};
    time.time = gSaveContext.save.time;
    time.day = gSaveContext.save.day;
    time.isNight = gSaveContext.save.isNight;
    time.timeSpeed = gSaveContext.save.timeSpeedOffset;
    time.jump = jump ? 1 : 0;
    time.cycleEpoch = gCycleEpoch;
    time.clockGen = gClockGen;
    uint32_t timeHash = HashBytes(&time, sizeof(time));
    if (!jump && timeHash == gLastTimeHash) {
        return;
    }
    if (gIsHost) {
        gLastTimeHash = timeHash;
    }
    SendPacket(PKT_TIME, time);
}

/* Song of Double Time and Inverted Song of Time write the clock directly. A
 * client used to have that overwritten by the host's next tick. */
void NoteClockJump() {
    if (!SaveReady() || gSyncMode != 1) {
        return;
    }
    uint16_t now = gSaveContext.save.time;
    int32_t day = gSaveContext.save.day;
    int32_t speed = gSaveContext.save.timeSpeedOffset;
    if (!gClockInit) {
        RememberClock();
        return;
    }
    int delta = static_cast<int>(now) - static_cast<int>(gClockTime);
    bool wrap = gClockTime > 0xF000 && now < 0x1000;
    bool jump = day != gClockDay || speed != gClockSpeed || (!wrap && (delta > 40 || delta < -40));
    RememberClock();
    if (gApplyingRemoteTime || !jump) {
        return;
    }
    gClockGen++;
    PublishClock(true);
}

} // namespace coop
