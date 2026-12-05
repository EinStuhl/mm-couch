#include "SavingEnhancements.h"

#include "2s2h/BenGui/Notification.h"
#include "2s2h/BenJsonConversions.hpp"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "BenPort.h"
#include <libultraship/bridge/consolevariablebridge.h>

#include <filesystem>
#include <algorithm>
#include <fstream>
#include <optional>

extern "C" {
#include "functions.h"
#include "macros.h"
#include "variables.h"
extern PlayState* gPlayState;
extern SaveContext gSaveContext;
}

#include "2s2h/SaveManager/ProfileSave.h"
#include <cstdio>

namespace {

constexpr int kBackupVersion = 1;
constexpr uint64_t kIntervalMs = 5ull * 60ull * 1000ull;
constexpr const char* kBootCvar = "gEnhancements.Saving.BootLastSaveState";

uint64_t sLastSaveMs = 0;
bool sTimerStarted = false;

std::filesystem::path SavesDir() {
    return ProfileSavesDirectory();
}

std::filesystem::path BackupPath() {
    return SavesDir() / "state-backup.json";
}

// One switch for every player. Coop sessions live in sibling player folders, so the flag sits next to them.
std::filesystem::path BootFlagPath() {
    std::filesystem::path app = std::filesystem::absolute(Ship::Context::GetAppDirectoryPath(appShortName));
    if (ProfileSaveEnabled()) {
        return SavesDir() / "boot-last-state.json";
    }
    const std::string name = app.filename().string();
    if (name.rfind("player", 0) == 0 && app.has_parent_path()) {
        return app.parent_path() / "boot-last-state.json";
    }
    return SavesDir() / "boot-last-state.json";
}

bool WriteAtomic(const std::filesystem::path& path, const std::string& body) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    const std::filesystem::path tmp = path.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) {
            return false;
        }
        out << body;
        out.flush();
        if (!out) {
            return false;
        }
    }
    std::filesystem::rename(tmp, path, error);
    return !error;
}

std::optional<bool> ReadBootFlag() {
    std::ifstream in(BootFlagPath());
    if (!in) {
        return std::nullopt;
    }
    try {
        json j;
        in >> j;
        if (!j.contains("bootLastSaveState")) {
            return std::nullopt;
        }
        return j["bootLastSaveState"].get<bool>();
    } catch (...) {
        return std::nullopt;
    }
}

void WriteBootFlag(bool enabled) {
    json j = { { "bootLastSaveState", enabled } };
    WriteAtomic(BootFlagPath(), j.dump(4));
}

bool SaveLooksValid(const Save& save) {
    const char* mark = save.saveInfo.playerData.newf;
    return mark[0] == 'Z' && mark[1] == 'E' && mark[2] == 'L' && mark[3] == 'D' && mark[4] == 'A' && mark[5] == '3';
}

bool InSavableGameplay() {
    if (gPlayState == nullptr || gSaveContext.gameMode != GAMEMODE_NORMAL) {
        return false;
    }
    if (gSaveContext.fileNum < 0 || gSaveContext.fileNum > 2) {
        return false;
    }
    Player* player = GET_PLAYER(gPlayState);
    if (player == nullptr) {
        return false;
    }
    if (gPlayState->transitionTrigger != TRANS_TRIGGER_OFF) {
        return false;
    }
    if (gPlayState->roomCtx.curRoom.num < 0) {
        return false;
    }
    if (gSaveContext.save.entrance < 0) {
        return false;
    }
    return SaveLooksValid(gSaveContext.save);
}

bool CaptureBackup(bool notify = true) {
    if (!InSavableGameplay()) {
        return false;
    }

    Player* player = GET_PLAYER(gPlayState);
    Play_SaveCycleSceneFlags(gPlayState);

    json cycle = json::array();
    const int cycleCount = ARRAY_COUNT(gSaveContext.cycleSceneFlags);
    for (int i = 0; i < cycleCount; i++) {
        const CycleSceneFlags& flags = gSaveContext.cycleSceneFlags[i];
        cycle.push_back(json::array({ flags.chest, flags.switch0, flags.switch1, flags.clearedRoom, flags.collectible }));
    }

    json eventInf = json::array();
    for (int i = 0; i < ARRAY_COUNT(gSaveContext.eventInf); i++) {
        eventInf.push_back(gSaveContext.eventInf[i]);
    }

    // Bank transfers animate the wallet through rupeeAccumulator. Persist the
    // settled wallet too, so restoring immediately cannot duplicate a deposit
    // or lose the rupees from a withdrawal that was already saved to the bank.
    Save settledSave = gSaveContext.save;
    settledSave.saveInfo.playerData.rupees = std::clamp<int32_t>(
        settledSave.saveInfo.playerData.rupees + gSaveContext.rupeeAccumulator, 0,
        CUR_CAPACITY(UPG_WALLET));
    json j = {
        { "version", kBackupVersion },
        { "fileNum", gSaveContext.fileNum },
        { "save", settledSave },
        { "eventInf", eventInf },
        { "cycle", cycle },
        { "x", player->actor.world.pos.x },
        { "y", player->actor.world.pos.y },
        { "z", player->actor.world.pos.z },
        { "yaw", player->actor.shape.rot.y },
        { "room", gPlayState->roomCtx.curRoom.num },
        { "tempSwitch", gPlayState->actorCtx.sceneFlags.switches[2] },
        { "tempCollect1", gPlayState->actorCtx.sceneFlags.collectible[1] },
        { "tempCollect2", gPlayState->actorCtx.sceneFlags.collectible[2] },
    };

    if (!WriteAtomic(BackupPath(), j.dump())) {
        SPDLOG_ERROR("Failed to write save-state backup");
        return false;
    }

    SPDLOG_INFO("Wrote save-state backup for file {}", gSaveContext.fileNum + 1);
    if (notify) Notification::Emit({
        .message = "Backup state saved",
        .remainingTime = 2.5f,
        .mute = true,
    });
    return true;
}

