#include "2s2h/Enhancements/Enhancements.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "2s2h/BenPort.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <SDL2/SDL.h>
#include <imgui.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/ControllerButton.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLAxisDirectionToButtonMapping.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLButtonToButtonMapping.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLMapping.h>
#include <ship/utils/StringHelper.h>
#include <ship/window/Window.h>
#include <ship/window/gui/GuiWindow.h>
#include <fast/Fast3dGui.h>

extern "C" {
#include "functions.h"
#include "macros.h"
#include "variables.h"
#include "z64.h"
#include "z64message.h"
#include "z64pause_menu.h"
#include "z64interface.h"
void Player_UseItem(PlayState* play, Player* player, ItemId item);
PlayerItemAction Player_ItemToItemAction(Player* player, ItemId item);
void Player_Action_84(Player* player, PlayState* play);
s32 Player_UpperAction_ChangeHeldItem(Player* player, PlayState* play);
void func_8082E1F0(Player* player, u16 sfxId);
extern Input* sPlayerControlInput;
}

#define CVAR_NAME "gEnhancements.Equipment.WeaponPicker"
#define CVAR_BUTTON_NAME "gEnhancements.Equipment.WeaponPicker.HoldBtn"
#define CVAR_SLOT_NAME "gEnhancements.Equipment.WeaponPicker.EquipSlot"
#define CVAR CVarGetInteger(CVAR_NAME, 1)
#define CVAR_BUTTON CVarGetInteger(CVAR_BUTTON_NAME, BTN_CUSTOM_MODIFIER1)
#define CVAR_SLOT CVarGetInteger(CVAR_SLOT_NAME, WEAPON_PICKER_SLOT_C_RIGHT)

#define PICKER_HOLD_FRAMES 1
#define PICKER_STICK_ACT 30
#define PICKER_STICK_REL 18
#define CAROUSEL_SIDE 2

static const ItemId sFormMaskItems[PLAYER_FORM_MAX] = {
    ITEM_MASK_FIERCE_DEITY, ITEM_MASK_GORON, ITEM_MASK_ZORA, ITEM_MASK_DEKU, ITEM_NONE,
};

enum PickerPage {
    PICKER_PAGE_ITEMS,
    PICKER_PAGE_MASKS,
    PICKER_PAGE_AMMO,
    PICKER_PAGE_MAX,
};

static bool sOpen = false;
static bool sAssignedThisHold = false;
static bool sIgnoreHoldUntilRelease = false;
static bool sHeldBothThisOpen = false;
static s16 sHoldTimer = 0;
static s32 sPage = PICKER_PAGE_ITEMS;
static s32 sCursor = 0;
static s32 sRememberedSlot[PICKER_PAGE_MAX] = { -1, -1, -1 };
static bool sStickLockX = false;
static s16 sStickRepeatX = 0;
static std::vector<s32> sList;
static bool sMappedControllerLayout = false;
static bool sMenuFaceLatch = false;
static bool sMenuConfirmWas = false;
static bool sMenuCancelWas = false;
static bool sRightStickHeld = false;
static bool sPutawayHeld = false;
static bool sMountedBowAttackHeld = false;
static bool sMountedBowHeld = false;
static bool sZoraBarrierHeld = false;
static bool sAttackWas = false;
static bool sActionWas = false;
static bool sJumpWas = false;
static bool sItemWas = false;
static bool sTriggerRestSeen = false;
static int sTriggerRest = 0;
static u32 sTranslatedFrame = 0xFFFFFFFFu;

static void EnsureControllerLayout();
static bool IsLeftShoulderHeld(Input* input);
static bool IsRightShoulderHeld(Input* input);

static DpadEquipSlot GetDefaultEquipSlot() {
    return EQUIP_SLOT_D_UP;
}

static ItemId GetSlotItem(s32 inventorySlot) {
    if (inventorySlot < 0 || inventorySlot >= ITEM_NUM_SLOTS + MASK_NUM_SLOTS) {
        return ITEM_NONE;
    }
    return static_cast<ItemId>(gSaveContext.save.saveInfo.inventory.items[inventorySlot]);
}

static bool IsConsumableSlot(s32 inventorySlot) {
    switch (inventorySlot) {
        case SLOT_BOW:
        case SLOT_ARROW_FIRE:
        case SLOT_ARROW_ICE:
        case SLOT_ARROW_LIGHT:
        case SLOT_BOMB:
        case SLOT_BOMBCHU:
        case SLOT_DEKU_STICK:
        case SLOT_DEKU_NUT:
        case SLOT_MAGIC_BEANS:
        case SLOT_POWDER_KEG:
            return true;
        default:
            return false;
    }
}

static bool ItemUsesAmmo(s32 inventorySlot, s16* ammoOut) {
    s32 ammoItem = ITEM_NONE;
    switch (inventorySlot) {
        case SLOT_BOW:
        case SLOT_ARROW_FIRE:
        case SLOT_ARROW_ICE:
        case SLOT_ARROW_LIGHT:
            ammoItem = ITEM_BOW;
            break;
        case SLOT_BOMB:
            ammoItem = ITEM_BOMB;
            break;
        case SLOT_BOMBCHU:
            ammoItem = ITEM_BOMBCHU;
            break;
        case SLOT_DEKU_STICK:
            ammoItem = ITEM_DEKU_STICK;
            break;
        case SLOT_DEKU_NUT:
            ammoItem = ITEM_DEKU_NUT;
            break;
        case SLOT_MAGIC_BEANS:
            ammoItem = ITEM_MAGIC_BEANS;
            break;
        case SLOT_POWDER_KEG:
            ammoItem = ITEM_POWDER_KEG;
            break;
        default:
            return false;
    }
    if (ammoOut != nullptr) {
        *ammoOut = AMMO(ammoItem);
    }
    return true;
}

static bool SlotIsEmpty(s32 inventorySlot) {
    ItemId item = GetSlotItem(inventorySlot);
    if (item == ITEM_NONE) {
        return true;
    }
    s16 ammo = 0;
    if (ItemUsesAmmo(inventorySlot, &ammo) && ammo <= 0) {
        return true;
    }
    return false;
}

