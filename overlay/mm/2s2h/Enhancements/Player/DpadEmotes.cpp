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
#include "assets/objects/gameplay_keep/gameplay_keep.h"
s32 Player_SetAction(PlayState* play, Player* player, PlayerActionFunc actionFunc, s32 arg3);
void Player_Anim_PlayOnce(PlayState* play, Player* player, PlayerAnimationHeader* anim);
void Player_Anim_PlayLoop(PlayState* play, Player* player, PlayerAnimationHeader* anim);
void Player_Action_Idle(Player* player, PlayState* play);
void Player_StopHorizontalMovement(Player* player);
}

#define CVAR_NAME "gEnhancements.Equipment.WeaponPicker"
#define CVAR CVarGetInteger(CVAR_NAME, 1)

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

static bool PickerShouldersHeld(Input* input) {
    if (input != nullptr && CHECK_BTN_ANY(input->cur.button, BTN_L | BTN_CUSTOM_MODIFIER1)) {
        return true;
    }
    return SdlButtonHeld(SDL_CONTROLLER_BUTTON_LEFTSHOULDER) || SdlButtonHeld(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
}

static bool CanEmote(Player* player) {
    if (gPlayState == nullptr || player == nullptr) {
        return false;
    }
    if (gSaveContext.gameMode != GAMEMODE_NORMAL) {
        return false;
    }
    if (IS_PAUSED(&gPlayState->pauseCtx) || gPlayState->gameOverCtx.state != GAMEOVER_INACTIVE) {
        return false;
    }
    if (gPlayState->transitionTrigger != TRANS_TRIGGER_OFF || gPlayState->transitionMode != TRANS_MODE_OFF) {
        return false;
    }
    if (Play_InCsMode(gPlayState) || Player_InBlockingCsMode(gPlayState, player)) {
        return false;
    }
    if (gPlayState->msgCtx.msgMode != MSGMODE_NONE && gPlayState->msgCtx.currentTextId != 0xFF) {
        return false;
    }
    if (player->stateFlags1 & (PLAYER_STATE1_TALKING | PLAYER_STATE1_DEAD | PLAYER_STATE1_CARRYING_ACTOR |
                               PLAYER_STATE1_8000000 | PLAYER_STATE1_100000 | PLAYER_STATE1_200000)) {
        return false;
    }
    if (player->stateFlags2 & PLAYER_STATE2_USING_OCARINA) {
        return false;
    }
    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        return false;
    }
    if (player->transformation != PLAYER_FORM_HUMAN) {
        return false;
    }
    if (gSaveContext.save.saveInfo.playerData.health == 0) {
        return false;
    }
    return true;
}

static void PlayEmote(Player* player, PlayerAnimationHeader* anim, bool loop) {
    if (player->actionFunc != Player_Action_Idle) {
        Player_SetAction(gPlayState, player, Player_Action_Idle, 0);
    }
    Player_StopHorizontalMovement(player);
    if (loop) {
        Player_Anim_PlayLoop(gPlayState, player, anim);
    } else {
        Player_Anim_PlayOnce(gPlayState, player, anim);
    }
}

static void TryEmotes(Input* input) {
    if (!CVAR || gPlayState == nullptr || input == nullptr) {
        return;
    }
    if (PickerShouldersHeld(input)) {
        return;
    }

    Player* player = GET_PLAYER(gPlayState);
    if (player != nullptr && (player->stateFlags2 & PLAYER_STATE2_USING_OCARINA)) {
        return;
    }

    bool zrItem = false;
    auto context = Ship::Context::GetRawInstance();
    if (context != nullptr && context->GetControlDeck() != nullptr) {
        auto devices = context->GetControlDeck()->GetConnectedPhysicalDeviceManager();
        if (devices != nullptr) {
            int32_t threshold = static_cast<int32_t>(SDL_JOYSTICK_AXIS_MAX * 0.25f);
            for (uint8_t port = 0; port < 4 && !zrItem; port++) {
                for (auto& [instanceId, pad] : devices->GetConnectedSDLGamepadsForPort(port)) {
                    if (pad != nullptr && SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > threshold) {
                        zrItem = true;
                        break;
                    }
                }
            }
        }
    }

    u32 emoteMask = BTN_DLEFT | BTN_DRIGHT | BTN_DDOWN;
    if (!zrItem) {
        emoteMask |= BTN_DUP;
    }

    u32 pressed = input->press.button & emoteMask;
    input->press.button &= ~emoteMask;
    input->cur.button &= ~emoteMask;

    if (pressed == 0 || !CanEmote(player)) {
        return;
    }

    if (pressed & BTN_DUP) {
        PlayEmote(player, (PlayerAnimationHeader*)&gPlayerAnim_clink_demo_mimawasi, false);
    } else if (pressed & BTN_DDOWN) {
        PlayEmote(player, (PlayerAnimationHeader*)&gPlayerAnim_link_normal_front_downA, false);
    } else if (pressed & BTN_DLEFT) {
        PlayEmote(player, (PlayerAnimationHeader*)&gPlayerAnim_alink_dance_loop, true);
    } else if (pressed & BTN_DRIGHT) {
        PlayEmote(player, (PlayerAnimationHeader*)&gPlayerAnim_clink_demo_miokuri, false);
    }
}

void RegisterDpadEmotes() {
    COND_HOOK(OnPassPlayerInputs, CVAR, [](Input* input) { TryEmotes(input); });
}

static RegisterShipInitFunc initFunc(RegisterDpadEmotes, { CVAR_NAME });
