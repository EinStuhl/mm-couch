#!/usr/bin/env python3
"""Exercise production ranch protocol/actor logic with four isolated co-op seats.

Compile the actual reconciliation and mission handler functions with mocked
transport/engine services. No game, save files, or controllers are modified.
"""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
folder = ROOT / "mm/2s2h/Multiplayer"
network = "\n".join(path.read_text() for path in sorted(folder.glob("*.h")) + sorted(folder.glob("*.cpp")))
actor = (ROOT / "mm/src/overlays/actors/ovl_En_Invadepoh/z_en_invadepoh.c").read_text()
save_header = (ROOT / "mm/include/z64save.h").read_text()


def block(source, start):
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def function(source, name):
    match = re.search(r"^(?:void|int|s32|bool|RanchRequest) " + name + r"\([^;]*?\) \{", source, re.M)
    assert match, name
    body = re.sub(r"\bthis\b", "self", block(source, match.start()))
    return body.replace("coop::", "")


prefix = r'''
#include "2s2h/Multiplayer/RanchSync.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
using s32 = int; using f32 = float; using u32 = uint32_t;
constexpr int MM_COOP_SLOTS = 4, ALIEN_COUNT = 8;
constexpr int PKT_RANCH_STATE = 23, PKT_RANCH_REQUEST = 22;
#define CLOCK_TIME(h,m) RanchSync::Clock(h,m)
#define CLOCK_TIME_MINUTE CLOCK_TIME(0,1)
struct SaveContext {
    struct { struct { uint32_t alienInfo[7] = {}; uint8_t weekEventReg[100] = {}; } saveInfo; } save;
} gSaveContext;
int day = 1, timeOfDay = CLOCK_TIME(2,40);
#define CURRENT_DAY day
#define CURRENT_TIME timeOfDay
#define PACK_WEEKEVENTREG_FLAG(i,m) (((i) << 8) | (m))
#define CHECK_WEEKEVENTREG(f) (gSaveContext.save.saveInfo.weekEventReg[(f) >> 8] & ((f) & 255))
#define SET_WEEKEVENTREG(f) (gSaveContext.save.saveInfo.weekEventReg[(f) >> 8] |= ((f) & 255))
bool ready = true, gIsHost = true, gWelcome = true, gCoopConfigured = true;
int gSyncMode = 1, gCycleEpoch = 0;
uint8_t gLocalSlot = 0, gWeekSeen[100] = {}, gWeekKeepClear[100] = {};
uint32_t gCoopFrame = 1, gRanchDefenderFrame = 0, gRanchRequestFrame = 0;
bool gRanchKnown = false, gRanchDefenderSeen = false, gRanchRequested = false;
RanchSync::State gRanch;
bool SaveReady() { return ready; }
'''
for name in ("ALIEN_GET_SPAWN_TIME_OFFSET", "ALIEN_SET_SPAWN_TIME_OFFSET", "ALIEN_GET_KILL_COUNT",
             "ALIEN_SET_KILL_COUNT", "WEEKEVENTREG_DEFENDED_AGAINST_ALIENS",
             "WEEKEVENTREG_FAILED_TO_DEFEND_AGAINST_ALIENS"):
    lines = save_header.splitlines()
    i = next(i for i, line in enumerate(lines) if re.match(r"#define " + name + r"(?:\s|\()", line))
    definition = [lines[i]]
    while definition[-1].rstrip().endswith("\\"):
        i += 1
        definition.append(lines[i])
    prefix += "\n".join(definition) + "\n"
for name in ("RanchRequest", "RanchPacket"):
    prefix += block(network, network.index("struct " + name + " {")) + ";\n"
prefix += r'''
std::vector<RanchRequest> requests;
std::vector<RanchPacket> snapshots;
void SendPacket(int type, const RanchRequest& packet) { assert(type == PKT_RANCH_REQUEST); requests.push_back(packet); }
void SendPacket(int type, const RanchPacket& packet) { assert(type == PKT_RANCH_STATE); snapshots.push_back(packet); }
'''
production = "\n".join(function(network, name) for name in (
    "RanchEnabled", "ApplyRanchProgress", "MakeRanchRequest", "SendRanchState", "AcceptRanchRequest",
    "AcceptRanchState", "PublishRanch", "RanchInvasionState", "RanchAlienSync", "RanchAlienHit",
    "MmCoop_RanchInvasionState", "MmCoop_RanchAlienSync", "MmCoop_RanchAlienHit"))