static bool SlotBelongsToPage(s32 inventorySlot, s32 page) {
    if (inventorySlot >= ITEM_NUM_SLOTS) {
        return page == PICKER_PAGE_MASKS;
    }
    if (IsConsumableSlot(inventorySlot)) {
        return page == PICKER_PAGE_AMMO;
    }
    return page == PICKER_PAGE_ITEMS;
}

static void RebuildList() {
    sList.clear();
    s32 total = ITEM_NUM_SLOTS + MASK_NUM_SLOTS;
    for (s32 slot = 0; slot < total; slot++) {
        if (!SlotBelongsToPage(slot, sPage)) {
            continue;
        }
        if (GetSlotItem(slot) == ITEM_NONE) {
            continue;
        }
        sList.push_back(slot);
    }
    if (sList.empty()) {
        sList.push_back(-1);
    }
    if (sCursor < 0) {
        sCursor = 0;
    }
    if (sCursor >= static_cast<s32>(sList.size())) {
        sCursor = static_cast<s32>(sList.size()) - 1;
    }
}

static s32 CurrentInvSlot() {
    if (sCursor < 0 || sCursor >= static_cast<s32>(sList.size())) {
        return -1;
    }
    return sList[sCursor];
}

static void RestoreRememberedCursor() {
    RebuildList();
    s32 remembered = sRememberedSlot[sPage];
    if (remembered >= 0) {
        for (s32 i = 0; i < static_cast<s32>(sList.size()); i++) {
            if (sList[i] == remembered) {
                sCursor = i;
                return;
            }
        }
    }
    ItemId equipped = static_cast<ItemId>(DPAD_BUTTON_ITEM_EQUIP(0, GetDefaultEquipSlot()));
    for (s32 i = 0; i < static_cast<s32>(sList.size()); i++) {
        if (GetSlotItem(sList[i]) == equipped) {
            sCursor = i;
            return;
        }
        if (equipped == ITEM_BOW_FIRE && sList[i] == SLOT_ARROW_FIRE) {
            sCursor = i;
            return;
        }
        if (equipped == ITEM_BOW_ICE && sList[i] == SLOT_ARROW_ICE) {
            sCursor = i;
            return;
        }
        if (equipped == ITEM_BOW_LIGHT && sList[i] == SLOT_ARROW_LIGHT) {
            sCursor = i;
            return;
        }
    }
    sCursor = 0;
}

static ItemId NormalizeMagicArrowEquip(ItemId item, s32* slot) {
    if (item == ITEM_ARROW_FIRE) {
        *slot = SLOT_BOW;
        return ITEM_BOW_FIRE;
    }
    if (item == ITEM_ARROW_ICE) {
        *slot = SLOT_BOW;
        return ITEM_BOW_ICE;
    }
    if (item == ITEM_ARROW_LIGHT) {
        *slot = SLOT_BOW;
        return ITEM_BOW_LIGHT;
    }
    return item;
}

static bool CanOpenPicker() {
    if (gPlayState == nullptr || gSaveContext.gameMode != GAMEMODE_NORMAL) {
        return false;
    }

    PlayState* play = gPlayState;
    if (IS_PAUSED(&play->pauseCtx) || play->gameOverCtx.state != GAMEOVER_INACTIVE) {
        return false;
    }
    if (play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF) {
        return false;
    }
    if (Play_InCsMode(play)) {
        return false;
    }
    if (play->msgCtx.msgMode != MSGMODE_NONE && play->msgCtx.currentTextId != 0xFF) {
        return false;
    }
    if ((play->actorCtx.flags & ACTORCTX_FLAG_TELESCOPE_ON) || (play->actorCtx.flags & ACTORCTX_FLAG_PICTO_BOX_ON)) {
        return false;
    }
    if (CHECK_EVENTINF(EVENTINF_17)) {
        return false;
    }

    Player* player = GET_PLAYER(play);
    if (player == nullptr || Player_InBlockingCsMode(play, player) ||
        gSaveContext.save.saveInfo.playerData.health == 0) {
        return false;
    }

    auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
    if (gui != nullptr && gui->GetMenuOrMenubarVisible()) {
        return false;
    }

    return true;
}

static void RememberCurrent() {
    s32 slot = CurrentInvSlot();
    if (slot >= 0) {
        sRememberedSlot[sPage] = slot;
    }
}

static void ClosePicker() {
    if (sOpen) {
        RememberCurrent();
    }
    sOpen = false;
    sHeldBothThisOpen = false;
    sHoldTimer = 0;
    sStickLockX = false;
    sStickRepeatX = 0;
    sIgnoreHoldUntilRelease = true;
}

static s32 PageFromShoulders(bool left, bool right) {
    if (left && right) {
        return PICKER_PAGE_MASKS;
    }
    if (right) {
        return PICKER_PAGE_AMMO;
    }
    return PICKER_PAGE_ITEMS;
}

static void OpenPicker(s32 page) {
    sOpen = true;
    sAssignedThisHold = false;
    sHeldBothThisOpen = page == PICKER_PAGE_MASKS;
    sStickLockX = false;
    sStickRepeatX = 0;
    sPage = page;
    RestoreRememberedCursor();
}

static void MoveCursor(s32 dx) {
    if (dx == 0 || sList.empty()) {
        return;
    }
    s32 count = static_cast<s32>(sList.size());
    sCursor = (sCursor + dx % count + count) % count;
    Audio_PlaySfx(NA_SE_SY_CURSOR);
}

static bool EquipToDpad(PlayState* play, DpadEquipSlot btn, s32 inventorySlot, ItemId item) {
    if (inventorySlot < 0 || item == ITEM_NONE || SlotIsEmpty(inventorySlot) || btn <= EQUIP_SLOT_D_NONE ||
        btn >= EQUIP_SLOT_D_MAX) {
        return false;
    }

    s32 slot = inventorySlot;
    item = NormalizeMagicArrowEquip(item, &slot);

    if (GET_PLAYER_FORM != PLAYER_FORM_HUMAN && DPAD_BUTTON_ITEM_EQUIP(0, btn) == sFormMaskItems[GET_PLAYER_FORM]) {
        return false;
    }

    const DpadEquipSlot dpadSlots[] = { EQUIP_SLOT_D_RIGHT, EQUIP_SLOT_D_LEFT, EQUIP_SLOT_D_DOWN, EQUIP_SLOT_D_UP };
    for (DpadEquipSlot other : dpadSlots) {
        if (other == btn) {
            continue;
        }
        DPAD_BUTTON_ITEM_EQUIP(0, other) = ITEM_NONE;
        DPAD_SLOT_EQUIP(0, other) = SLOT_NONE;
        Interface_Dpad_LoadItemIconImpl(play, other);
    }

    DPAD_SET_CUR_FORM_BTN_ITEM(btn, item);
    DPAD_SET_CUR_FORM_BTN_SLOT(btn, slot);
    Interface_Dpad_LoadItemIconImpl(play, btn);
    sRememberedSlot[sPage] = inventorySlot;
    Audio_PlaySfx(NA_SE_SY_DECIDE);
    return true;
}

