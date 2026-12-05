#!/usr/bin/env python3
"""Exercise the production mounted input, aiming and camera selection code.

Engine services are mocked; this does not replace a rendered controller test.
Run: python3 tests/mounted_bow_regression.py
"""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
player_source = (ROOT / "mm/src/overlays/actors/ovl_player_actor/z_player.c").read_text()
picker_source = (ROOT / "mm/2s2h/Enhancements/Equipment/WeaponPicker.cpp").read_text()
freelook_source = (ROOT / "mm/2s2h/Enhancements/Camera/FreeLook.cpp").read_text()


def function(source, name):
    match = re.search(r"^(?:static )?(?:void|s32|bool) " + name + r"\([^;]*?\) \{", source, re.M)
    assert match, name
    start = match.start()
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return re.sub(r"\bthis\b", "self", source[start:end])


prefix = r'''
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using s32 = int; using s16 = int16_t; using f32 = float;
constexpr int BTN_B = 0x4000, BTN_DUP = 0x800, BTN_Z = 0x2000;
constexpr int BTN_A = 0x8000, BTN_CUSTOM_MODIFIER2 = 0x80;
constexpr int PLAYER_STATE1_8 = 8, PLAYER_STATE1_800000 = 0x800000;
constexpr int PLAYER_FORM_HUMAN = 4, PLAYER_FORM_DEKU = 3, PLAYER_MASK_BUNNY = 5;
constexpr int PLAYER_IA_BOW = 9, PLAYER_IA_BOW_LIGHT = 12, PLAYER_UNKAA5_3 = 3;
constexpr int PLAYER_UNKAA5_0 = 0;
constexpr int CAM_ID_MAIN = 0, CAM_MODE_NORMAL = 0, CAM_MODE_BOWARROW = 13;
constexpr int CAM_MODE_SLINGSHOT = 12, CAM_MODE_DEKUSHOOT = 3;
constexpr int CAM_MODE_ZORAFIN = 8, CAM_MODE_FIRSTPERSON = 6;
constexpr int EQUIP_SLOT_D_UP = 4, UNKAA6_ROT_FOCUS_Y = 1;
constexpr int VB_CONSIDER_BUNNY_HOOD_EQUIPPED = 0;
enum ItemId { ITEM_NONE, ITEM_BOW, ITEM_BOW_FIRE, ITEM_BOW_ICE, ITEM_BOW_LIGHT };
enum {
    GI_INVERT_FIRST_PERSON_AIM_X, GI_INVERT_FIRST_PERSON_AIM_Y,
    GI_INVERT_FIRST_PERSON_GYRO_X, GI_INVERT_FIRST_PERSON_GYRO_Y,
    GI_INVERT_FIRST_PERSON_RIGHT_STICK_X, GI_INVERT_FIRST_PERSON_RIGHT_STICK_Y,
    GI_INVERT_FIRST_PERSON_MOVING_X
};
#define CHECK_BTN_ALL(v, m) (((v) & (m)) == (m))
#define CHECK_BTN_ANY(v, m) (((v) & (m)) != 0)
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
struct Vec3 { float x = 0, y = 0, z = 0; };
struct Rot { s16 x = 0, y = 0, z = 0; };
struct Actor {
    int id = 0;
    struct { Rot rot; } shape;
    struct { Rot rot; Vec3 pos; } focus;
    struct { Vec3 pos; } world;
    struct { Vec3 displacement; } colChkInfo;
};
struct Input {
    struct { uint16_t button = 0; int right_stick_x = 0, right_stick_y = 0;
             float gyro_x = 0, gyro_y = 0; } cur;
    struct { uint16_t button = 0; int stick_x = 0, stick_y = 0; } press, rel;
};
struct PlayState;
struct Player {
    Actor actor;
    Actor* rideActor = nullptr;
    Actor* focusActor = nullptr;
    int stateFlags1 = 0, heldItemAction = 0, unk_AA5 = 0, transformation = PLAYER_FORM_HUMAN;
    int currentMask = 0, unk_AA6_rotFlags = 0;
    void (*actionFunc)(Player*, PlayState*) = nullptr;
};
struct PlayState { struct { Input input[1]; } state; int bButtonAmmoPlusOne = 0; } play;
struct Camera { int mode = CAM_MODE_NORMAL; } camera;
struct EnTest3 { Player player; int subCamId = 0; };
Player player;
PlayState *gPlayState = &play, *sCamPlayState = &play;
Input processed;
Input* sPlayerControlInput = &processed;
bool sMountedBowAttackHeld = false, sMountedBowHeld = false, sCanFreeLook = true;
ItemId selectedBow = ITEM_BOW;
#define GET_PLAYER(p) (&::player)
#define DPAD_GET_CUR_FORM_BTN_ITEM(slot) selectedBow
constexpr int ACTOR_PLAYER = 0;
void Player_Action_52(Player*, PlayState*) {}
void Player_Action_80(Player*, PlayState*) {}
void Player_Action_81(Player*, PlayState*) {}
int CVarGetInteger(const char* name, int fallback) {
    if (!std::strcmp(name, "gEnhancements.Camera.FirstPerson.MoveInFirstPerson") ||
        !std::strcmp(name, "gEnhancements.Camera.FirstPerson.RightStickEnabled")) return 1;
    return fallback;
}
float CVarGetFloat(const char*, float fallback) { return fallback; }
int GameInteractor_InvertControl(int) { return 1; }
bool GameInteractor_Should(int, bool value, Player*) { return value; }
bool func_800B7128(Player* p) { return p->stateFlags1 & PLAYER_STATE1_8; }
bool func_800B7118(Player* p) { return p->stateFlags1 & PLAYER_STATE1_8; }
bool func_8082EF20(Player*) { return false; }
float Math_CosS(int angle) { return std::cos(angle * (3.141592653589793 / 32768.0)); }
float Math_SinS(int angle) { return std::sin(angle * (3.141592653589793 / 32768.0)); }
void Math_SmoothStepToS(s16* value, int target, int, int, int) { *value = target; }
s16 func_80832754(Player* p, int) { return p->actor.focus.rot.y; }
void func_8083EA44(Player*, float) {}
Camera* Play_GetCamera(PlayState*, int) { return &camera; }
int Camera_CheckValidMode(Camera*, int) { return 1; }
int Camera_ChangeMode(Camera* c, int mode) { c->mode = mode; return mode; }
bool Player_IsZTargeting(Player*) { return false; }
bool Player_InCsMode(PlayState*) { return false; }
bool IsBombchuFocused() { return false; }
'''