void ApplyLoadSetup() {
    u16 i;

    gSaveContext.gameMode = GAMEMODE_NORMAL;
    gSaveContext.respawnFlag = 0;
    gSaveContext.seqId = NA_BGM_DISABLED;
    gSaveContext.ambienceId = AMBIENCE_ID_DISABLED;
    gSaveContext.showTitleCard = false;
    gSaveContext.dogParams = 0;
    gSaveContext.prevHudVisibility = HUD_VISIBILITY_ALL;
    gSaveContext.nayrusLoveTimer = 0;
    gSaveContext.healthAccumulator = 0;
    gSaveContext.magicFlag = 0;
    gSaveContext.forcedSeqId = 0;
    gSaveContext.skyboxTime = gSaveContext.save.time;
    gSaveContext.nextTransitionType = TRANS_NEXT_TYPE_DEFAULT;
    gSaveContext.cutsceneTrigger = 0;
    gSaveContext.chamberCutsceneNum = 0;
    gSaveContext.nextDayTime = NEXT_TIME_NONE;
    gSaveContext.retainWeatherMode = false;
    gSaveContext.save.cutsceneIndex = 0;
    gSaveContext.nextCutsceneIndex = 0xFFEF;
    gSaveContext.sceneLayer = 0;
    gSaveContext.save.isOwlSave = false;
    gSaveContext.save.shipSaveInfo.pauseSaveEntrance = -1;

    for (i = 0; i < TIMER_ID_MAX; i++) {
        gSaveContext.timerStates[i] = TIMER_STATE_OFF;
    }

    gSaveContext.buttonStatus[EQUIP_SLOT_B] = BTN_ENABLED;
    gSaveContext.buttonStatus[EQUIP_SLOT_C_LEFT] = BTN_ENABLED;
    gSaveContext.buttonStatus[EQUIP_SLOT_C_DOWN] = BTN_ENABLED;
    gSaveContext.buttonStatus[EQUIP_SLOT_C_RIGHT] = BTN_ENABLED;
    gSaveContext.shipSaveContext.dpad.status[EQUIP_SLOT_D_RIGHT] = BTN_ENABLED;
    gSaveContext.shipSaveContext.dpad.status[EQUIP_SLOT_D_LEFT] = BTN_ENABLED;
    gSaveContext.shipSaveContext.dpad.status[EQUIP_SLOT_D_DOWN] = BTN_ENABLED;
    gSaveContext.shipSaveContext.dpad.status[EQUIP_SLOT_D_UP] = BTN_ENABLED;
    memset(gSaveContext.masksGivenOnMoon, 0, sizeof(gSaveContext.masksGivenOnMoon));
    gSaveContext.buttonStatus[EQUIP_SLOT_A] = BTN_ENABLED;
    gSaveContext.hudVisibilityForceButtonAlphasByStatus = false;
    gSaveContext.nextHudVisibility = HUD_VISIBILITY_IDLE;
    gSaveContext.hudVisibility = HUD_VISIBILITY_IDLE;
    gSaveContext.hudVisibilityTimer = 0;
    gSaveContext.save.saveInfo.playerData.tatlTimer = 0;
}