static bool EquipSelection(DpadEquipSlot btn) {
    s32 inventorySlot = CurrentInvSlot();
    return EquipToDpad(gPlayState, btn, inventorySlot, GetSlotItem(inventorySlot));
}

static bool UseSelectedMask() {
    s32 inventorySlot = CurrentInvSlot();
    ItemId item = GetSlotItem(inventorySlot);
    if (inventorySlot < ITEM_NUM_SLOTS || item == ITEM_NONE || item < ITEM_MASK_DEKU || item > ITEM_MASK_GIANT) {
        return false;
    }

    Player* player = GET_PLAYER(gPlayState);
    if (player == nullptr) {
        return false;
    }

    PlayerItemAction itemAction = Player_ItemToItemAction(player, item);
    if ((player->transformation == PLAYER_FORM_HUMAN) && (itemAction >= PLAYER_IA_MASK_MIN) &&
        (itemAction < PLAYER_IA_MASK_GIANT)) {
        PlayerMask mask = static_cast<PlayerMask>(GET_MASK_FROM_IA(itemAction));
        if (!GameInteractor_Should(VB_USE_ITEM_EQUIP_MASK, true, &mask)) {
            Audio_PlaySfx(NA_SE_SY_ERROR);
            return false;
        }

        if (!EquipToDpad(gPlayState, GetDefaultEquipSlot(), inventorySlot, item)) {
            return false;
        }

        player->prevMask = player->currentMask;
        if (mask == player->currentMask) {
            player->currentMask = PLAYER_MASK_NONE;
            func_8082E1F0(player, NA_SE_PL_TAKE_OUT_SHIELD);
        } else {
            player->currentMask = mask;
            func_8082E1F0(player, NA_SE_PL_CHANGE_ARMS);
        }
        gSaveContext.save.equippedMask = player->currentMask;
    } else {
        Player_UseItem(gPlayState, player, item);
    }

    sRememberedSlot[sPage] = inventorySlot;
    Audio_PlaySfx(NA_SE_SY_DECIDE);
    return true;
}

static void HandleStick(s8 stickX) {
    s32 absX = ABS_ALT(stickX);
    if (absX > PICKER_STICK_ACT) {
        if (!sStickLockX || sStickRepeatX > 12) {
            MoveCursor(stickX > 0 ? 1 : -1);
            sStickLockX = true;
            sStickRepeatX = 0;
        } else {
            sStickRepeatX++;
        }
    } else if (absX < PICKER_STICK_REL) {
        sStickLockX = false;
        sStickRepeatX = 0;
    }
}

static bool SdlShoulderHeld(SDL_GameControllerButton button) {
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

static bool SdlLeftStickClickHeld() {
    auto context = Ship::Context::GetRawInstance();
    if (context == nullptr || context->GetControlDeck() == nullptr) {
        return false;
    }
    auto devices = context->GetControlDeck()->GetConnectedPhysicalDeviceManager();
    if (devices == nullptr) {
        return false;
    }
    for (auto& [instanceId, pad] : devices->GetConnectedSDLGamepadsForPort(0)) {
        if (pad != nullptr && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSTICK)) {
            return true;
        }
    }
    return false;
}