prefix_actor = r'''
enum { INVASION_STATE_NONE, INVASION_STATE_WAIT, INVASION_STATE_ACTIVE, INVASION_STATE_SUCCESS, INVASION_STATE_FAILURE };
constexpr int AT_ON = 1, AT_HIT = 2, AC_ON = 1, AC_HIT = 2, OC1_ON = 1, OC1_HIT = 2;
constexpr int ACTOR_FLAG_MINIMAP_ICON_ENABLED = 1, ACTOR_FLAG_ATTENTION_ENABLED = 2;
constexpr int COLORFILTER_COLORFLAG_RED = 0, COLORFILTER_BUFFLAG_OPA = 0, NA_SE_EN_INVADER_DEAD = 0;
constexpr int ACTOR_EN_CLEAR_TAG = 0, CLEAR_TAG_SMOKE = 0, ITEM00_ARROWS_30 = 0;
#define CLEAR_TAG_PARAMS(v) (v)
#define CLAMP(v,lo,hi) std::clamp(v,lo,hi)
#define DEATH_SCALE 0.000001f
struct PlayState { int colChkCtx = 0, actorCtx = 0; } play;
struct Vec3f { float x = 0, y = 0, z = 0; };
struct Actor {
    int params = 0, flags = 0;
    float speed = 0, gravity = 0;
    Vec3f velocity, scale;
    struct { Vec3f pos; struct { int y = 0; } rot; } world;
    void (*draw)(Actor*, PlayState*) = nullptr;
};
struct Collider { struct { int atFlags = 0, acFlags = 0, ocFlags1 = 0; Actor* ac = nullptr; } base; };
struct EnInvadepoh;
using Action = void (*)(EnInvadepoh*, PlayState*);
struct EnInvadepoh {
    Actor actor; Collider collider; int skelAnime = 0, timer = 0, frameCounter = 0;
    uint32_t coopRanchGeneration = 0;
    int alienCount = 8, currentPoint = 0, alpha = 0, eyeBeamAlpha = 0, isAnimFinished = 0;
    bool pathCompleted = false, shouldDraw = false, shouldDrawDeathFlash = false;
    float pathProgress = 0; Vec3f deathFlashScale; Action actionFunc = nullptr;
};
EnInvadepoh* sAliens[8] = {};
int sInvasionState = INVASION_STATE_NONE;
int drops = 0, nativeRespawns = 0, nativeKills = 0;
int gAlienJerkingAnim = 0, gAlienDeathAnim = 0;
#define EN_INVADEPOH_GET_INDEX(a) ((a)->params & 7)
void EnInvadepoh_InvasionHandler_SetClosestAlienThreat(EnInvadepoh*) {}
void EnInvadepoh_InvasionHandler_SetupStartSuccessCutscene(EnInvadepoh* p) { sInvasionState = INVASION_STATE_SUCCESS; p->actionFunc = nullptr; }
void EnInvadepoh_InvasionHandler_SetupStartFailureCutscene(EnInvadepoh* p) { sInvasionState = INVASION_STATE_FAILURE; p->actionFunc = nullptr; }
s32 EnInvadepoh_Alien_GetSpawnTime(s32 index) { return CLOCK_TIME(2,30) + ALIEN_GET_SPAWN_TIME_OFFSET(index); }
s32 EnInvadepoh_Alien_GetCurrentPoint(EnInvadepoh*) { return 0; }
void EnInvadepoh_Alien_SetRespawnTime(int) { ++nativeRespawns; }
void EnInvadepoh_Alien_AddKill() { ++nativeKills; }
void EnInvadepoh_Alien_FloatForward(EnInvadepoh*, PlayState*) {}
void EnInvadepoh_Alien_WarpIn(EnInvadepoh*, PlayState*) {}
void EnInvadepoh_Alien_WaitForInvasion(EnInvadepoh*, PlayState*) {}
void EnInvadepoh_Alien_SetupWarpIn(EnInvadepoh* p) { p->actionFunc = EnInvadepoh_Alien_WarpIn; }
void EnInvadepoh_Alien_Draw(Actor*, PlayState*) {}
void EnInvadepoh_Alien_DoNothing(EnInvadepoh*) {}
void EnInvadepoh_Alien_PathUpdate(EnInvadepoh*, PlayState*) {}
void EnInvadepoh_Alien_StepYawAlongPath(EnInvadepoh*, int, int) {}
void EnInvadepoh_Alien_Knockback(EnInvadepoh*, PlayState*) {}
void EnInvadepoh_SnapToFloor(EnInvadepoh*) {}
void EnInvadepoh_SpawnWarpEffect(Vec3f*) {}
void Animation_PlayLoop(...) {}
void Actor_SetColorFilter(...) {}
void Actor_SetScale(...) {}
void Actor_Kill(...) {}
void Actor_Spawn(...) {}
void SoundSource_PlaySfxAtFixedWorldPos(...) {}
void Enemy_StartFinishingBlow(...) {}
void Item_DropCollectible(...) { ++drops; }
void Math_Vec3f_Copy(Vec3f* to, const Vec3f* from) { *to = *from; }
int SkelAnime_Update(...) { return 0; }
void Collider_UpdateCylinder(...) {}
void CollisionCheck_SetAT(...) {}
void CollisionCheck_SetAC(...) {}
void CollisionCheck_SetOC(...) {}
void EnInvadepoh_Alien_WaitToRespawn(EnInvadepoh*, PlayState*);
void EnInvadepoh_Alien_Damaged(EnInvadepoh*, PlayState*);
void EnInvadepoh_Alien_Dead(EnInvadepoh*, PlayState*);
void EnInvadepoh_Alien_SetupDead(EnInvadepoh*);
'''
production_actor = "\n".join(function(actor, name) for name in (
    "EnInvadepoh_InvasionHandler_Handle", "EnInvadepoh_Alien_PathComputeProgress",
    "EnInvadepoh_Alien_SetupWaitToRespawn", "EnInvadepoh_Alien_WaitToRespawn",
    "EnInvadepoh_Alien_SetupDamaged", "EnInvadepoh_Alien_Damaged", "EnInvadepoh_Alien_SetupDead",
    "EnInvadepoh_Alien_Dead", "EnInvadepoh_Alien_Update"))