bool LoadBackup(const json& j) {
    if (j.value("version", 0) != kBackupVersion || !j.contains("save") || !j.contains("cycle") || !j.contains("eventInf")) {
        return false;
    }

    Save save = j.at("save").get<Save>();
    if (!SaveLooksValid(save)) {
        return false;
    }

    const json& cycle = j.at("cycle");
    const json& eventInf = j.at("eventInf");
    if (!cycle.is_array() || cycle.size() != ARRAY_COUNTU(gSaveContext.cycleSceneFlags)) {
        return false;
    }
    if (!eventInf.is_array() || eventInf.size() != ARRAY_COUNTU(gSaveContext.eventInf)) {
        return false;
    }
    for (const json& flags : cycle) {
        if (!flags.is_array() || flags.size() != 5) {
            return false;
        }
    }

    const s32 fileNum = j.at("fileNum").get<s32>();
    if (fileNum < 0 || fileNum > 2) {
        return false;
    }

    gSaveContext.save = save;
    gSaveContext.fileNum = fileNum;

    for (size_t i = 0; i < eventInf.size(); i++) {
        gSaveContext.eventInf[i] = eventInf.at(i).get<u8>();
    }
    for (size_t i = 0; i < cycle.size(); i++) {
        const json& flags = cycle.at(i);
        gSaveContext.cycleSceneFlags[i].chest = flags.at(0).get<u32>();
        gSaveContext.cycleSceneFlags[i].switch0 = flags.at(1).get<u32>();
        gSaveContext.cycleSceneFlags[i].switch1 = flags.at(2).get<u32>();
        gSaveContext.cycleSceneFlags[i].clearedRoom = flags.at(3).get<u32>();
        gSaveContext.cycleSceneFlags[i].collectible = flags.at(4).get<u32>();
    }

    ApplyLoadSetup();

    RespawnData& respawn = gSaveContext.respawn[RESPAWN_MODE_DOWN];
    memset(&respawn, 0, sizeof(respawn));
    respawn.pos.x = j.at("x").get<f32>();
    respawn.pos.y = j.at("y").get<f32>();
    respawn.pos.z = j.at("z").get<f32>();
    respawn.yaw = j.at("yaw").get<s16>();
    respawn.roomIndex = j.at("room").get<u8>();
    respawn.entrance = gSaveContext.save.entrance;
    respawn.playerParams = PLAYER_PARAMS(0, PLAYER_START_MODE_D);
    respawn.tempSwitchFlags = j.value("tempSwitch", 0u);
    respawn.unk_18 = j.value("tempCollect1", 0u);
    respawn.tempCollectFlags = j.value("tempCollect2", 0u);
    gSaveContext.respawnFlag = 1;
    return true;
}

void SyncBootCvar() {
    const std::optional<bool> shared = ReadBootFlag();
    if (shared.has_value()) {
        const int32_t value = *shared ? 1 : 0;
        if (CVarGetInteger(kBootCvar, 0) != value) {
            CVarSetInteger(kBootCvar, value);
            CVarSave();
        }
    } else if (CVarGetInteger(kBootCvar, 0) != 0) {
        WriteBootFlag(true);
    }
}

void OnGameStateUpdate() {
    if (!InSavableGameplay()) {
        return;
    }

    const uint64_t now = GetUnixTimestamp();
    if (!sTimerStarted) {
        sLastSaveMs = now;
        sTimerStarted = true;
        return;
    }
    if ((now - sLastSaveMs) < kIntervalMs) {
        return;
    }
    if (CaptureBackup()) {
        sLastSaveMs = now;
    }
}

} // namespace

extern "C" bool StateBackup_SaveBankChange() {
    if (!CaptureBackup(false)) return false;
    sLastSaveMs = GetUnixTimestamp();
    sTimerStarted = true;
    return true;
}

extern "C" bool StateBackup_TryBoot(GameState* gameState) {
    const std::optional<bool> shared = ReadBootFlag();
    const bool enabled = shared.has_value() ? *shared : CVarGetInteger(kBootCvar, 0) != 0;
    if (!ProfileSaveEnabled() && !enabled) {
        return false;
    }

    std::ifstream in(BackupPath());
    if (!in) {
        SPDLOG_INFO("Boot into last save state is on, but this player has no backup yet");
        return false;
    }

    try {
        json j;
        in >> j;
        const char* slot = std::getenv("MM_PROFILE_SLOT");
        if (ProfileSaveEnabled() && (!slot || j.value("fileNum", -1) != std::atoi(slot))) {
            return false;
        }
        if (!LoadBackup(j)) {
            SPDLOG_ERROR("Save-state backup could not be loaded. Opening the file select screen.");
            return false;
        }
    } catch (const std::exception& ex) {
        SPDLOG_ERROR("Save-state backup could not be loaded: {}", ex.what());
        return false;
    } catch (...) {
        SPDLOG_ERROR("Save-state backup could not be loaded");
        return false;
    }

    STOP_GAMESTATE(gameState);
    SET_NEXT_GAMESTATE(gameState, Play_Init, sizeof(PlayState));
    sLastSaveMs = GetUnixTimestamp();
    sTimerStarted = true;
    if (ProfileSaveEnabled()) {
        GameInteractor_ExecuteOnSaveLoad(gSaveContext.fileNum);
        std::fprintf(stderr, "MM_PROFILE_SNAPSHOT: file %d\n", gSaveContext.fileNum + 1);
    }
    SPDLOG_INFO("Booting file {} from the save-state backup", gSaveContext.fileNum + 1);
    return true;
}

void StateBackup_OnBootToggled() {
    const bool enabled = CVarGetInteger(kBootCvar, 0) != 0;
    WriteBootFlag(enabled);
    if (enabled && CaptureBackup()) {
        sLastSaveMs = GetUnixTimestamp();
        sTimerStarted = true;
    }
}

static RegisterShipInitFunc registerStateBackup([]() {
    SyncBootCvar();
    COND_HOOK(OnGameStateUpdate, true, []() { OnGameStateUpdate(); });
});