static bool IsLeftShoulderHeld(Input* input) {
    if (input != nullptr && CHECK_BTN_ALL(input->cur.button, BTN_L)) {
        return true;
    }
    return SdlShoulderHeld(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
}

static bool IsRightShoulderHeld(Input* input) {
    if (input != nullptr && CHECK_BTN_ALL(input->cur.button, BTN_CUSTOM_MODIFIER1)) {
        return true;
    }
    return SdlShoulderHeld(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
}

static void WeaponPickerUpdate(Input* input) {
    if (!CVAR || gPlayState == nullptr) {
        if (sOpen) {
            ClosePicker();
        }
        sHoldTimer = 0;
        return;
    }

    EnsureControllerLayout();

    bool left = IsLeftShoulderHeld(input);
    bool right = IsRightShoulderHeld(input);
    bool holding = left || right;

    if (sOpen) {
        if (!holding || !CanOpenPicker()) {
            if (!holding && CanOpenPicker() && !sAssignedThisHold) {
                if (sPage == PICKER_PAGE_MASKS) {
                    UseSelectedMask();
                } else {
                    EquipSelection(GetDefaultEquipSlot());
                }
            }
            ClosePicker();
            return;
        }

        if (left && right) {
            sHeldBothThisOpen = true;
        }

        s32 page = sHeldBothThisOpen ? PICKER_PAGE_MASKS : PageFromShoulders(left, right);
        if (page != sPage) {
            RememberCurrent();
            sPage = page;
            RestoreRememberedCursor();
        } else {
            RebuildList();
        }

        HandleStick(input->rel.stick_x);

        memset(input, 0, sizeof(Input));
        if (gPlayState != nullptr) {
            Input* pad = CONTROLLER1(&gPlayState->state);
            pad->press.button = 0;
            pad->cur.button &= (BTN_L | BTN_CUSTOM_MODIFIER1);
            pad->rel.stick_x = 0;
            pad->rel.stick_y = 0;
        }
        return;
    }

    if (!CanOpenPicker()) {
        sHoldTimer = 0;
        return;
    }

    if (sIgnoreHoldUntilRelease) {
        if (holding) {
            return;
        }
        sIgnoreHoldUntilRelease = false;
    }

    if (holding) {
        sHoldTimer++;
        if (sHoldTimer == PICKER_HOLD_FRAMES) {
            OpenPicker(PageFromShoulders(left, right));
        }
    } else {
        sHoldTimer = 0;
    }
}

static ImTextureID GetItemTexture(ItemId item) {
    if (item == ITEM_NONE || item >= ARRAY_COUNT(gItemIcons)) {
        return static_cast<ImTextureID>(0);
    }
    auto gui = std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui());
    if (gui == nullptr) {
        return static_cast<ImTextureID>(0);
    }
    return gui->GetTextureByName(static_cast<const char*>(gItemIcons[item]));
}

static const char* PageLabel() {
    switch (sPage) {
        case PICKER_PAGE_MASKS:
            return "L+R";
        case PICKER_PAGE_AMMO:
            return "R";
        case PICKER_PAGE_ITEMS:
        default:
            return "L";
    }
}

static void DrawPicker() {
    if (!sOpen || !CVAR) {
        return;
    }

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    if (viewport == nullptr) {
        return;
    }

    RebuildList();

    float scale = std::clamp(viewport->Size.y / 720.0f, 0.75f, 2.0f);
    float centerSize = 96.0f * scale;
    float sideSize = 64.0f * scale;
    float gap = 14.0f * scale;
    s32 visible = std::min(static_cast<s32>(sList.size()), CAROUSEL_SIDE * 2 + 1);
    float rowW = centerSize + (visible - 1) * (sideSize + gap);
    float panelW = rowW + 48.0f * scale;
    float panelH = centerSize + 52.0f * scale;

    ImVec2 pos = ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.22f);
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(panelW, panelH), ImGuiCond_Always);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.35f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * scale, 10.0f * scale));

    ImGui::Begin("##WeaponPicker", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoInputs);

    ImGui::SetWindowFontScale(scale);
    ImVec2 labelSize = ImGui::CalcTextSize(PageLabel());
    ImGui::SetCursorPosX((panelW - labelSize.x) * 0.5f);
    ImGui::TextUnformatted(PageLabel());

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float centerX = origin.x + (panelW - 32.0f * scale) * 0.5f;
    float centerY = origin.y + 8.0f * scale;
    s32 count = static_cast<s32>(sList.size());

    for (s32 offset = -CAROUSEL_SIDE; offset <= CAROUSEL_SIDE; offset++) {
        if (count == 0) {
            break;
        }
        s32 raw = sCursor + offset;
        s32 index;
        if (count > CAROUSEL_SIDE * 2) {
            index = (raw % count + count) % count;
        } else {
            if (raw < 0 || raw >= count) {
                continue;
            }
            index = raw;
        }

        s32 slot = sList[index];
        ItemId item = GetSlotItem(slot);
        bool empty = SlotIsEmpty(slot);
        bool selected = offset == 0;
        float size = selected ? centerSize : sideSize;
        float x;
        if (offset == 0) {
            x = centerX - size * 0.5f;
        } else if (offset > 0) {
            x = centerX + centerSize * 0.5f + gap + static_cast<float>(offset - 1) * (sideSize + gap);
        } else {
            x = centerX - centerSize * 0.5f - gap - static_cast<float>(-offset - 1) * (sideSize + gap) - size;
        }
        float y = centerY + (centerSize - size) * 0.5f;
        ImVec2 min(x, y);
        ImVec2 max(x + size, y + size);

        draw->AddRectFilled(min, max, IM_COL32(12, 12, 16, 180), 8.0f * scale);
        if (selected) {
            draw->AddRect(min, max, IM_COL32(255, 255, 255, 230), 8.0f * scale, 0, 2.5f * scale);
        }

        if (item != ITEM_NONE) {
            ImTextureID tex = GetItemTexture(item);
            if (tex) {
                ImU32 tint = empty ? IM_COL32(255, 255, 255, 70) : IM_COL32(255, 255, 255, 255);
                draw->AddImage(tex, min, max, ImVec2(0, 0), ImVec2(1, 1), tint);
            }
        } else if (selected) {
            draw->AddRect(min, max, IM_COL32(180, 180, 180, 80), 8.0f * scale, 0, 1.5f * scale);
        }
    }

    ImGui::Dummy(ImVec2(rowW, centerSize + 8.0f * scale));
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

class WeaponPickerWindow : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void Draw() override {
        DrawPicker();
    }

    void InitElement() override {
    }
    void DrawElement() override {
    }
    void UpdateElement() override {
    }
};

static std::shared_ptr<WeaponPickerWindow> sWindow;

static void EnsureWindow() {
    if (sWindow != nullptr) {
        return;
    }
    auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
    if (gui == nullptr) {
        return;
    }
    sWindow = std::make_shared<WeaponPickerWindow>("", true, "Weapon Picker");
    gui->AddGuiWindow(sWindow);
}

static bool MappingUsesSdlButton(const std::string& id, int32_t sdlButton) {
    std::string needle = StringHelper::Sprintf("-SDLB%d", sdlButton);
    return id.size() >= needle.size() && id.compare(id.size() - needle.size(), needle.size(), needle) == 0;
}

static bool ControllerMappingsAreLoaded() {
    auto context = Ship::Context::GetRawInstance();
    if (context == nullptr || context->GetControlDeck() == nullptr) {
        return false;
    }
    auto controller = context->GetControlDeck()->GetControllerByPort(0);
    if (controller == nullptr) {
        return false;
    }
    auto lButton = controller->GetButtonByBitmask(BTN_L);
    return lButton != nullptr && !lButton->GetAllButtonMappings().empty();
}

static bool ButtonHasSdlMapping(std::shared_ptr<Ship::ControlDeck> deck, CONTROLLERBUTTONS_T bitmask, int32_t sdlButton) {
    auto controller = deck->GetControllerByPort(0);
    if (controller == nullptr) {
        return false;
    }
    auto button = controller->GetButtonByBitmask(bitmask);
    if (button == nullptr) {
        return false;
    }
    for (auto& [id, mapping] : button->GetAllButtonMappings()) {
        if (MappingUsesSdlButton(id, sdlButton)) {
            return true;
        }
    }
    return false;
}

static bool IsSdlButtonMapped(uint8_t port, int32_t sdlButton) {
    auto context = Ship::Context::GetRawInstance();
    if (context == nullptr || context->GetControlDeck() == nullptr) {
        return false;
    }
    auto controller = context->GetControlDeck()->GetControllerByPort(port);
    if (controller == nullptr) {
        return false;
    }
    for (auto& [bitmask, button] : controller->GetAllButtons()) {
        if (button == nullptr || bitmask == BTN_CUSTOM_MODIFIER1 || bitmask == BTN_CUSTOM_MODIFIER2) {
            continue;
        }
        for (auto& [id, mapping] : button->GetAllButtonMappings()) {
            if (MappingUsesSdlButton(id, sdlButton)) {
                return true;
            }
        }
    }
    return false;
}