production = "\n".join([
    function(picker_source, "IsMountedBowEquipped"),
    function(picker_source, "ApplyMountedBowControls"),
    function(player_source, "func_80831010"),
    function(player_source, "func_8083868C"),
    function(player_source, "Ship_HandleFirstPersonAiming"),
    function(freelook_source, "Camera_CanFreeLook"),
])

checks = r'''
void Frame(uint16_t held, bool attack = false, bool putaway = false) {
    processed = Input{};
    processed.cur.button = held;
    ApplyMountedBowControls(&processed, attack, putaway);
    assert(!(processed.cur.button & BTN_DUP));
    assert(!(processed.press.button & BTN_DUP));
    assert(!(processed.rel.button & BTN_DUP));
}
int main() {
    Actor horse;
    player.rideActor = &horse;
    player.stateFlags1 = PLAYER_STATE1_800000;
    player.actionFunc = Player_Action_52;
    for (ItemId bow : {ITEM_BOW, ITEM_BOW_FIRE, ITEM_BOW_ICE, ITEM_BOW_LIGHT}) {
        selectedBow = bow;
        assert(IsMountedBowEquipped(&player));
        sMountedBowAttackHeld = sMountedBowHeld = false;
        // On horseback the D-pad item slot is disabled; native B remains bow.
        Frame(BTN_DUP);
        assert(processed.cur.button == BTN_B && processed.press.button == BTN_B);
        Frame(BTN_DUP);
        assert(processed.cur.button == BTN_B && processed.press.button == 0);
        Frame(0);
        assert(processed.cur.button == 0 && processed.rel.button == BTN_B);
        Frame(BTN_B, true);
        assert(processed.cur.button == BTN_B && processed.press.button == BTN_B);
        Frame(0);
        assert(processed.cur.button == 0 && processed.rel.button == BTN_B);
        // Holding ZR and releasing attack must fire, then permit another draw.
        Frame(BTN_DUP);
        Frame(BTN_DUP | BTN_B, true);
        assert(processed.press.button == 0);
        Frame(BTN_DUP);
        assert(processed.cur.button == 0 && processed.rel.button == BTN_B);
        Frame(BTN_DUP);
        assert(processed.cur.button == BTN_B && processed.press.button == BTN_B);
        Frame(BTN_DUP, false, true);
        assert(processed.cur.button == 0 && processed.rel.button == BTN_B);
    }
    player.rideActor = nullptr;
    assert(!IsMountedBowEquipped(&player));
    player.rideActor = &horse;
    selectedBow = ITEM_NONE;
    assert(!IsMountedBowEquipped(&player));
    selectedBow = ITEM_BOW;
    player.heldItemAction = PLAYER_IA_BOW;
    player.stateFlags1 |= PLAYER_STATE1_8;
    assert(!func_80831010(&player, &play));
    assert(player.unk_AA5 == PLAYER_UNKAA5_3);
    assert(func_8083868C(&play, &player) == CAM_MODE_SLINGSHOT);
    assert(camera.mode == CAM_MODE_SLINGSHOT);
    // Free look must not orbit around Link while the mounted bow owns aiming.
    play.state.input[0].cur.right_stick_x = 40;
    assert(!Camera_CanFreeLook(&camera));
    assert(!sCanFreeLook);
    // Right stick X changes yaw only; Y changes pitch only, without moving Link.
    processed = Input{};
    processed.cur.right_stick_x = 40;
    Ship_HandleFirstPersonAiming(&play, &player, 1);
    assert(player.actor.focus.rot.y != 0 && player.actor.focus.rot.x == 0);
    assert(player.actor.world.pos.x == 0 && player.actor.world.pos.z == 0);
    player.actor.focus.rot = Rot{};
    processed.cur.right_stick_x = 0;
    processed.cur.right_stick_y = 40;
    Ship_HandleFirstPersonAiming(&play, &player, 1);
    assert(player.actor.focus.rot.y == 0 && player.actor.focus.rot.x != 0);
    assert(player.actor.world.pos.x == 0 && player.actor.world.pos.z == 0);
    puts("PASS: mounted draw/hold/release, attack with ZR held, all bow variants, camera mode, independent aim axes, no free-look orbit");
}
'''

with tempfile.TemporaryDirectory(prefix="mm-mounted-bow-test-") as temporary:
    source = Path(temporary) / "mounted.cpp"
    binary = Path(temporary) / "mounted"
    source.write_text(prefix + production + checks)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                    str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