checks = r'''
struct Seat {
    int slot; SaveContext save; RanchSync::State ranch;
    bool known = false, defenderSeen = false, requested = false;
    uint32_t defenderFrame = 0, requestFrame = 0;
};
Seat seats[4] = {{0}, {1}, {2}, {3}};
void Load(int slot) {
    auto& p = seats[slot];
    gLocalSlot = slot; gIsHost = slot == 0; gSaveContext = p.save; gRanch = p.ranch;
    gRanchKnown = p.known; gRanchDefenderSeen = p.defenderSeen; gRanchRequested = p.requested;
    gRanchDefenderFrame = p.defenderFrame; gRanchRequestFrame = p.requestFrame;
}
void Store() {
    auto& p = seats[gLocalSlot];
    p.save = gSaveContext; p.ranch = gRanch; p.known = gRanchKnown;
    p.defenderSeen = gRanchDefenderSeen; p.requested = gRanchRequested;
    p.defenderFrame = gRanchDefenderFrame; p.requestFrame = gRanchRequestFrame;
}
void Deliver() {
    Load(0);
    for (auto request : requests) AcceptRanchRequest(request);
    requests.clear(); PublishRanch(); Store();
    for (int slot = 1; slot < 4; ++slot) {
        Load(slot);
        for (auto packet : snapshots) AcceptRanchState(packet);
        Store();
    }
    snapshots.clear();
}
int main() {
    // Player 2 starts the mission while the host is elsewhere. All four seats
    // receive the same schedule, without requiring a local enemy-health drop.
    Load(1);
    assert(RanchInvasionState(8, true) == RanchSync::Active);
    Store(); Deliver();
    assert(seats[0].ranch.phase == RanchSync::Active);
    for (auto& p : seats) assert(p.known && p.ranch.count == 8);
    auto initial = seats[0].ranch;
    // Simultaneous different lanes add up, same-incarnation duplicates don't.
    Load(1);
    sInvasionState = INVASION_STATE_ACTIVE;
    EnInvadepoh shotAlien; Actor arrow;
    shotAlien.actionFunc = EnInvadepoh_Alien_FloatForward;
    shotAlien.collider.base.acFlags = AC_ON | AC_HIT;
    shotAlien.collider.base.ac = &arrow;
    EnInvadepoh_Alien_Update(&shotAlien.actor, &play);
    assert(shotAlien.actionFunc == EnInvadepoh_Alien_Damaged);
    assert(requests.size() == 1 && requests[0].hitLane == 0);
    Store();
    Load(2); assert(RanchAlienHit(1, 0)); assert(RanchAlienHit(0, 0)); Store();
    Deliver();
    assert(seats[0].ranch.kills == 2);
    for (auto& p : seats) {
        assert(p.ranch.generation[0] == 1 && p.ranch.generation[1] == 1);
        assert(p.ranch.spawnOffset[0] > initial.spawnOffset[0]);
        assert(std::memcmp(&p.save, &seats[0].save, sizeof(p.save)) == 0);
    }
    // A late join/reconnect is restored by a periodic snapshot. Old snapshots
    // and requests from the last Song-of-Time cycle cannot roll progress back.
    Load(3); gRanchKnown = false; gRanch = {}; gSaveContext = {}; Store();
    Load(0); SendRanchState(); Store(); Deliver();
    Load(3);
    assert(gRanch.kills == 2);
    AcceptRanchState({gCycleEpoch, initial}); assert(gRanch.kills == 2);
    RanchPacket wrongCycle = {gCycleEpoch - 1, gRanch};
    wrongCycle.state.revision += 100;
    AcceptRanchState(wrongCycle); assert(gRanch.revision == seats[0].ranch.revision);
    Store();
    // Shared spawn offsets drive the actual native path math back to the
    // start. A local stale pathCompleted flag must not independently fail it.
    Load(2); sInvasionState = INVASION_STATE_ACTIVE;
    EnInvadepoh alien, handler;
    alien.pathCompleted = true; sAliens[0] = &alien;
    EnInvadepoh_Alien_PathComputeProgress(&alien);
    assert(alien.pathProgress == 0.0f);
    EnInvadepoh_InvasionHandler_Handle(&handler, &play);
    assert(sInvasionState == INVASION_STATE_ACTIVE);
    uint32_t generation = 0;
    assert(MmCoop_RanchAlienSync(0, &generation) && generation == 1);
    // The actual native actor receives a remote kill, plays its death once,
    // drops arrows, and waits to respawn without incrementing progress again.
    EnInvadepoh remoteAlien;
    remoteAlien.actionFunc = EnInvadepoh_Alien_FloatForward;
    remoteAlien.pathCompleted = true;
    for (int frame = 0; frame < 20; ++frame) EnInvadepoh_Alien_Update(&remoteAlien.actor, &play);
    assert(!remoteAlien.pathCompleted && remoteAlien.coopRanchGeneration == 1);
    assert(remoteAlien.actionFunc == EnInvadepoh_Alien_WaitToRespawn);
    assert(drops == 1 && nativeKills == 0 && nativeRespawns == 0 && gRanch.kills == 2);
    assert(!(remoteAlien.collider.base.acFlags & AC_ON));
    Store();
    // Four players defend the eight lanes through the entire night. Repeated
    // deaths can respawn, and the native handler sees the same earned result.
    for (int minute = 180; minute < 315; minute += 30) {
        timeOfDay = CLOCK_TIME(0, minute); gCoopFrame += 10;
        for (int lane = 0; lane < 8; ++lane) {
            Load(1 + lane % 3);
            RanchAlienHit(lane, gRanch.generation[lane]); Store();
        }
        Deliver();
        assert(seats[0].ranch.phase == RanchSync::Active);
    }
    timeOfDay = CLOCK_TIME(5,15); gCoopFrame += 10; Deliver();
    for (int slot = 0; slot < 4; ++slot) {
        Load(slot);
        assert(gRanch.phase == RanchSync::Success && gRanch.kills == RanchSync::kMaxKills);
        assert(CHECK_WEEKEVENTREG(WEEKEVENTREG_DEFENDED_AGAINST_ALIENS));
        assert(!CHECK_WEEKEVENTREG(WEEKEVENTREG_FAILED_TO_DEFEND_AGAINST_ALIENS));
        // Even a stale failure flag from the old general OR packet is repaired.
        SET_WEEKEVENTREG(WEEKEVENTREG_FAILED_TO_DEFEND_AGAINST_ALIENS);
        ApplyRanchProgress();
        assert(!CHECK_WEEKEVENTREG(WEEKEVENTREG_FAILED_TO_DEFEND_AGAINST_ALIENS));
        sInvasionState = INVASION_STATE_ACTIVE;
        EnInvadepoh_InvasionHandler_Handle(&handler, &play);
        assert(sInvasionState == INVASION_STATE_SUCCESS);
        Store();
    }
    // An undefended lane causes one shared failure, which is terminal even
    // after 5:15. A later cycle can start from an empty schedule.
    Load(0); gRanch = {}; gRanchKnown = false; gSaveContext = {}; ++gCycleEpoch;
    timeOfDay = CLOCK_TIME(2,40);
    auto seed = MakeRanchRequest(8, true); AcceptRanchRequest(seed);
    timeOfDay = RanchSync::kStart + RanchSync::kTravel; PublishRanch();
    assert(gRanch.phase == RanchSync::Failure);
    assert(CHECK_WEEKEVENTREG(WEEKEVENTREG_FAILED_TO_DEFEND_AGAINST_ALIENS));
    timeOfDay = CLOCK_TIME(5,15); PublishRanch();
    assert(gRanch.phase == RanchSync::Failure && !RanchAlienHit(-1, 0));
    RanchSync::State next; next.count = 8; next.phase = RanchSync::Waiting;
    assert(RanchSync::Advance(next, 1, CLOCK_TIME(2,40), true));
    assert(next.phase == RanchSync::Active && next.kills == 0);
    RanchSync::State late; late.count = 8; late.phase = RanchSync::Waiting;
    RanchSync::Advance(late, 1, CLOCK_TIME(5,30), true);
    assert(late.phase == RanchSync::Failure); // Returning after an unattended night.
    // Native behavior is still used outside shared-progress mode.
    auto saved = gRanch;
    gRanch = {}; gRanchKnown = false; gRanchRequested = false;
    gIsHost = gWelcome = false; timeOfDay = CLOCK_TIME(4,30);
    assert(RanchInvasionState(8, false) == RanchSync::Active); // Joining before WELCOME.
    gCoopConfigured = false;
    assert(RanchInvasionState(8, false) == -1); // Ordinary offline play.
    gRanch = saved; gRanchKnown = true; gIsHost = gWelcome = gCoopConfigured = true;
    RanchSync::State skipped; skipped.count = 8; skipped.phase = RanchSync::Active;
    RanchSync::Advance(skipped, 2, CLOCK_TIME(6,0), true);
    assert(skipped.phase == RanchSync::Failure); // Skipping the night is not a win.
    gSyncMode = 2; assert(RanchInvasionState(8, true) == -1);
    sInvasionState = INVASION_STATE_ACTIVE;
    timeOfDay = CLOCK_TIME(5,15);
    EnInvadepoh_InvasionHandler_Handle(&handler, &play);
    assert(sInvasionState == INVASION_STATE_SUCCESS);
    remoteAlien.timer = 1;
    EnInvadepoh_Alien_Dead(&remoteAlien, &play);
    assert(nativeKills == 1 && nativeRespawns == 1); // Native respawn stays intact.
    puts("PASS: four-seat ranch defense, remote/simultaneous kills, duplicate rejection, respawns, late join/reconnect, shared win/failure, stale cycle rejection, native fallback");
}
'''

# Ensure the production dispatch/reset/animation paths remain wired to the
# tested protocol, rather than accidentally reverting to generic actor death.
for token in ("case PKT_RANCH_REQUEST:", "case PKT_RANCH_STATE:", "PublishRanch();"):
    assert token in network
assert "gRanch = {};" in function(network, "ResetCycleWorld")
assert "ACTOR_EN_INVADEPOH" in function(network, "ActorMovesWithPlayers")
assert "ACTOR_EN_INVADEPOH" in function(network, "IsCombatant")
assert "MmCoop_RanchAlienHit" in function(actor, "EnInvadepoh_Alien_Update")
assert "previousGeneration !=" in function(actor, "EnInvadepoh_Alien_Update")
assert "MmCoop_RanchAlienSync" in function(actor, "EnInvadepoh_Alien_Dead")
with tempfile.TemporaryDirectory(prefix="mm-ranch-test-") as tmp:
    cpp = Path(tmp) / "ranch.cpp"
    binary = Path(tmp) / "ranch"
    cpp.write_text(prefix + production + prefix_actor + production_actor + checks)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                    "-Wno-missing-field-initializers", "-Wno-unused-variable", "-I", str(ROOT / "mm"),
                    str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
