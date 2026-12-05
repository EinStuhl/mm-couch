#include "2s2h/Multiplayer/CoopInternal.h"

namespace coop {

bool SaveReady() {
    return gPlayState != nullptr && std::strncmp(gSaveContext.save.saveInfo.playerData.newf, "ZELDA3", 6) == 0;
}

bool LinkBusy() {
    if (!SaveReady()) {
        return true;
    }
    Player* player = GET_PLAYER(gPlayState);
    if (player == nullptr || gPlayState->pauseCtx.state != PAUSE_STATE_OFF) {
        return true;
    }
    if (player->csAction != PLAYER_CSACTION_NONE || player->getItemId != GI_NONE) {
        return true;
    }
    return (player->stateFlags1 & (PLAYER_STATE1_TALKING | PLAYER_STATE1_CARRYING_ACTOR)) != 0;
}

void QueueNote(const std::string& text) {
    if (!text.empty()) {
        gNotes.push_back(text);
    }
}

void ShowNote(const std::string& text) {
    if (!text.empty()) {
        Notification::Emit({.message = text});
    }
}

void FlushNotes() {
    if (gNotes.empty() || LinkBusy()) {
        return;
    }
    if (gNotes.size() > 8) {
        ShowNote("You obtained " + std::to_string(gNotes.size()) + " items.");
    } else {
        for (const std::string& note : gNotes) {
            ShowNote(note);
        }
    }
    gNotes.clear();
}

void SilenceMusic() {
    if (!gMute) {
        return;
    }
    SEQCMD_SET_SEQPLAYER_VOLUME(SEQ_PLAYER_BGM_MAIN, 0, 0);
    SEQCMD_SET_SEQPLAYER_VOLUME(SEQ_PLAYER_BGM_SUB, 0, 0);
}

void ApplyPending() {
    if (!SaveReady()) {
        return;
    }
    if (gHaveSub && gPendingSub.cycleEpoch > gCycleEpoch) {
        ApplyRemoteCycle(gPendingSub.cycleEpoch);
    }
    for (const StrayFairyPacket& fairy : gPendingFairies) {
        ApplyStrayFairy(fairy);
    }
    gPendingFairies.clear();
    for (const HeartPiecePacket& heart : gPendingHeartPieces) {
        ApplyHeartPiece(heart);
    }
    gPendingHeartPieces.clear();
    if (gHaveSub) {
        gHaveSub = false;
        AcceptSubscreen(gPendingSub);
    }
    if (gHaveScene) {
        gHaveScene = false;
        AcceptSceneTime(gPendingScene);
    }
    if (gHaveCollect) {
        gHaveCollect = false;
        AcceptSceneCollect(gPendingCollect);
    }
    if (gHaveTime) {
        gHaveTime = false;
        AcceptTime(gPendingTime);
    }
}

void HandleFrame(const Frame& frame) {
    switch (frame.type) {
        case PKT_WELCOME: {
            WelcomePacket packet;
            if (Take(frame, &packet) && packet.slot < MM_COOP_SLOTS &&
                packet.profileProtocol == kProfileProtocol) {
                gLocalSlot = packet.slot;
                for (int i = 0; i < gHeartPiecesSeenCount; i++) {
                    if (gHeartPiecesLocal[i]) {
                        gHeartPiecesSeen[i].slot = packet.slot;
                    }
                }
                gWelcome = true;
                gFairyResendNow = true;
            }
            break;
        }
        case PKT_POSE: {
            PosePacket packet;
            if (Take(frame, &packet) && packet.slot < MM_COOP_SLOTS && packet.slot != gLocalSlot) {
                gLivePose[packet.slot] = packet.pose;
                gLivePose[packet.slot].active = 1;
            }
            break;
        }
        case PKT_SCHEDULE: {
            SchedulePacket packet;
            if (Take(frame, &packet) && packet.slot < MM_COOP_SLOTS && packet.bucket < MM_COOP_SCHEDULE) {
                gSchedule[packet.slot][packet.bucket] = packet.pose;
                gScheduleValid[packet.slot][packet.bucket] = 1;
            }
            break;
        }
        case PKT_SUBSCREEN: {
            SubscreenPacket packet;
            if (Take(frame, &packet)) {
                AcceptSubscreen(packet);
            }
            break;
        }
        case PKT_SCENE_TIME: {
            SceneTimePacket packet;
            if (Take(frame, &packet)) {
                AcceptSceneTime(packet);
            }
            break;
        }
        case PKT_SCENE_COLLECT: {
            SceneCollectPacket packet;
            if (Take(frame, &packet)) {
                AcceptSceneCollect(packet);
            }
            break;
        }
        case PKT_TIME: {
            TimePacket packet;
            if (Take(frame, &packet)) {
                AcceptTime(packet);
            }
            break;
        }
        case PKT_CYCLE: {
            CyclePacket packet;
            if (Take(frame, &packet)) {
                ApplyRemoteCycle(packet.epoch);
            }
            break;
        }
        case PKT_GIFT: {
            GiftPacket packet;
            if (Take(frame, &packet)) {
                ApplyGift(packet);
            }
            break;
        }
        case PKT_SCENE: {
            ScenePacket packet;
            if (Take(frame, &packet)) {
                ApplyScene(packet);
            }
            break;
        }
        case PKT_NOTE: {
            NotePacket packet;
            if (Take(frame, &packet)) {
                packet.text[95] = 0;
                QueueNote(packet.text);
            }
            break;
        }
        case PKT_ACTORS: {
            ActorPacket packet;
            if (Take(frame, &packet) && ProgressSyncRules::SameCycle(packet.cycleEpoch, gCycleEpoch) &&
                packet.slot < MM_COOP_SLOTS && packet.slot != gLocalSlot && packet.count <= kActorSamples) {
                gActorSync[packet.slot] = packet;
                gActorSyncValid[packet.slot] = true;
                gActorSyncFrame[packet.slot] = gCoopFrame;
            }
            break;
        }
        case PKT_HORSE: {
            HorsePacket packet;
            if (Take(frame, &packet)) {
                AcceptHorseState(packet);
            }
            break;
        }
        case PKT_HORSE_CLAIM: {
            HorseClaimPacket packet;
            if (Take(frame, &packet)) {
                AcceptHorseClaim(packet);
            }
            break;
        }
        case PKT_HORSE_OWNER: {
            HorseOwnerPacket packet;
            if (Take(frame, &packet) && packet.id < MM_COOP_SLOTS && packet.owner < MM_COOP_SLOTS &&
                gHorseValid[packet.id] && gHorseStates[packet.id].scene == packet.scene) {
                gHorseStates[packet.id].owner = packet.owner;
                gHorseStates[packet.id].mounted = 1;
                if (gPendingHorseId == packet.id) {
                    if (packet.owner == gLocalSlot && gHorses[packet.id] != nullptr &&
                        gPlayState != nullptr && gPlayState->sceneId == packet.scene) {
                        Player* player = GET_PLAYER(gPlayState);
                        if (player != nullptr && player->rideActor == nullptr &&
                            Actor_WorldDistXZToActor(&player->actor, gHorses[packet.id]) <= 75.0f &&
                            fabsf(player->actor.world.pos.y - gHorses[packet.id]->world.pos.y) <= 30.0f) {
                            Actor_SetRideActor(gPlayState, gHorses[packet.id], gPendingMountSide);
                        }
                    }
                    gPendingHorseId = -1;
                }
            }
            break;
        }
        case PKT_DAMAGE: {
            DamagePacket packet;
            if (Take(frame, &packet)) {
                ApplyDamagePacket(packet);
            }
            break;
        }
        case PKT_RANCH_REQUEST: {
            RanchRequest packet;
            if (Take(frame, &packet)) AcceptRanchRequest(packet);
            break;
        }
        case PKT_RANCH_STATE: {
            RanchPacket packet;
            if (Take(frame, &packet)) AcceptRanchState(packet);
            break;
        }
        case PKT_BANK: {
            BankPacket packet;
            if (Take(frame, &packet)) {
                ApplyBank(packet);
            }
            break;
        }
        case PKT_BOXES: {
            BoxPacket packet;
            if (Take(frame, &packet)) {
                ApplyBoxPacket(packet);
            }
            break;
        }
        case PKT_STRAY_FAIRY: {
            StrayFairyPacket packet;
            if (Take(frame, &packet)) {
                ApplyStrayFairy(packet);
            }
            break;
        }
        case PKT_HEART_PIECE: {
            HeartPiecePacket packet;
            if (Take(frame, &packet)) {
                ApplyHeartPiece(packet);
            }
            break;
        }
        default:
            break;
    }
}

void DrainIncoming() {
    std::vector<Frame> frames;
    {
        std::lock_guard<std::mutex> lock(gRecvMutex);
        frames.swap(gIncoming);
    }
    for (const Frame& frame : frames) {
        HandleFrame(frame);
    }
}

void SetWindowTitle() {
    std::string title = Env("MM_COOP_TITLE");
    if (title.empty()) {
        return;
    }
    for (Uint32 id = 1; id < 64; id++) {
        SDL_Window* window = SDL_GetWindowFromID(id);
        if (window != nullptr) {
            SDL_SetWindowTitle(window, title.c_str());
            return;
        }
    }
}

void OnFrame() {
    gCoopFrame++;
    if (gConnectionRejected.exchange(false)) {
        QueueNote("Co-op connection rejected. Check lobby and game versions.");
    }
    SilenceMusic();
    SetWindowTitle();
    ReleaseStuckPlayer();
    if (SaveReady()) {
        NoteWeekClears();
        NoteClockJump();
    }
    DrainIncoming();
    ApplyPending();
    PublishRanch();
    if (gIsHost) {
        for (int id = 0; id < MM_COOP_SLOTS; id++) {
            if (!gHorseValid[id]) {
                continue;
            }
            int owner = gHorseStates[id].owner;
            if (owner > 0 && gPeerFd[owner] < 0 && !gLivePose[owner].active) {
                gHorseStates[id].owner = 0;
                gHorseStates[id].mounted = 0;
                SendPacket(PKT_HORSE, gHorseStates[id]);
            }
        }
    }
    UpdateSharedHorses();
    NoteEnemyHealth();
    FlushDamage();
    ResendStrayFairies();
    EnsurePinnacleSeahorse();
    PublishPose();
    PublishActors();
    PublishBoxes();
    PublishBank();
    PublishSave();
    FlushNotes();
    UpdatePuppets();
}

void InitCoop() {
    if (gStarted) {
        return;
    }
    gStarted = true;
    std::string lobby = Env("MM_COOP_LOBBY");
    std::string password = Env("MM_COOP_PASSWORD");
    std::string nick = Env("MM_COOP_NICK");
    std::string port = Env("MM_COOP_PORT");
    std::string sync = Env("MM_COOP_SYNC");
    gCoopConfigured = !Env("MM_COOP_HOST").empty() || !lobby.empty();
    if (!lobby.empty()) {
        gLobby = lobby;
    }
    if (!password.empty()) {
        gPassword = password;
    }
    if (!nick.empty()) {
        gNick = nick;
    }
    if (!port.empty()) {
        gPort = std::atoi(port.c_str());
    }
    if (!sync.empty()) {
        gSyncMode = std::atoi(sync.c_str());
    }
    gIsHost = Env("MM_COOP_HOST") == "1";
    gMute = Env("MM_COOP_MUTE_BGM") == "1";
    gLocalSlot = gIsHost ? 0 : 0;
    gWelcome = gIsHost;
    std::memset(gLivePose, 0, sizeof(gLivePose));
    std::memset(gSchedule, 0, sizeof(gSchedule));
    std::memset(gScheduleValid, 0, sizeof(gScheduleValid));
    std::memset(gMmCoopPoses, 0, sizeof(gMmCoopPoses));
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        gRemoteScene[slot] = -1;
        gPeerFd[slot] = -1;
    }

