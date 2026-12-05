#!/usr/bin/env python3
"""Run production combat/targeting functions with mocked engine services.

The source is extracted at test time so the shield/item ordering regression
fails against the broken implementation, rather than testing a copied fix.
Run: python3 tests/player_combat_regression.py
"""

from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
player_source = (ROOT / "mm/src/overlays/actors/ovl_player_actor/z_player.c").read_text()
lib_source = (ROOT / "mm/src/code/z_player_lib.c").read_text()
picker_source = (ROOT / "mm/2s2h/Enhancements/Equipment/WeaponPicker.cpp").read_text()


def block(source, start):
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def function(source, name):
    match = re.search(r"^(?:void|s32|bool) " + name + r"\([^;]*?\) \{", source, re.M)
    assert match, name
    # Production C uses `this` as a parameter; the harness is C++.
    return re.sub(r"\bthis\b", "self", block(source, match.start()))


hook_marker = "COND_VB_SHOULD(VB_SHIELD_FROM_BUTTON_HOLD, CVAR, "
hook_start = picker_source.index(hook_marker) + len(hook_marker)
hook = "void ShieldPolicy(bool* should) " + block(picker_source, hook_start)

prefix = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
using s32 = int;
using u16 = uint16_t;
constexpr int BTN_B = 0x4000, BTN_R = 0x10, BTN_Z = 0x2000, BTN_DUP = 0x800;
#define CHECK_BTN_ALL(v, m) (((v) & (m)) == (m))
#define CHECK_BTN_ANY(v, m) (((v) & (m)) != 0)
#define CHECK_FLAG_ALL CHECK_BTN_ALL
'''

# Use the real flag values; engine data and animation/audio services are mocked.
headers = "\n".join((ROOT / f"mm/include/{name}").read_text()
                    for name in ("z64player.h", "z64actor.h"))
flags = re.findall(r"^#define ((?:PLAYER_STATE[123]_|ACTOR_FLAG_)[A-Z0-9_]+)\s+([^\n/]+)", headers, re.M)
prefix += "\n".join(f"#define {name} {value}" for name, value in flags) + "\n"

prefix += r'''
constexpr int PLAYER_IA_MINUS1 = -1, PLAYER_IA_FISHING_ROD = 20;
constexpr int PLAYER_FORM_HUMAN = 4, PLAYER_FORM_ZORA = 2, PLAYER_FORM_DEKU = 3;
constexpr int PLAYER_FORM_GORON = 1, PLAYER_FORM_FIERCE_DEITY = 0;
constexpr int PLAYER_MELEEWEAPON_NONE = 0, PLAYER_MWA_SPIN_ATTACK_1H = 20;
using PlayerMeleeWeaponAnimation = int;
constexpr int PLAYER_IDLE_DEFAULT = 0, PLAYER_MASK_GIANT = 20;
constexpr int PLAYER_CSACTION_NONE = 0, ACTOR_PLAYER = 0;
constexpr int BGCHECKFLAG_GROUND = 1, CS_STATE_IDLE = 0, CAM_ID_MAIN = 0;
constexpr int PLAYER_ANIMGROUP_wait = 0, VB_SHIELD_FROM_BUTTON_HOLD = 0;
constexpr int TIMER_ID_MINIGAME_2 = 0, TIMER_STATE_STOP = 0;
struct Input { struct { u16 button = 0; } cur, press, rel; };
struct PlayState;
struct Player;
using UpperAction = s32 (*)(Player*, PlayState*);
struct Actor {
    int id = ACTOR_PLAYER;
    uint32_t flags = 0;
    int bgCheckFlags = BGCHECKFLAG_GROUND, targetPriority = 0;
    struct { struct { float y = 0; } pos; } world;
    float floorHeight = 0;
};
struct Player {
    Actor actor;
    uint32_t stateFlags1 = 0, stateFlags2 = 0, stateFlags3 = 0;
    int heldItemAction = 1, itemAction = 1, csAction = 0;
    int transformation = PLAYER_FORM_HUMAN, unk_ACC = 0, idleType = 0, modelAnimType = 0;
    int currentMask = 0, unk_B28 = 0, zTargetActiveTimer = 0;
    Actor *focusActor = nullptr, *autoLockOnActor = nullptr;
    int skelAnimeUpper = 0;
    UpperAction upperActionFunc = nullptr;
    void (*actionFunc)(Player*, PlayState*) = nullptr;
};
struct PlayState {
    struct { Input input[1]; } state;
    struct { int state = CS_STATE_IDLE; } csCtx;
    struct { struct { Actor *tatlHoverActor = nullptr, *arrowHoverActor = nullptr; } attention; } actorCtx;
    int bButtonAmmoPlusOne = 0, activeCamId = CAM_ID_MAIN;
};
struct {
    struct { struct { struct { int health = 16; } playerData; } saveInfo; } save;
    struct { int zTargetSetting = 0; } options;
    int timerStates[1] = {1};
} gSaveContext;
Player player;
PlayState play;
PlayState* gPlayState = &play;
Input processed;
Input* sPlayerControlInput = &processed;
bool sPlayerUseHeldItem = false, sPlayerHeldItemButtonIsHeldDown = false;
bool sZoraBarrierHeld = false, zoraInWater = false, pickerEnabled = true;
int itemPresses = 0, D_8085BE84[1][1] = {};
#define GET_PLAYER(p) (&::player)
int CVarGetInteger(const char*, int) { return pickerEnabled; }
void Player_Action_84(Player*, PlayState*) {}
void Player_Action_95(Player*, PlayState*) {}
bool IsZoraInWater(Player*) { return zoraInWater; }
bool Player_IsTalking(PlayState*) { return false; }
bool Attention_ShouldReleaseLockOn(Actor*, Player*, bool) { return false; }
void Player_SetParallel(Player* p) { p->stateFlags1 |= PLAYER_STATE1_PARALLEL; }
void ShieldPolicy(bool*);
bool GameInteractor_Should(int, bool original) {
    if (pickerEnabled) ShieldPolicy(&original);
    return original;
}
bool func_8082DA90(PlayState*) { return false; }
int Player_GetMeleeWeaponHeld(Player* p) { return p->heldItemAction; }
bool Player_IsZTargeting(Player* p) { return p->focusActor != nullptr; }
bool func_8083A6C0(PlayState*, Player*) { return false; }
int func_808335F4(Player*) { return 0; }
void func_80833864(PlayState*, Player* p, int) { p->actionFunc = Player_Action_84; }
void func_808332A0(PlayState*, Player*, int, bool) {}
void Player_StartChangingHeldItem(Player*, PlayState*) {}
bool PlayerAnimation_Update(PlayState*, int*) { return false; }
void PlayerAnimation_PlayLoop(PlayState*, int*, int) {}
void Player_SetUpperAction(PlayState*, Player* p, UpperAction action) { p->upperActionFunc = action; }
void func_8082F164(Player*, int) {}
void Player_SetModelsForHoldingShield(Player* p) { p->itemAction = PLAYER_IA_MINUS1; }
s32 IdleUpper(Player*, PlayState*) { return false; }
UpperAction sItemActionUpdateFuncs[2] = {IdleUpper, IdleUpper};
s32 Player_UpperAction_3(Player*, PlayState*);
s32 Player_UpperAction_5(Player*, PlayState*);
void func_80830CE8(PlayState*, Player* p) {
    p->itemAction = p->heldItemAction;
    p->upperActionFunc = Player_UpperAction_5;
}
void Player_ProcessItemButtons(Player*, PlayState*) {
    // The real item dispatcher sets both flags when B selects the held sword.
    if (CHECK_BTN_ALL(sPlayerControlInput->press.button, BTN_B)) {
        ++itemPresses;
        sPlayerUseHeldItem = sPlayerHeldItemButtonIsHeldDown = true;
    } else if (CHECK_BTN_ALL(sPlayerControlInput->cur.button, BTN_B)) {
        sPlayerHeldItemButtonIsHeldDown = true;
    }
}
'''

production = "\n".join([
    hook,
    function(player_source, "Player_UpdateItems"),
    function(player_source, "Player_UpperAction_3"),
    function(player_source, "Player_UpperAction_5"),
    function(player_source, "func_808396B8"),
    function(player_source, "Player_ActionHandler_7"),
    function(lib_source, "Player_ReleaseLockOn"),
    function(lib_source, "Player_ClearZTargeting"),
    function(player_source, "Player_UpdateZTargeting"),
])

checks = r'''
void Reset() {
    player = Player{}; play = PlayState{}; processed = Input{};
    sPlayerUseHeldItem = sPlayerHeldItemButtonIsHeldDown = false;
    itemPresses = 0; zoraInWater = sZoraBarrierHeld = false; pickerEnabled = true;
}
bool WantsShield() { return GameInteractor_Should(VB_SHIELD_FROM_BUTTON_HOLD, false); }
int main() {
    Actor enemy;
    enemy.flags = ACTOR_FLAG_ATTENTION_ENABLED | ACTOR_FLAG_HOSTILE;
    // Reproduce each attack after the shield has already been raised.
    for (int repeat = 0; repeat < 3; ++repeat) {
        Reset();
        player.focusActor = &enemy;
        player.upperActionFunc = Player_UpperAction_3;
        assert(WantsShield());
        Player_UpperAction_3(&player, &play);
        assert(player.itemAction == PLAYER_IA_MINUS1);
        // Player_UpdateCommon clears this flag before updating upper body.
        player.stateFlags1 &= ~PLAYER_STATE1_400000;
        processed.cur.button = BTN_B | BTN_Z;
        processed.press.button = BTN_B;
        // Raw input intentionally differs: exercise the actual player input copy.
        play.state.input[0].cur.button = BTN_Z;
        assert(!WantsShield());
        Player_UpdateItems(&player, &play);
        assert(!sPlayerUseHeldItem); // The old shield state skips the first pass.
        int busy = player.upperActionFunc(&player, &play);
        assert(!busy && sPlayerUseHeldItem && itemPresses == 1);
        assert(!(player.stateFlags1 & PLAYER_STATE1_400000));
        assert(Player_ActionHandler_7(&player, &play));
        assert(player.actionFunc == Player_Action_84);
        assert(player.focusActor == &enemy);
    }
    Reset();
    player.focusActor = &enemy;
    player.actionFunc = Player_Action_84;
    assert(!WantsShield()); // Never interrupt an active swing.
    player.actionFunc = nullptr;
    processed.cur.button = BTN_DUP;
    assert(!WantsShield()); // Item input reaches the player.
    // Every lock-on signal must leave transformed forms free to move. Also
    // release an already-raised shield when the player changes form.
    const int transformedForms[] = {PLAYER_FORM_DEKU, PLAYER_FORM_GORON, PLAYER_FORM_ZORA, PLAYER_FORM_FIERCE_DEITY};
    for (int form : transformedForms) {
        for (int signal = 0; signal < 3; ++signal) {
            Reset();
            player.transformation = form;
            if (signal == 0) player.focusActor = &enemy;
            if (signal == 1) player.stateFlags1 |= PLAYER_STATE1_Z_TARGETING;
            if (signal == 2) player.stateFlags3 |= PLAYER_STATE3_HOSTILE_LOCK_ON;
            processed.cur.button = BTN_Z;
            assert(!WantsShield());
            player.itemAction = PLAYER_IA_MINUS1;
            player.upperActionFunc = Player_UpperAction_3;
            Player_UpperAction_3(&player, &play);
            assert(player.itemAction == player.heldItemAction);
            assert(player.upperActionFunc == Player_UpperAction_5);
        }
    }
    Reset();
    player.transformation = PLAYER_FORM_ZORA;
    player.focusActor = &enemy;
    processed.cur.button = BTN_B;
    zoraInWater = sZoraBarrierHeld = true;
    assert(WantsShield()); // Preserve intentional underwater barrier input.
    sZoraBarrierHeld = false;
    assert(!WantsShield()); // Underwater targeting alone cannot activate it.
    processed.cur.button = BTN_R;
    assert(WantsShield()); // Preserve the processed barrier button too.
    Reset();
    pickerEnabled = false;
    player.itemAction = PLAYER_IA_MINUS1;
    processed.cur.button = BTN_R | BTN_B;
    processed.press.button = BTN_B;
    Player_UpperAction_3(&player, &play);
    assert(!sPlayerUseHeldItem); // Vanilla manual shield behavior remains scoped.

    // Switch targeting: acquire, hold without cycling, then tap to release.
    Reset();
    play.actorCtx.attention.tatlHoverActor = &enemy;
    processed.cur.button = processed.press.button = BTN_Z;
    Player_UpdateZTargeting(&player, &play);
    assert(player.focusActor == &enemy);
    processed.press.button = 0;
    for (int frame = 0; frame < 20; ++frame) Player_UpdateZTargeting(&player, &play);
    assert(player.focusActor == &enemy);
    processed.cur.button = 0;
    Player_UpdateZTargeting(&player, &play);
    processed.cur.button = processed.press.button = BTN_Z;
    Player_UpdateZTargeting(&player, &play);
    assert(player.focusActor == nullptr);
    processed.press.button = 0;
    for (int frame = 0; frame < 20; ++frame) Player_UpdateZTargeting(&player, &play);
    assert(player.focusActor == nullptr); // No synthetic press/reacquisition.
    puts("PASS: human shield-to-attack, all transformed forms free of auto-block, shield release, Zora barrier, target hold/release");
}
'''

with tempfile.TemporaryDirectory(prefix="mm-combat-test-") as temporary:
    source = Path(temporary) / "combat.cpp"
    binary = Path(temporary) / "combat"
    source.write_text(prefix + production + checks)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                    str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
