#include <libultraship/bridge/consolevariablebridge.h>
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "2s2h/BenPort.h"

#include <SDL2/SDL.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>

extern "C" {
#include "variables.h"
#include "functions.h"
void func_80839ED0(Player* player, PlayState* play);
int32_t func_8083868C(PlayState* play, Player* player);
void Player_Action_43(Player* player, PlayState* play);
void Player_Action_52(Player* player, PlayState* play);
void Player_Action_80(Player* player, PlayState* play);
void Player_Action_81(Player* player, PlayState* play);
}

static bool SdlButtonHeld(SDL_GameControllerButton button) {
    auto context = Ship::Context::GetRawInstance();
    if (context == nullptr || context->GetControlDeck() == nullptr) {
        return false;
    }
    auto devices = context->GetControlDeck()->GetConnectedPhysicalDeviceManager();
    if (devices == nullptr) {
        return false;
    }
    for (uint8_t port = 0; port < 4; port++) {
        for (auto& [instanceId, pad] : devices->GetConnectedSDLGamepadsForPort(port)) {
            if (pad != nullptr && SDL_GameControllerGetButton(pad, button)) {
                return true;
            }
        }
    }
    return false;
}

static bool FeatureOn() {
    return CVarGetInteger("gEnhancements.Equipment.WeaponPicker", 1) ||
           CVarGetInteger("gEnhancements.Camera.FirstPerson.MoveInFirstPerson", 0);
}

static bool IsBowMinigame(Player* player) {
    return player->actionFunc == Player_Action_80 || player->actionFunc == Player_Action_81;
}

static bool IsMountedOnHorse(Player* player) {
    return player->actionFunc == Player_Action_52 && player->rideActor != nullptr;
}

static bool IsFirstPersonAimAction(Player* player) {
    return player->actionFunc == Player_Action_43;
}

static bool HasLingeringFirstPerson(Player* player) {
    return ((player->unk_AA5 > PLAYER_UNKAA5_0) && (player->unk_AA5 < PLAYER_UNKAA5_4)) ||
           (player->stateFlags1 & PLAYER_STATE1_100000);
}

static void ClearFirstPersonFlags(Player* player) {
    if (player->unk_AA5 < PLAYER_UNKAA5_4) {
        player->unk_AA5 = PLAYER_UNKAA5_0;
    }
    player->stateFlags1 &= ~PLAYER_STATE1_100000;
}

static bool JumpRequested(Input* input) {
    if (input != nullptr && CHECK_BTN_ALL(input->press.button, BTN_CUSTOM_MODIFIER2)) {
        return true;
    }
    if (input != nullptr && CHECK_BTN_ALL(input->cur.button, BTN_CUSTOM_MODIFIER2)) {
        return true;
    }
    return SdlButtonHeld(SDL_CONTROLLER_BUTTON_Y);
}

static bool HasLockOnTarget(Player* player) {
    if (player->focusActor != NULL) {
        return true;
    }
    if (gPlayState != nullptr && gPlayState->actorCtx.attention.tatlHoverActor != NULL) {
        return true;
    }
    return false;
}

static bool ShouldYieldFirstPerson(Player* player, Input* input) {
    if (player->focusActor != NULL) {
        return true;
    }
    if (input != nullptr && CHECK_BTN_ANY(input->cur.button | input->press.button, BTN_Z) && HasLockOnTarget(player)) {
        return true;
    }
    if (JumpRequested(input)) {
        return true;
    }
    return false;
}

static void FixFirstPerson(Input* input) {
    if (!FeatureOn() || gPlayState == nullptr) {
        return;
    }

    Player* player = GET_PLAYER(gPlayState);
    // Horse aiming stays in Action_52 and owns the first-person state itself.
    if (player == nullptr || IsBowMinigame(player) || IsMountedOnHorse(player)) {
        return;
    }

    if (IsFirstPersonAimAction(player) && ShouldYieldFirstPerson(player, input)) {
        func_80839ED0(player, gPlayState);
        return;
    }

    if (!IsFirstPersonAimAction(player) && HasLingeringFirstPerson(player)) {
        ClearFirstPersonFlags(player);
    }

    // Empty Z-target strafe is disabled; drop leftover parallel state.
    if (player->focusActor == NULL) {
        player->stateFlags1 &= ~PLAYER_STATE1_PARALLEL;
        player->stateFlags3 &= ~PLAYER_STATE3_HOSTILE_LOCK_ON;
    }
}

static void KeepMountedBowCamera() {
    if (gPlayState == nullptr || Play_InCsMode(gPlayState)) {
        return;
    }

    Player* player = GET_PLAYER(gPlayState);
    if (player == nullptr || !IsMountedOnHorse(player) || player->unk_AA5 != PLAYER_UNKAA5_3 ||
        !(player->stateFlags1 & PLAYER_STATE1_100000) ||
        player->heldItemAction < PLAYER_IA_BOW || player->heldItemAction > PLAYER_IA_BOW_LIGHT) {
        return;
    }

    Camera* camera = Play_GetCamera(gPlayState, CAM_ID_MAIN);
    if (camera != nullptr && camera->mode != CAM_MODE_SLINGSHOT && camera->mode != CAM_MODE_BOWARROW &&
        camera->mode != CAM_MODE_BOWARROWZ) {
        func_8083868C(gPlayState, player);
    }
}

void RegisterFirstPersonAimFix() {
    COND_HOOK(OnPassPlayerInputs, FeatureOn(), [](Input* input) { FixFirstPerson(input); });
    COND_ID_HOOK(OnActorUpdate, ACTOR_PLAYER, FeatureOn(), [](Actor* actor) {
        FixFirstPerson(gPlayState != nullptr ? CONTROLLER1(&gPlayState->state) : nullptr);
        KeepMountedBowCamera();
    });
}

static RegisterShipInitFunc initFunc(RegisterFirstPersonAimFix, { "gEnhancements.Equipment.WeaponPicker",
                                                                  "gEnhancements.Camera.FirstPerson.MoveInFirstPerson" });