static void AddSdlMapping(std::shared_ptr<Ship::ControlDeck> deck, CONTROLLERBUTTONS_T bitmask, int32_t sdlButton) {
    if (ButtonHasSdlMapping(deck, bitmask, sdlButton)) {
        return;
    }
    auto controller = deck->GetControllerByPort(0);
    if (controller == nullptr) {
        return;
    }
    auto button = controller->GetButtonByBitmask(bitmask);
    if (button == nullptr) {
        return;
    }
    auto mapping = std::make_shared<Ship::SDLButtonToButtonMapping>(0, bitmask, sdlButton);
    button->AddButtonMapping(mapping);
    mapping->SaveToConfig();
    button->SaveButtonMappingIdsToConfig();
}

static void RemoveSdlMapping(std::shared_ptr<Ship::ControlDeck> deck, CONTROLLERBUTTONS_T bitmask, int32_t sdlButton) {
    auto controller = deck->GetControllerByPort(0);
    if (controller == nullptr) {
        return;
    }
    auto button = controller->GetButtonByBitmask(bitmask);
    if (button == nullptr) {
        return;
    }
    std::vector<std::string> toClear;
    for (auto& [id, mapping] : button->GetAllButtonMappings()) {
        if (MappingUsesSdlButton(id, sdlButton)) {
            toClear.push_back(id);
        }
    }
    for (const std::string& id : toClear) {
        button->ClearButtonMapping(id);
    }
}

static bool MappingUsesSdlAxis(const std::string& id, int32_t sdlAxis, int32_t direction) {
    std::string needle = StringHelper::Sprintf("-SDLA%d-AD%s", sdlAxis, direction > 0 ? "P" : "N");
    return id.size() >= needle.size() && id.compare(id.size() - needle.size(), needle.size(), needle) == 0;
}

static bool ButtonHasSdlAxisMapping(std::shared_ptr<Ship::ControlDeck> deck, CONTROLLERBUTTONS_T bitmask,
                                    int32_t sdlAxis, int32_t direction) {
    auto controller = deck->GetControllerByPort(0);
    if (controller == nullptr) {
        return false;
    }
    auto button = controller->GetButtonByBitmask(bitmask);
    if (button == nullptr) {
        return false;
    }
    for (auto& [id, mapping] : button->GetAllButtonMappings()) {
        if (MappingUsesSdlAxis(id, sdlAxis, direction)) {
            return true;
        }
    }
    return false;
}

static void AddSdlAxisMapping(std::shared_ptr<Ship::ControlDeck> deck, CONTROLLERBUTTONS_T bitmask, int32_t sdlAxis,
                              int32_t direction) {
    if (ButtonHasSdlAxisMapping(deck, bitmask, sdlAxis, direction)) {
        return;
    }
    auto controller = deck->GetControllerByPort(0);
    if (controller == nullptr) {
        return;
    }
    auto button = controller->GetButtonByBitmask(bitmask);
    if (button == nullptr) {
        return;
    }
    auto mapping = std::make_shared<Ship::SDLAxisDirectionToButtonMapping>(0, bitmask, sdlAxis, direction);
    button->AddButtonMapping(mapping);
    mapping->SaveToConfig();
    button->SaveButtonMappingIdsToConfig();
}

static void RemoveSdlAxisMapping(std::shared_ptr<Ship::ControlDeck> deck, CONTROLLERBUTTONS_T bitmask, int32_t sdlAxis,
                                 int32_t direction) {
    auto controller = deck->GetControllerByPort(0);
    if (controller == nullptr) {
        return;
    }
    auto button = controller->GetButtonByBitmask(bitmask);
    if (button == nullptr) {
        return;
    }
    std::vector<std::string> toClear;
    for (auto& [id, mapping] : button->GetAllButtonMappings()) {
        if (MappingUsesSdlAxis(id, sdlAxis, direction)) {
            toClear.push_back(id);
        }
    }
    for (const std::string& id : toClear) {
        button->ClearButtonMapping(id);
    }
}

