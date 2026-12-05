#!/usr/bin/env python3
"""Run production dismount and jump-input code with mocked engine services."""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
player_source = (ROOT / "mm/src/overlays/actors/ovl_player_actor/z_player.c").read_text()
jump_source = (ROOT / "mm/2s2h/Enhancements/Player/ManualJump.cpp").read_text()
horse_header = (ROOT / "mm/src/overlays/actors/ovl_En_Horse/z_en_horse.h").read_text()
horse_source = (ROOT / "mm/src/overlays/actors/ovl_En_Horse/z_en_horse.c").read_text()
actor_source = (ROOT / "mm/src/code/z_actor.c").read_text()


def block(source, start):
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def function(source, name):
    match = re.search(r"^(?:static )?(?:void|s32|bool) " + name + r"\([^;]*?\) \{", source, re.M)
    assert match, name
    return re.sub(r"\bthis\b", "self", block(source, match.start()))


marker = "COND_HOOK(OnPassPlayerInputs, CVAR, [](Input* input) "
hook = "void PassPlayerInputs(Input* input) " + block(jump_source, jump_source.index(marker) + len(marker))
prefix = r'''
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
using s32 = int; using s16 = int16_t; using f32 = float; using s8 = int8_t;
constexpr int BTN_A = 0x8000, BTN_B = 0x4000, BTN_CUSTOM_MODIFIER2 = 0x80;
#define CHECK_BTN_ALL(v,m) (((v) & (m)) == (m))
'''
# Keep the actual action values and horse eligibility macros in the test.
prefix += re.search(r"typedef enum EnHorseAction \{.*?\} EnHorseAction;", horse_header, re.S)[0] + "\n"
prefix += re.search(r"typedef enum HorseType \{.*?\} HorseType;", horse_header, re.S)[0] + "\n"
for name in ("ENHORSE_JUMPING", "ENHORSE_UNRIDEABLE", "ENHORSE_FLAG_6", "ENHORSE_FLAG_19", "ENHORSE_FLAG_25",
             "EN_HORSE_CHECK_1", "EN_HORSE_CHECK_4"):
    lines = horse_header.splitlines()
    index = next(i for i, line in enumerate(lines) if re.match(r"#define " + name + r"(?:\s|\()", line))
    definition = [lines[index]]
    while definition[-1].rstrip().endswith("\\"):
        index += 1
        definition.append(lines[index])
    prefix += "\n".join(definition) + "\n"
header = (ROOT / "mm/include/z64player.h").read_text()
for name, value in re.findall(r"^#define (PLAYER_STATE[123]_[A-Z0-9_]+)\s+([^\n/]+)", header, re.M):
    prefix += f"#define {name} {value}\n"