    gNetRunning = true;
    gNetThread = std::thread(gIsHost ? HostThread : ClientThread);
    gNetThread.detach();

    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameStateMainStart>(PrepareOcarinaDrop);
    GameInteractor::Instance->RegisterGameHookForID<GameInteractor::AfterKaleidoDrawPage>(PAUSE_ITEM, DrawItemSend);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::AfterEndOfCycleSave>(OnAfterCycle);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSaveLoad>([](s16) {
        gBankReady = false;
        gBankSeqSeen = 0;
        gBankBackupPending = false;
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameStateMainStart>(FlushPendingScene);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameStateUpdate>(OnFrame);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameStateMainFinish>(ApplySharedActors);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameStateMainFinish>(PushPlayers);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnActorKill>([](Actor* actor) { NoteEnemyDeath(actor); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnActorInit>([](Actor* actor) {
        NoteEnemySpawn(actor);
        NoteBoxSpawn(actor);
        NoteEggSpawn(actor);
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnSeqPlayerInit>([](s32 playerIdx, s32) {
        if (gMute && (playerIdx == SEQ_PLAYER_BGM_MAIN || playerIdx == SEQ_PLAYER_BGM_SUB)) {
            SEQCMD_SET_SEQPLAYER_VOLUME(playerIdx, 0, 0);
        }
    });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnItemGive>([](u8 item) {
        NoteLocalHeartPiece(item);
        QueueNote(std::string("You obtained ") + ItemLabel(item) + ".");
    });
}

extern "C" int MmCoop_LocalSlot(void) {
    return gLocalSlot;
}

extern "C" void MmCoop_StrayFairyCollected(Actor* fairy, int dungeonIndex) {
    if (gSyncMode != 1 || !SaveReady() || fairy == nullptr || dungeonIndex < 0 || dungeonIndex >= 10) {
        return;
    }
    StrayFairyPacket packet = {};
    packet.scene = gPlayState->sceneId;
    packet.slot = gLocalSlot;
    packet.dungeon = static_cast<uint8_t>(dungeonIndex);
    packet.type = STRAY_FAIRY_TYPE(fairy);
    packet.flag = STRAY_FAIRY_GET_FLAG(fairy);
    packet.cycleEpoch = gCycleEpoch;
    if (RememberStrayFairy(packet) && (gIsHost || gWelcome)) {
        SendPacket(PKT_STRAY_FAIRY, packet);
    }
}

} // namespace coop

void CoopDrawPauseText(PlayState* play, const char* text, int x, int y, int height) {
    int length = static_cast<int>(std::strlen(text));
    if (length <= 0 || length > 40 || play == nullptr) {
        return;
    }
    Vtx* vtx = static_cast<Vtx*>(GRAPH_ALLOC(play->state.gfxCtx, length * 4 * sizeof(Vtx)));
    int pen = x;
    for (int i = 0; i < length; i++) {
        int advance =
            static_cast<int>(Ship_GetCharFontWidthNES(static_cast<uint8_t>(text[i])) * height / FONT_CHAR_TEX_WIDTH);
        if (advance < 1) {
            advance = height / 2;
        }
        Vtx* v = &vtx[i * 4];
        v[0].v.ob[0] = v[2].v.ob[0] = static_cast<int16_t>(pen);
        v[1].v.ob[0] = v[3].v.ob[0] = static_cast<int16_t>(pen + advance);
        v[0].v.ob[1] = v[1].v.ob[1] = static_cast<int16_t>(y);
        v[2].v.ob[1] = v[3].v.ob[1] = static_cast<int16_t>(y - height);
        v[0].v.tc[0] = v[0].v.tc[1] = v[1].v.tc[1] = v[2].v.tc[0] = 0;
        v[1].v.tc[0] = v[3].v.tc[0] = FONT_CHAR_TEX_WIDTH << 5;
        v[2].v.tc[1] = v[3].v.tc[1] = FONT_CHAR_TEX_HEIGHT << 5;
        for (int corner = 0; corner < 4; corner++) {
            v[corner].v.ob[2] = 8;
            v[corner].v.flag = 0;
            v[corner].v.cn[0] = v[corner].v.cn[1] = v[corner].v.cn[2] = v[corner].v.cn[3] = 255;
        }
        pen += advance + 1;
    }

    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCombineLERP(POLY_OPA_DISP++, PRIMITIVE, ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0, PRIMITIVE,
                      ENVIRONMENT, TEXEL0, ENVIRONMENT, TEXEL0, 0, PRIMITIVE, 0);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 220, 255);
    gDPSetEnvColor(POLY_OPA_DISP++, 20, 10, 0, 0);
    for (int i = 0; i < length; i += 16) {
        int count = length - i;
        if (count > 16) {
            count = 16;
        }
        gSPVertex(POLY_OPA_DISP++, reinterpret_cast<uintptr_t>(&vtx[i * 4]), count * 4, 0);
        for (int j = 0; j < count; j++) {
            TexturePtr texture = Ship_GetCharFontTextureNES(static_cast<uint8_t>(text[i + j]));
            gDPLoadTextureBlock_4b(POLY_OPA_DISP++, texture, G_IM_FMT_I, FONT_CHAR_TEX_WIDTH, FONT_CHAR_TEX_HEIGHT, 0,
                                   G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                                   G_TX_NOLOD, G_TX_NOLOD);
            gSP1Quadrangle(POLY_OPA_DISP++, j * 4, j * 4 + 2, j * 4 + 3, j * 4 + 1, 0);
        }
    }
    CLOSE_DISPS(play->state.gfxCtx);
}

void CoopDrawPausePlate(PlayState* play, int x, int y, int width, int height) {
    if (play == nullptr) {
        return;
    }
    Vtx* vtx = static_cast<Vtx*>(GRAPH_ALLOC(play->state.gfxCtx, 4 * sizeof(Vtx)));
    vtx[0].v.ob[0] = vtx[2].v.ob[0] = static_cast<int16_t>(x);
    vtx[1].v.ob[0] = vtx[3].v.ob[0] = static_cast<int16_t>(x + width);
    vtx[0].v.ob[1] = vtx[1].v.ob[1] = static_cast<int16_t>(y);
    vtx[2].v.ob[1] = vtx[3].v.ob[1] = static_cast<int16_t>(y - height);
    for (int i = 0; i < 4; i++) {
        vtx[i].v.ob[2] = 4;
        vtx[i].v.flag = 0;
        vtx[i].v.tc[0] = vtx[i].v.tc[1] = 0;
        vtx[i].v.cn[0] = vtx[i].v.cn[1] = vtx[i].v.cn[2] = vtx[i].v.cn[3] = 255;
    }
    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCombineLERP(POLY_OPA_DISP++, 0, 0, 0, PRIMITIVE, 0, 0, 0, PRIMITIVE, 0, 0, 0, PRIMITIVE, 0, 0, 0, PRIMITIVE);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 16, 12, 8, 220);
    gSPVertex(POLY_OPA_DISP++, reinterpret_cast<uintptr_t>(vtx), 4, 0);
    gSP1Quadrangle(POLY_OPA_DISP++, 0, 2, 3, 1, 0);
    CLOSE_DISPS(play->state.gfxCtx);
}

int MmCoop_RequestHorseMount(Actor* horse, int mountSide) {
    return coop::RequestHorseMount(horse, mountSide);
}

int MmCoop_HasSharedHorse(int id) {
    return id >= 0 && id < MM_COOP_SLOTS && coop::HorseActorIsLive(coop::gHorses[id]) &&
           reinterpret_cast<EnHorse*>(coop::gHorses[id])->skin.skeletonHeader != nullptr;
}

int MmCoop_RanchInvasionState(int alienCount, int defending) {
    return coop::RanchInvasionState(alienCount, defending != 0);
}

int MmCoop_RanchAlienSync(int index, uint32_t* generation) {
    return coop::RanchAlienSync(index, generation);
}

int MmCoop_RanchAlienHit(int index, uint32_t generation) {
    return coop::RanchAlienHit(index, generation);
}

static RegisterShipInitFunc sMmCoopInit(coop::InitCoop);