static void EnsureControllerLayout() {
    if (sMappedControllerLayout) {
        return;
    }

    auto context = Ship::Context::GetRawInstance();
    if (context == nullptr || context->GetControlDeck() == nullptr) {
        return;
    }
    auto deck = context->GetControlDeck();
    auto controller = deck->GetControllerByPort(0);
    if (controller == nullptr || !ControllerMappingsAreLoaded()) {
        return;
    }

    auto modifier = controller->GetButtonByBitmask(BTN_CUSTOM_MODIFIER1);
    if (modifier != nullptr && modifier->GetAllButtonMappings().empty()) {
        int32_t sdlButton = -1;
        if (!IsSdlButtonMapped(0, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) {
            sdlButton = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
        } else if (!IsSdlButtonMapped(0, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) {
            sdlButton = SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
        }
        if (sdlButton >= 0) {
            AddSdlMapping(deck, BTN_CUSTOM_MODIFIER1, sdlButton);
        }
    }

    // The deck is the button path, the same one the shoulders already use.
    // Left face attacks, right face acts, top face jumps.
    for (int face = SDL_CONTROLLER_BUTTON_A; face <= SDL_CONTROLLER_BUTTON_Y; face++) {
        auto sdlFace = static_cast<SDL_GameControllerButton>(face);
        RemoveSdlMapping(deck, BTN_A, sdlFace);
        RemoveSdlMapping(deck, BTN_B, sdlFace);
        RemoveSdlMapping(deck, BTN_CUSTOM_MODIFIER2, sdlFace);
    }
    AddSdlMapping(deck, BTN_A, SDL_CONTROLLER_BUTTON_B);
    AddSdlMapping(deck, BTN_B, SDL_CONTROLLER_BUTTON_X);
    AddSdlMapping(deck, BTN_CUSTOM_MODIFIER2, SDL_CONTROLLER_BUTTON_Y);
    RemoveSdlMapping(deck, BTN_DUP, SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    RemoveSdlMapping(deck, BTN_DUP, SDL_CONTROLLER_BUTTON_X);
    RemoveSdlMapping(deck, BTN_DUP, SDL_CONTROLLER_BUTTON_Y);
    AddSdlMapping(deck, BTN_DUP, SDL_CONTROLLER_BUTTON_DPAD_UP);
    RemoveSdlAxisMapping(deck, BTN_R, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, Ship::POSITIVE);
    RemoveSdlAxisMapping(deck, BTN_DUP, SDL_CONTROLLER_AXIS_TRIGGERLEFT, Ship::POSITIVE);
    RemoveSdlAxisMapping(deck, BTN_DUP, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, Ship::POSITIVE);

    sMappedControllerLayout = true;
}

static bool IsOcarinaMessageMode(u8 mode) {
    return (mode >= MSGMODE_OCARINA_STARTING && mode <= MSGMODE_21) ||
           (mode >= MSGMODE_SCARECROW_LONG_RECORDING_START && mode <= MSGMODE_SCARECROW_SPAWN_DEMONSTRATION);
}

static bool IsPauseOcarinaState(PauseContext* pauseCtx) {
    switch (pauseCtx->mainState) {
        case PAUSE_MAIN_STATE_SONG_PLAYBACK:
        case PAUSE_MAIN_STATE_SONG_PROMPT_INIT:
        case PAUSE_MAIN_STATE_SONG_PROMPT:
        case PAUSE_MAIN_STATE_SONG_PROMPT_DONE:
        case PAUSE_MAIN_STATE_SONG_PLAYBACK_INIT:
            return true;
        default:
            return false;
    }
}

static bool InMenuOrDialogue() {
    if (gGameState == nullptr) {
        return false;
    }

    if (gPlayState == nullptr || (GameState*)gPlayState != gGameState) {
        return true;
    }

    PauseContext* pauseCtx = &gPlayState->pauseCtx;
    if (IS_PAUSED(pauseCtx)) {
        return !IsPauseOcarinaState(pauseCtx);
    }

    u8 mode = gPlayState->msgCtx.msgMode;
    if (mode != MSGMODE_NONE && !IsOcarinaMessageMode(mode) &&
        !(mode >= MSGMODE_SCENE_TITLE_CARD_FADE_IN_BACKGROUND &&
          mode <= MSGMODE_SCENE_TITLE_CARD_FADE_OUT_BACKGROUND)) {
        return true;
    }
    return false;
}

static bool CanPutAway(Player* player) {
    if (gPlayState == nullptr || player == nullptr) {
        return false;
    }
    if (gSaveContext.gameMode != GAMEMODE_NORMAL) {
        return false;
    }
    if (IS_PAUSED(&gPlayState->pauseCtx) || gPlayState->gameOverCtx.state != GAMEOVER_INACTIVE) {
        return false;
    }
    if (Play_InCsMode(gPlayState) || Player_InBlockingCsMode(gPlayState, player)) {
        return false;
    }
    if (gPlayState->msgCtx.msgMode != MSGMODE_NONE) {
        return false;
    }
    if (sOpen) {
        return false;
    }
    return true;
}

static bool IsMountedBowEquipped(Player* player) {
    if (player == nullptr || player->rideActor == nullptr ||
        !(player->stateFlags1 & PLAYER_STATE1_800000)) {
        return false;
    }

    ItemId item = static_cast<ItemId>(DPAD_GET_CUR_FORM_BTN_ITEM(GetDefaultEquipSlot()));
    return item == ITEM_BOW || item == ITEM_BOW_FIRE || item == ITEM_BOW_ICE || item == ITEM_BOW_LIGHT;
}

static bool IsZoraInWater(Player* player) {
    return player != nullptr && player->transformation == PLAYER_FORM_ZORA && player->actor.depthInWater > 0.0f &&
           ((player->stateFlags1 & PLAYER_STATE1_8000000) ||
            player->currentBoots >= PLAYER_BOOTS_ZORA_UNDERWATER);
}

static void ApplyMountedBowControls(Input* input, bool attackHeld, bool putawayHeld) {
    bool bowAttackHeld = attackHeld && !putawayHeld;
    bool bowHeld = !putawayHeld && CHECK_BTN_ANY(input->cur.button, BTN_B | BTN_DUP);

    // Releasing attack fires even while the item trigger remains held. The
    // following frame can draw another arrow through a fresh native B press.
    if (sMountedBowAttackHeld && !bowAttackHeld) {
        bowHeld = false;
    }

    // Epona disables the D-pad item slots and equips the bow on native B.
    // Feed both modern bow buttons through that path, including press/release
    // edges, rather than attempting to use a disabled D-pad item.
    input->cur.button &= ~(BTN_B | BTN_DUP);
    input->press.button &= ~(BTN_B | BTN_DUP);
    input->rel.button &= ~(BTN_B | BTN_DUP);
    if (bowHeld) {
        input->cur.button |= BTN_B;
        if (!sMountedBowHeld) {
            input->press.button |= BTN_B;
        }
    } else if (sMountedBowHeld) {
        input->rel.button |= BTN_B;
    }
    sMountedBowAttackHeld = bowAttackHeld;
    sMountedBowHeld = bowHeld;
}

static bool ItemIsUsable(ItemId item) {
    return item < ITEM_FD;
}

static bool SelectedItemReady() {
    return gPlayState != nullptr &&
           ItemIsUsable(static_cast<ItemId>(DPAD_GET_CUR_FORM_BTN_ITEM(GetDefaultEquipSlot())));
}

static bool RightTriggerHeld() {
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
            if (pad == nullptr) {
                continue;
            }
            SDL_GameControllerButtonBind bind =
                SDL_GameControllerGetBindForAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
            SDL_Joystick* joy = SDL_GameControllerGetJoystick(pad);
            if (bind.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON) {
                if (joy != nullptr && SDL_JoystickGetButton(joy, bind.value.button)) {
                    return true;
                }
                continue;
            }
            if (bind.bindType != SDL_CONTROLLER_BINDTYPE_AXIS || joy == nullptr) {
                if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000) {
                    return true;
                }
                continue;
            }
            int raw = SDL_JoystickGetAxis(joy, bind.value.axis);
            if (!sTriggerRestSeen || raw < sTriggerRest) {
                sTriggerRest = raw;
                sTriggerRestSeen = true;
            }
            int span = 32767 - sTriggerRest;
            if (span < 1) {
                span = 1;
            }
            if (raw > sTriggerRest + span / 4) {
                return true;
            }
        }
    }
    return false;
}