prefix += r'''
constexpr int CS_STATE_IDLE = 0, TRANS_TRIGGER_OFF = 0, TRANS_MODE_OFF = 0;
constexpr int GAMEMODE_NORMAL = 0, GAMEOVER_INACTIVE = 0, MSGMODE_NONE = 0;
constexpr int PLAYER_FORM_GORON = 1, PLAYER_FORM_HUMAN = 4, BGCHECKFLAG_GROUND = 1;
constexpr int JUMP_BUFFER_FRAMES = 10, SDL_CONTROLLER_BUTTON_X = 2;
struct Vec3f { float x = 0, y = 0, z = 0; };
struct CollisionPoly {} poly;
struct Actor {
    Actor* child = nullptr;
    struct { Vec3f pos; } world;
    float speed = 0;
    CollisionPoly* floorPoly = nullptr;
    int floorBgId = 0, bgCheckFlags = BGCHECKFLAG_GROUND;
};
struct PlayState;
struct Player {
    Actor actor;
    Actor *rideActor = nullptr, *focusActor = nullptr;
    uint32_t stateFlags1 = 0, stateFlags2 = 0;
    struct { int actionVar2 = 99; } av2;
    int mountSide = -1, floorSfxOffset = 0, transformation = PLAYER_FORM_HUMAN;
    int zTargetActiveTimer = 0;
    float unk_B48 = 0;
    void (*actionFunc)(Player*, PlayState*) = nullptr;
};
struct EnHorse {
    Actor actor; int action = ENHORSE_ACTION_MOUNTED_IDLE, type = HORSE_TYPE_2;
    uint32_t stateFlags = 0;
    bool playerControlled = true;
    int noInputTimer = 0, noInputTimerMax = 0;
} horse;
struct Input { struct { uint16_t button = 0; } cur, press; } input;
Input* sPlayerControlInput = &input;
struct PlayState {
    struct { int state = 0; } csCtx, pauseCtx, gameOverCtx;
    struct { int msgMode = MSGMODE_NONE, currentTextId = 0; } msgCtx;
    int colCtx = 0, sceneId = 1, transitionTrigger = 0, transitionMode = 0;
} play;
Player player;
PlayState* gPlayState = &play;
struct { int gameMode = GAMEMODE_NORMAL;
    struct { struct { struct { int health = 16; } playerData; } saveInfo; } save;
} gSaveContext;
#define GET_PLAYER(p) (&::player)
#define IS_PAUSED(p) ((p)->state != 0)
Vec3f sHorseDismountLanding;
Actor* sHorseDismountActor = nullptr;
s16 sHorseDismountScene = 0;
s32 sHorseDismountHasLanding = false;
bool transition = false, fallbackAvailable = false;
int safeSides = 3, floorChecks = 0, jumps = 0, jumpAttacks = 0, coyoteUpdates = 0;
int gPlayerAnim_link_uma_left_down = 0, gPlayerAnim_link_uma_right_down = 0;
bool sJumpButtonHeld = false, sPendingJump = false, sPendingJumpAttack = false;
bool sInManualJump = false, sWasGrounded = true;
s16 sJumpAttackWindow = 0, sCoyoteFrames = 0, sJumpBuffer = 0, sChainWindow = 0;
f32 sCoyoteSpeed = 0; s8 sNextChain = 0;
void Player_Action_52(Player*, PlayState*) {}
void Player_Action_53(Player*, PlayState*) {}
bool func_8082DA90(PlayState*) { return transition; }
bool Play_InCsMode(PlayState*) { return false; }
bool Player_InBlockingCsMode(PlayState*, Player*) { return false; }
bool func_80847A94(PlayState*, Player*, int side, float* floorY) {
    ++floorChecks; *floorY = 0; return safeSides & (1 << side);
}
bool Player_FindNearbyHorseDismount(PlayState*, Player*, int, Vec3f* pos,
                                  CollisionPoly** p, int* bg, int* side) {
    *pos = {45, 0, 0}; *p = &poly; *bg = 0; *side = 0; return fallbackAvailable;
}
int SurfaceType_GetSfxOffset(int*, CollisionPoly*, int) { return 0; }
void Player_SetAction_PreserveMoveFlags(PlayState*, Player* p, void (*action)(Player*, PlayState*), int) {
    p->actionFunc = action;
}
void Player_Anim_PlayOnce(PlayState*, Player*, int*) {}
int EnHorse_GetMountSide(EnHorse*, PlayState*) { return 0; }
bool MmCoop_RequestHorseMount(Actor*, int) { return true; }
void Actor_SetRideActor(PlayState*, Actor*, int) {}
void EnHorse_Freeze(EnHorse* h, PlayState*) { h->action = ENHORSE_ACTION_FROZEN; }
bool JumpButtonHeld(Input* p) { return CHECK_BTN_ALL(p->cur.button, BTN_CUSTOM_MODIFIER2); }
bool PickerShouldersHeld(Input*) { return false; }
void ModernControls_Translate(Input*) {}
void UpdateCoyote(Player*) { ++coyoteUpdates; }
void RequestJump(Player*) { sPendingJump = true; }
void DoPendingJump(Player*) { if (sPendingJump) { ++jumps; sPendingJump = false; } }
void DoPendingJumpAttack(Player*) { if (sPendingJumpAttack) { ++jumpAttacks; sPendingJumpAttack = false; } }
static bool CanManualJump(Player*);
bool CanStartJump(Player* p) { return CanManualJump(p); }
'''
production = "\n".join([
    function(actor_source, "Actor_HasRider"),
    function(actor_source, "Actor_HasNoRider"),
    function(horse_source, "EnHorse_MountDismount"),
    function(player_source, "func_80847BF0"),
    function(jump_source, "CanManualJump"),
    function(jump_source, "ResetJumpState"),
    function(jump_source, "JumpButtonPressed"),
    hook,
])
checks = r'''
void Reset() {
    player = Player{}; horse = EnHorse{}; play = PlayState{}; input = Input{};
    player.rideActor = &horse.actor; horse.actor.child = &player.actor;
    player.stateFlags1 = PLAYER_STATE1_800000; player.actionFunc = Player_Action_52;
    input.cur.button = input.press.button = BTN_A;
    transition = fallbackAvailable = false; safeSides = 3; floorChecks = 0;
    jumps = jumpAttacks = coyoteUpdates = 0; sJumpButtonHeld = false; ResetJumpState();
}
int main() {
    // Even a stale idle/frozen action must not authorize dismount at speed.
    int normalActions[] = { ENHORSE_ACTION_MOUNTED_IDLE, ENHORSE_ACTION_FROZEN,
                            ENHORSE_ACTION_MOUNTED_IDLE_WHINNYING };
    float speeds[] = {0.51f, 1.0f, 6.0f, 12.0f, -1.0f};
    for (int action : normalActions) for (float speed : speeds) {
        Reset(); horse.action = action; horse.actor.speed = speed;
        assert(!func_80847BF0(&player, &play));
        assert(horse.actor.child == &player.actor && horse.actor.speed == speed);
        assert(player.actionFunc == Player_Action_52 && floorChecks == 0);
    }
    // A zero-speed frame during acceleration/jumping is not a safe recovery state.
    int movingActions[] = {ENHORSE_ACTION_MOUNTED_WALK, ENHORSE_ACTION_MOUNTED_TROT,
                           ENHORSE_ACTION_MOUNTED_GALLOP, ENHORSE_ACTION_LOW_JUMP,
                           ENHORSE_ACTION_HIGH_JUMP};
    for (int action : movingActions) {
        Reset(); horse.action = action;
        assert(!func_80847BF0(&player, &play));
        assert(horse.actor.child == &player.actor);
    }
    int stoppedActions[] = { ENHORSE_ACTION_MOUNTED_IDLE, ENHORSE_ACTION_MOUNTED_TURN,
                            ENHORSE_ACTION_STOPPING, ENHORSE_ACTION_REVERSE };
    for (int action : stoppedActions) {
        Reset(); horse.action = action; horse.actor.speed = 0.25f;
        assert(func_80847BF0(&player, &play));
        assert(horse.actor.child == nullptr && horse.actor.speed == 0.0f);
        assert(player.actionFunc == Player_Action_53);
        EnHorse_MountDismount(&horse, &play);
        assert(!horse.playerControlled && horse.action == ENHORSE_ACTION_FROZEN);
        assert(horse.noInputTimer == 35);
    }
    Reset(); input.press.button = 0;
    assert(!func_80847BF0(&player, &play));
    Reset(); transition = true;
    assert(!func_80847BF0(&player, &play));
    Reset(); safeSides = 0;
    assert(!func_80847BF0(&player, &play));
    assert(horse.actor.child == &player.actor);
    Reset(); safeSides = 0; fallbackAvailable = true;
    assert(func_80847BF0(&player, &play) && sHorseDismountHasLanding);
    Reset(); horse.action = ENHORSE_ACTION_STOPPING; horse.stateFlags = ENHORSE_FLAG_19;
    assert(!func_80847BF0(&player, &play));
    Reset(); horse.action = ENHORSE_ACTION_STOPPING; horse.stateFlags = ENHORSE_JUMPING;
    assert(!func_80847BF0(&player, &play));
    // Scripted forced dismounts keep their vanilla exception.
    Reset(); horse.actor.speed = 8; horse.stateFlags = ENHORSE_FLAG_6; input = Input{};
    assert(func_80847BF0(&player, &play));

    Reset(); input.cur.button = BTN_CUSTOM_MODIFIER2;
    assert(!CanManualJump(&player));
    sJumpBuffer = 10; sPendingJump = sPendingJumpAttack = true; sJumpAttackWindow = 12;
    PassPlayerInputs(&input);
    assert(jumps == 0 && jumpAttacks == 0 && coyoteUpdates == 0);
    assert(sJumpBuffer == 0 && !sPendingJump && !sPendingJumpAttack && sJumpAttackWindow == 0);
    assert(horse.actor.child == &player.actor && player.actionFunc == Player_Action_52);
    // Holding jump across dismount does not execute a previously buffered jump.
    player.stateFlags1 = 0;
    PassPlayerInputs(&input);
    assert(jumps == 0);
    input.cur.button = 0; PassPlayerInputs(&input);
    input.cur.button = BTN_CUSTOM_MODIFIER2; PassPlayerInputs(&input);
    assert(jumps == 1 && CanManualJump(&player));
    puts("PASS: A at speed stays mounted, acceleration cannot use recovery dismount, stationary dismount/landing, mounted jump buffers, on-foot jump");
}
'''
with tempfile.TemporaryDirectory(prefix="mm-dismount-test-") as temporary:
    source = Path(temporary) / "dismount.cpp"
    binary = Path(temporary) / "dismount"
    source.write_text(prefix + production + checks)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                    str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