static void EnsureSwordOnB(Player* player) {
    if (player == nullptr || gPlayState == nullptr || player->transformation != PLAYER_FORM_HUMAN) {
        return;
    }
    EquipValueSword sword = GET_CUR_EQUIP_VALUE(EQUIP_TYPE_SWORD);
    if (sword <= EQUIP_VALUE_SWORD_NONE || sword >= EQUIP_VALUE_SWORD_MAX) {
        return;
    }
    ItemId swordItem = static_cast<ItemId>(ITEM_SWORD_KOKIRI + sword - EQUIP_VALUE_SWORD_KOKIRI);
    ItemId bItem = static_cast<ItemId>(Inventory_GetBtnBItem(gPlayState));
    if (ItemIsUsable(bItem) &&
        Player_MeleeWeaponFromIA(Player_ItemToItemAction(player, bItem)) != PLAYER_MELEEWEAPON_NONE) {
        return;
    }
    BUTTON_ITEM_EQUIP(0, EQUIP_SLOT_B) = swordItem;
    gSaveContext.buttonStatus[EQUIP_SLOT_B] = BTN_ENABLED;
    Interface_LoadItemIconImpl(gPlayState, EQUIP_SLOT_B);
}

static bool DrawingWeapon(Player* player) {
    return player != nullptr && player->upperActionFunc == Player_UpperAction_ChangeHeldItem;
}

static bool WeaponInHand(Player* player) {
    return player != nullptr && player->heldItemAction > PLAYER_IA_LAST_USED;
}

static void HoldBit(Input* input, u16 bit, bool held, bool& was) {
    if (held) {
        input->cur.button |= bit;
        if (!was) {
            input->press.button |= bit;
        }
        input->rel.button &= ~bit;
    } else if (was) {
        input->cur.button &= ~bit;
        input->press.button &= ~bit;
        input->rel.button |= bit;
    }
    was = held;
}

void ModernControls_Translate(Input* input) {
    if (gPlayState != nullptr && sTranslatedFrame == gPlayState->gameplayFrames) {
        return;
    }
    sTranslatedFrame = gPlayState != nullptr ? gPlayState->gameplayFrames : sTranslatedFrame;

    // Bottom face is put-away. It is not a pad button. Attack, action, and
    // jump arrive from the control deck.
    bool putawayHeld = SdlShoulderHeld(SDL_CONTROLLER_BUTTON_A);
    bool triggerHeld = RightTriggerHeld();

    if (input == nullptr || gPlayState == nullptr) {
        sPutawayHeld = putawayHeld;
        sItemWas = triggerHeld;
        sMountedBowAttackHeld = false;
        sMountedBowHeld = false;
        sZoraBarrierHeld = false;
        return;
    }
    if (IS_PAUSED(&gPlayState->pauseCtx) || gPlayState->msgCtx.msgMode != MSGMODE_NONE) {
        sPutawayHeld = putawayHeld;
        sAttackWas = CHECK_BTN_ALL(input->cur.button, BTN_B);
        sItemWas = triggerHeld;
        sMountedBowAttackHeld = false;
        sMountedBowHeld = false;
        sZoraBarrierHeld = false;
        return;
    }

    Player* player = GET_PLAYER(gPlayState);
    bool attackDown = CHECK_BTN_ALL(input->cur.button, BTN_B);
    bool attackPress = CHECK_BTN_ALL(input->press.button, BTN_B);
    bool attackUp = CHECK_BTN_ALL(input->rel.button, BTN_B);

    bool barrierHeld = IsZoraInWater(player) && SdlLeftStickClickHeld();
    if (barrierHeld) {
        if (!sZoraBarrierHeld) {
            input->press.button |= BTN_R;
        }
        input->cur.button |= BTN_R;
        input->rel.button &= ~BTN_R;
    } else if (sZoraBarrierHeld && !CHECK_BTN_ALL(input->cur.button, BTN_R)) {
        input->rel.button |= BTN_R;
    }
    sZoraBarrierHeld = barrierHeld;

    bool drawing = DrawingWeapon(player);
    bool inHand = Player_GetMeleeWeaponHeld(player) != PLAYER_MELEEWEAPON_NONE;
    if (attackPress && !inHand) {
        EnsureSwordOnB(player);
    }
    // The deck holds B while the face is down and emits the up-edge when the
    // face comes up. That up-edge releases a spin. Keep B down until the
    // sword is actually in hand, and never pass the up-edge through.
    if (attackPress || attackDown) {
        sAttackWas = true;
        input->rel.button &= ~BTN_B;
    }
    if (sAttackWas && (!inHand || drawing)) {
        input->cur.button |= BTN_B;
        input->rel.button &= ~BTN_B;
        if (!attackPress) {
            input->press.button &= ~BTN_B;
        }
    } else if (attackUp) {
        input->rel.button &= ~BTN_B;
        sAttackWas = false;
    } else if (!attackDown) {
        sAttackWas = false;
    }

    if (putawayHeld && !sPutawayHeld && !attackDown && !attackPress && !DrawingWeapon(player) &&
        WeaponInHand(player) && CanPutAway(player)) {
        sAttackWas = false;
        input->cur.button &= ~BTN_B;
        input->press.button &= ~BTN_B;
        input->rel.button &= ~BTN_B;
        Player_UseItem(gPlayState, player, ITEM_NONE);
    }
    sPutawayHeld = putawayHeld;

    bool dpadUp = SdlShoulderHeld(SDL_CONTROLLER_BUTTON_DPAD_UP);
    bool useSelected = triggerHeld && SelectedItemReady();
    if (useSelected) {
        input->cur.button |= BTN_DUP;
        if (!sItemWas) {
            input->press.button |= BTN_DUP;
        }
        input->rel.button &= ~BTN_DUP;
    } else if (sItemWas && !dpadUp) {
        input->cur.button &= ~BTN_DUP;
        input->press.button &= ~BTN_DUP;
        input->rel.button |= BTN_DUP;
    }
    sItemWas = useSelected;

    if (IsMountedBowEquipped(player)) {
        ApplyMountedBowControls(input, attackDown || attackPress, putawayHeld);
    } else {
        sMountedBowAttackHeld = false;
        sMountedBowHeld = false;
    }
}

static void EatHeldFaceButtonsOnMenuChange() {
    if (gGameState == nullptr) {
        sMenuFaceLatch = false;
        sMenuConfirmWas = false;
        sMenuCancelWas = false;
        return;
    }

    Input* input = CONTROLLER1(gGameState);
    // Right face is confirm. Bottom face is cancel. The attack button must not back out of a menu.
    bool confirm = SdlShoulderHeld(SDL_CONTROLLER_BUTTON_B);
    bool cancel = SdlShoulderHeld(SDL_CONTROLLER_BUTTON_A);
    bool attack = SdlShoulderHeld(SDL_CONTROLLER_BUTTON_X);
    bool heldAb = (input->cur.button & (BTN_A | BTN_B)) != 0 || confirm || cancel || attack;
    bool want = InMenuOrDialogue();

    if (want != sMenuFaceLatch) {
        if (heldAb) {
            input->cur.button &= ~(BTN_A | BTN_B);
            input->press.button &= ~(BTN_A | BTN_B);
            input->rel.button &= ~(BTN_A | BTN_B);
            sMenuConfirmWas = confirm;
            sMenuCancelWas = cancel;
            return;
        }
        sMenuFaceLatch = want;
        sMenuConfirmWas = false;
        sMenuCancelWas = false;
    }

    if (!want || (!confirm && !cancel && !attack)) {
        sMenuConfirmWas = false;
        sMenuCancelWas = false;
        return;
    }

    input->cur.button &= ~(BTN_A | BTN_B);
    input->press.button &= ~(BTN_A | BTN_B);
    input->rel.button &= ~(BTN_A | BTN_B);
    if (confirm) {
        input->cur.button |= BTN_A;
        if (!sMenuConfirmWas) {
            input->press.button |= BTN_A;
        }
    }
    if (cancel) {
        input->cur.button |= BTN_B;
        if (!sMenuCancelWas) {
            input->press.button |= BTN_B;
        }
    }
    sMenuConfirmWas = confirm;
    sMenuCancelWas = cancel;
}

static void ToggleHudWithRightStick() {
    bool held = SdlShoulderHeld(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    bool pressed = held && !sRightStickHeld;
    sRightStickHeld = held;
    if (!pressed) {
        return;
    }
    s32 hidden = CVarGetInteger("gEnhancements.HUD.Hidden", 0) ? 0 : 1;
    CVarSetInteger("gEnhancements.HUD.Hidden", hidden);
}

void RegisterWeaponPicker() {
    EnsureWindow();
    sMappedControllerLayout = false;
    sMenuFaceLatch = false;
    sMenuConfirmWas = false;
    sMenuCancelWas = false;
    sRightStickHeld = false;
    sPutawayHeld = false;
    sAttackWas = false;
    sActionWas = false;
    sJumpWas = false;
    sItemWas = false;
    sTriggerRestSeen = false;
    sTranslatedFrame = 0xFFFFFFFFu;
    sMountedBowAttackHeld = false;
    sMountedBowHeld = false;
    sZoraBarrierHeld = false;

    CVarSetInteger("gEnhancements.Dpad.DpadEquips", 1);
    CVarSetInteger("gHudEditor.CLeft.Mode", 1);
    CVarSetInteger("gHudEditor.CDown.Mode", 1);
    CVarSetInteger("gHudEditor.CRight.Mode", 1);
    CVarSetInteger("gHudEditor.B.Mode", 1);
    CVarSetInteger("gHudEditor.DPad.Position.Y", 18);
    CVarSetInteger("gEnhancements.Camera.FirstPerson.RightStickEnabled", 1);
    CVarSetInteger("gEnhancements.Camera.FirstPerson.MoveInFirstPerson", 1);
    CVarSetInteger("gEnhancements.Camera.FirstPerson.InvertY", 0);
    CVarSetInteger("gEnhancements.Camera.FirstPerson.RightStickInvertY", 0);

    if (!CVAR) {
        ClosePicker();
    }

    COND_HOOK(OnGameStateMainStart, CVAR, []() {
        EnsureControllerLayout();
        EatHeldFaceButtonsOnMenuChange();
        ToggleHudWithRightStick();
    });
    COND_HOOK(OnPassPlayerInputs, CVAR, [](Input* input) {
        ModernControls_Translate(input);
        WeaponPickerUpdate(input);
    });

    COND_VB_SHOULD(VB_SHOULD_PUTAWAY, CVAR, { *should = false; });


    COND_VB_SHOULD(VB_SHIELD_FROM_BUTTON_HOLD, CVAR, {
        if (gPlayState == nullptr) {
            *should = false;
            return;
        }
        Player* player = GET_PLAYER(gPlayState);
        if (player == nullptr) {
            *should = false;
            return;
        }
        bool targeting = player->focusActor != NULL || (player->stateFlags1 & PLAYER_STATE1_Z_TARGETING) ||
                         (player->stateFlags3 & PLAYER_STATE3_HOSTILE_LOCK_ON);
        // Read the same input copy the player is processing, including mounted
        // bow and combat jump remaps from OnPassPlayerInputs.
        Input* input = sPlayerControlInput;
        if (input == nullptr) {
            *should = false;
            return;
        }
        bool usingItem = CHECK_BTN_ANY(input->cur.button, BTN_DUP);
        bool attacking = CHECK_BTN_ANY(input->cur.button | input->press.button, BTN_B) ||
                         player->actionFunc == Player_Action_84;
        bool zoraBarrier = IsZoraInWater(player) &&
                           (sZoraBarrierHeld || CHECK_BTN_ALL(input->cur.button, BTN_R));
        // Transformed forms use their defensive action to stop or curl up;
        // targeting alone must not hold that action and prevent movement.
        bool autoBlock = player->transformation == PLAYER_FORM_HUMAN && targeting && !usingItem && !attacking;
        *should = zoraBarrier || autoBlock;
    });

    COND_VB_SHOULD(VB_MINIMAP_TOGGLE, CVAR, {
        if (sOpen || sHoldTimer > 0) {
            *should = false;
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterWeaponPicker, { CVAR_NAME, CVAR_BUTTON_NAME, CVAR_SLOT_NAME });
