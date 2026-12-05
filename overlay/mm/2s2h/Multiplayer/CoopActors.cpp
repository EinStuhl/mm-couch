#include "2s2h/Multiplayer/CoopInternal.h"
#include "2s2h/Multiplayer/QuestReactions.h"

namespace coop {

bool StandingOnDekuFlower() {
    Player* player = GET_PLAYER(gPlayState);
    if (player == nullptr || player->actor.floorPoly == nullptr || player->actor.floorBgId == BGCHECK_SCENE) {
        return false;
    }
    DynaPolyActor* floor = DynaPoly_GetActor(&gPlayState->colCtx, player->actor.floorBgId);
    return floor != nullptr && floor->actor.id == ACTOR_OBJ_ETCETERA;
}

void ApplySwitchWord(int baseFlag, uint32_t remote, uint32_t seen) {
    int scene = gPlayState->sceneId;
    uint32_t eggMask = scene >= 0 && scene < MM_COOP_SCENES ? gEggSwitchMasks[scene][baseFlag >> 5] : 0;
    for (int bit = 0; bit < 32; bit++) {
        uint32_t mask = 1u << bit;
        int flag = baseFlag + bit;
        if ((remote & mask) != 0 && !Flags_GetSwitch(gPlayState, flag)) {
            Flags_SetSwitch(gPlayState, flag);
        } else if ((seen & mask) != 0 && (remote & mask) == 0 && (eggMask & mask) == 0 &&
                   Flags_GetSwitch(gPlayState, flag)) {
            Flags_UnsetSwitch(gPlayState, flag);
        }
    }
}

void NoteEggSpawn(Actor* actor) {
    if (gSyncMode != 1 || gPlayState == nullptr || actor->id != ACTOR_EN_ZORAEGG ||
        ZORA_EGG_GET_TYPE(actor) != ZORA_EGG_TYPE_00) {
        return;
    }
    int scene = gPlayState->sceneId;
    int flag = ZORA_EGG_GET_SWITCH_FLAG(actor);
    if (scene < 0 || scene >= MM_COOP_SCENES || flag <= SWITCH_FLAG_NONE || flag >= 0x80) {
        return;
    }
    uint32_t mask = 1u << (flag & 0x1F);
    int word = flag >> 5;
    gEggSwitchMasks[scene][word] |= mask;
    int original = Play_GetOriginalSceneId(scene);
    if (original < 0 || original >= MM_COOP_SCENES) {
        return;
    }
    auto& cycle = gSaveContext.cycleSceneFlags[original];
    uint32_t saved = word == 0 ? cycle.switch0 : word == 1 ? cycle.switch1 : 0;
    if ((saved & mask) != 0 && !Flags_GetSwitch(gPlayState, flag)) {
        Flags_SetSwitch(gPlayState, flag);
    }
}

void FlushPendingScene() {
    if (!gLiveSwitches.waiting || !SaveReady() || gPlayState->sceneId != gLiveSwitches.scene) {
        return;
    }
    /* The flower's polygon is freed if its collision is rebuilt while Link is on it. */
    if (StandingOnDekuFlower()) {
        return;
    }
    auto& flags = gPlayState->actorCtx.sceneFlags;
    ApplySwitchWord(0x00, gLiveSwitches.switches[0], gLiveSwitches.seen[0]);
    ApplySwitchWord(0x20, gLiveSwitches.switches[1], gLiveSwitches.seen[1]);
    ApplySwitchWord(0x40, gLiveSwitches.switches[2], gLiveSwitches.seen[2]);
    ApplySwitchWord(0x60, gLiveSwitches.switches[3], gLiveSwitches.seen[3]);
    flags.chest |= gLiveSwitches.chest;
    flags.clearedRoom |= gLiveSwitches.cleared;
    flags.clearedRoomTemp |= gLiveSwitches.clearedTemp;
    flags.collectible[0] |= gLiveSwitches.collect;
    for (int word = 0; word < 4; word++) {
        gLiveSwitches.seen[word] = gLiveSwitches.switches[word];
    }
    gLiveSwitches.waiting = false;
}

bool CutscenePlaying() {
    if (gPlayState->csCtx.state != CS_STATE_IDLE) {
        return true;
    }
    Player* player = GET_PLAYER(gPlayState);
    return player != nullptr && player->csAction != PLAYER_CSACTION_NONE;
}

bool ActorMovesWithPlayers(const Actor* actor) {
    /* The ranch invasion has a shared respawn schedule, not ordinary health
     * or nearest-player ownership. Its aliens must be allowed to respawn. */
    if (actor->id == ACTOR_EN_INVADEPOH) return false;
    /* Story characters follow the shared flags and the clock on their own.
     * Copying their position teleports a quest step the other screen has not done.
     * Tatl is one fairy per player. Copying her parks her on the other player. */
    if (actor->id == ACTOR_PLAYER || actor->id == ACTOR_EN_MM_COOP || actor->id == ACTOR_DM_STK ||
        actor->id == ACTOR_DM_CHAR02 || actor->category == ACTORCAT_NPC ||
        (actor->id == ACTOR_EN_ELF && (actor->params & 0xF) == 0)) {
        return false;
    }
    switch (actor->category) {
        case ACTORCAT_ENEMY:
        case ACTORCAT_BOSS:
            /* Health is a damage event. This screen's own AI keeps moving the actor. */
            return false;
        case ACTORCAT_PROP:
        case ACTORCAT_ITEMACTION: {
            float dx = actor->world.pos.x - actor->home.pos.x;
            float dy = actor->world.pos.y - actor->home.pos.y;
            float dz = actor->world.pos.z - actor->home.pos.z;
            return dx * dx + dy * dy + dz * dz > 25.0f;
        }
        default:
            return false;
    }
}

bool SameHome(const Actor* actor, float x, float y, float z) {
    float dx = actor->home.pos.x - x;
    float dy = actor->home.pos.y - y;
    float dz = actor->home.pos.z - z;
    return dx * dx + dy * dy + dz * dz < 4.0f;
}

int CollectAnchors(ActorAnchor* out) {
    int count = 0;
    Player* player = GET_PLAYER(gPlayState);
    if (player != nullptr) {
        out[count++] = {player->actor.world.pos.x, player->actor.world.pos.y, player->actor.world.pos.z, gLocalSlot};
    }
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        if (slot == gLocalSlot || !gLivePose[slot].active || gLivePose[slot].sceneId != gPlayState->sceneId) {
            continue;
        }
        out[count++] = {gLivePose[slot].x, gLivePose[slot].y, gLivePose[slot].z, slot};
    }
    return count;
}

bool LocalOwnsActor(const Actor* actor, const ActorAnchor* anchors, int count) {
    float best = kActorRadius * kActorRadius;
    int bestSlot = -1;
    for (int i = 0; i < count; i++) {
        float dx = actor->world.pos.x - anchors[i].x;
        float dy = actor->world.pos.y - anchors[i].y;
        float dz = actor->world.pos.z - anchors[i].z;
        float dist = dx * dx + dy * dy + dz * dz;
        if (bestSlot < 0 || dist < best || (dist == best && anchors[i].slot < bestSlot)) {
            best = dist;
            bestSlot = anchors[i].slot;
        }
    }
    return bestSlot == static_cast<int>(gLocalSlot) && best <= kActorRadius * kActorRadius;
}

void PublishActors() {
    if (!SaveReady() || (!gIsHost && !gWelcome) || CutscenePlaying()) {
        return;
    }
    ActorAnchor anchors[MM_COOP_SLOTS];
    int anchorCount = CollectAnchors(anchors);
    if (anchorCount < 2) {
        return;
    }

    struct SeenHome {
        int16_t id;
        int16_t params;
        float x;
        float y;
        float z;
        uint8_t count;
    };
    SeenHome seen[192];
    int seenCount = 0;
    ActorPacket packet = {};
    packet.slot = gLocalSlot;
    packet.scene = gPlayState->sceneId;
    packet.cycleEpoch = gCycleEpoch;
    packet.frame = gPlayState->gameplayFrames;

    for (int category = 0; category < ACTORCAT_MAX; category++) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[category].first; actor != nullptr; actor = actor->next) {
            if (!ActorMovesWithPlayers(actor)) {
                continue;
            }
            uint8_t ordinal = 0;
            int seenIndex = -1;
            for (int i = 0; i < seenCount; i++) {
                if (seen[i].id == actor->id && seen[i].params == actor->params &&
                    SameHome(actor, seen[i].x, seen[i].y, seen[i].z)) {
                    seenIndex = i;
                    break;
                }
            }
            if (seenIndex >= 0) {
                ordinal = seen[seenIndex].count++;
            } else if (seenCount < 192) {
                seen[seenCount++] = {actor->id, actor->params, actor->home.pos.x, actor->home.pos.y, actor->home.pos.z, 1};
            }
            if (!LocalOwnsActor(actor, anchors, anchorCount)) {
                continue;
            }
            float dx = actor->world.pos.x - anchors[0].x;
            float dy = actor->world.pos.y - anchors[0].y;
            float dz = actor->world.pos.z - anchors[0].z;
            float dist = dx * dx + dy * dy + dz * dz;
            int index = packet.count;
            if (packet.count >= kActorSamples) {
                index = 0;
                float worst = 0.0f;
                for (int i = 0; i < packet.count; i++) {
                    float sx = packet.samples[i].x - anchors[0].x;
                    float sy = packet.samples[i].y - anchors[0].y;
                    float sz = packet.samples[i].z - anchors[0].z;
                    float sampleDist = sx * sx + sy * sy + sz * sz;
                    if (sampleDist > worst) {
                        worst = sampleDist;
                        index = i;
                    }
                }
                if (dist >= worst) {
                    continue;
                }
            } else {
                packet.count++;
            }
            ActorSample& sample = packet.samples[index];
            sample.id = actor->id;
            sample.params = actor->params;
            sample.yaw = actor->shape.rot.y;
            sample.ordinal = ordinal;
            sample.category = actor->category;
            sample.health = actor->colChkInfo.health;
            sample.homeX = actor->home.pos.x;
            sample.homeY = actor->home.pos.y;
            sample.homeZ = actor->home.pos.z;
            sample.x = actor->world.pos.x;
            sample.y = actor->world.pos.y;
            sample.z = actor->world.pos.z;
        }
    }
    if (packet.count > 0) {
        SendPacket(PKT_ACTORS, packet);
    }
}

Actor* FindSharedActor(const ActorSample& sample) {
    if (sample.category >= ACTORCAT_MAX) {
        return nullptr;
    }
    int seen = 0;
    for (Actor* actor = gPlayState->actorCtx.actorLists[sample.category].first; actor != nullptr; actor = actor->next) {
        if (actor->id != sample.id || actor->params != sample.params ||
            !SameHome(actor, sample.homeX, sample.homeY, sample.homeZ)) {
            continue;
        }
        if (seen == sample.ordinal) {
            return actor;
        }
        seen++;
    }
    return nullptr;
}

void EnsurePinnacleSeahorse() {
    const QuestReaction* reaction = QuestReaction_Find(ACTOR_EN_OT, QUEST_KIND_SPAWN_PARTNER);
    if (reaction == nullptr || gSyncMode != 1 || !SaveReady() || gPlayState->sceneId != reaction->scene) {
        return;
    }
    if (reaction->weekEventAlt != 0 && CHECK_WEEKEVENTREG(reaction->weekEventAlt)) {
        return;
    }

    uint8_t defeated = 0;
    int lastPython = -1;
    for (const DeadEnemy& dead : gDead) {
        if (dead.used && dead.scene == reaction->scene && dead.id == ACTOR_EN_DRAGON && dead.params >= 0 &&
            dead.params < 8) {
            defeated |= 1 << dead.params;
            lastPython = dead.params;
        }
    }
    bool cleared = reaction->weekEvent != 0 && CHECK_WEEKEVENTREG(reaction->weekEvent);
    if (defeated != 0xFF && !cleared) {
        return;
    }

    /* Let the normal last Python finish its death animation and spawn the partner first. */
    if (!cleared) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_ENEMY].first; actor != nullptr;
             actor = actor->next) {
            if (actor->id == ACTOR_EN_DRAGON && actor->update != nullptr) {
                return;
            }
        }
    }

    if (!cleared) {
        SET_WEEKEVENTREG(reaction->weekEvent);
        gForceSubscreen = true;
        cleared = true;
    }
    bool marked = false;
    for (uint32_t flag : reaction->extraFlags) {
        if (flag != 0 && CHECK_WEEKEVENTREG(flag)) {
            marked = true;
            break;
        }
    }
    if (!marked) {
        if (lastPython < 0) {
            lastPython = 7;
        }
        if (lastPython >= 0 && lastPython < 8 && reaction->extraFlags[lastPython] != 0) {
            SET_WEEKEVENTREG(reaction->extraFlags[lastPython]);
            gForceSubscreen = true;
        }
    }

    Actor* released = nullptr;
    for (Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_NPC].first; actor != nullptr; actor = actor->next) {
        if (actor->id != ACTOR_EN_OT || actor->update == nullptr) {
            continue;
        }
        if (SEAHORSE_GET_TYPE(actor) == SEAHORSE_TYPE_1) {
            return;
        }
        if (SEAHORSE_GET_TYPE(actor) == SEAHORSE_TYPE_2 && actor->home.rot.z == 0) {
            released = actor;
        }
    }
    Actor* den = nullptr;
    for (Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_ITEMACTION].first; actor != nullptr;
         actor = actor->next) {
        if (actor->id == ACTOR_BG_SINKAI_KABE && actor->update != nullptr && actor->params == lastPython) {
            den = actor;
            break;
        }
    }
    Actor* anchor = released != nullptr ? released : &GET_PLAYER(gPlayState)->actor;
    float x = anchor->world.pos.x + 75.0f;
    float y = anchor->world.pos.y;
    float z = anchor->world.pos.z;
    int16_t yaw = anchor->world.rot.y;
    int16_t csId = anchor->csId;
    uint32_t halfDaysBits = anchor->halfDaysBits;
    if (den != nullptr) {
        x = den->home.pos.x + Math_SinS(den->world.rot.y + 0x8000) * 500.0f;
        y = den->home.pos.y - 100.0f;
        z = den->home.pos.z + Math_CosS(den->world.rot.y + 0x8000) * 500.0f;
        yaw = den->shape.rot.y;
        csId = den->csId;
        halfDaysBits = den->halfDaysBits;
    }
    Actor_SpawnAsChildAndCutscene(&gPlayState->actorCtx, gPlayState, ACTOR_EN_OT, x, y, z, 0, yaw, 0,
                                  SEAHORSE_PARAMS(SEAHORSE_TYPE_1, 0, 0), csId, halfDaysBits, nullptr);
}

void ApplySharedActors() {
    if (!SaveReady() || CutscenePlaying()) {
        return;
    }
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        if (slot == gLocalSlot || !gActorSyncValid[slot]) {
            continue;
        }
        const ActorPacket& packet = gActorSync[slot];
        if (!gLivePose[slot].active || !ProgressSyncRules::SameCycle(packet.cycleEpoch, gCycleEpoch) ||
            packet.scene != gPlayState->sceneId || packet.frame == gActorAppliedFrame[slot]) {
            continue;
        }
        gActorAppliedFrame[slot] = packet.frame;
        for (int i = 0; i < packet.count && i < kActorSamples; i++) {
            const ActorSample& sample = packet.samples[i];
            Actor* actor = FindSharedActor(sample);
            if (actor == nullptr || actor->id == ACTOR_PLAYER || actor->id == ACTOR_EN_MM_COOP ||
                actor->id == ACTOR_EN_INVADEPOH ||
                (actor->id == ACTOR_EN_ELF && (actor->params & 0xF) == 0) || ActorInOwnCutscene(actor)) {
                continue;
            }
            if (actor->category == ACTORCAT_ENEMY || actor->category == ACTORCAT_BOSS) {
                continue;
            }
            if (actor->update == nullptr || actor->colChkInfo.health == 0) {
                continue;
            }
            actor->world.pos.x = sample.x;
            actor->world.pos.y = sample.y;
            actor->world.pos.z = sample.z;
            actor->prevPos = actor->world.pos;
            actor->shape.rot.y = sample.yaw;
            actor->world.rot.y = sample.yaw;
        }
    }
}

float DistSq(float ax, float ay, float az, float bx, float by, float bz) {
    float dx = ax - bx;
    float dy = ay - by;
    float dz = az - bz;
    return dx * dx + dy * dy + dz * dz;
}

void SnapBox(Actor* actor, const PushedBox& box) {
    actor->world.pos.x = box.x;
    actor->world.pos.y = box.y;
    actor->world.pos.z = box.z;
    actor->prevPos = actor->world.pos;
    actor->home.pos = actor->world.pos;
    actor->shape.rot.y = box.yaw;
    actor->world.rot.y = box.yaw;
}

void NoteBoxSpawn(Actor* actor) {
    if (gPlayState == nullptr || actor == nullptr || actor->id != ACTOR_OBJ_OSHIHIKI || actor->update == nullptr) {
        return;
    }
    PushedBox* box = FindBox(gPlayState->sceneId, actor->room, actor->params, actor->home.pos.x, actor->home.pos.y,
                             actor->home.pos.z);
    if (box == nullptr) {
        box = AddBox(gPlayState->sceneId, actor->room, actor->params, actor->home.pos.x, actor->home.pos.y,
                     actor->home.pos.z);
        box->yaw = actor->shape.rot.y;
    }
    box->bound = actor;
    box->localPush = false;
    if (box->moved && DistSq(actor->world.pos.x, actor->world.pos.y, actor->world.pos.z, box->spawnX, box->spawnY,
                             box->spawnZ) < 64.0f &&
        DistSq(actor->world.pos.x, actor->world.pos.y, actor->world.pos.z, box->x, box->y, box->z) > 64.0f) {
        SnapBox(actor, *box);
        box->snapped = true;
    }
}

void RememberRemoteBox(const BoxSample& sample) {
    PushedBox* box = FindBox(sample.scene, sample.room, sample.params, sample.spawnX, sample.spawnY, sample.spawnZ);
    if (box == nullptr) {
        box = AddBox(sample.scene, sample.room, sample.params, sample.spawnX, sample.spawnY, sample.spawnZ);
    }
    if (box->bound != nullptr && box->localPush) {
        return;
    }
    box->x = sample.x;
    box->y = sample.y;
    box->z = sample.z;
    box->yaw = sample.yaw;
    box->moved = DistSq(sample.x, sample.y, sample.z, sample.spawnX, sample.spawnY, sample.spawnZ) > 64.0f;
    if (box->bound != nullptr &&
        DistSq(box->bound->world.pos.x, box->bound->world.pos.y, box->bound->world.pos.z, sample.x, sample.y, sample.z) >
            1.0f) {
        SnapBox(box->bound, *box);
        box->snapped = true;
    }
}

void ApplyBoxPacket(const BoxPacket& packet) {
    if (!ProgressSyncRules::SameCycle(packet.cycleEpoch, gCycleEpoch)) {
        return;
    }
    int count = packet.count;
    if (count > kBoxSamples) {
        count = kBoxSamples;
    }
    for (int i = 0; i < count; i++) {
        RememberRemoteBox(packet.boxes[i]);
    }
}

void PublishBoxes() {
    if (!SaveReady() || gPlayState == nullptr || (!gIsHost && !gWelcome)) {
        return;
    }
    Actor* blocks[32];
    int blockCount = 0;
    for (int category = 0; category < ACTORCAT_MAX && blockCount < 32; category++) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[category].first; actor != nullptr && blockCount < 32;
             actor = actor->next) {
            if (actor->id == ACTOR_OBJ_OSHIHIKI && actor->update != nullptr) {
                blocks[blockCount++] = actor;
            }
        }
    }
    for (PushedBox& box : gBoxes) {
        if (!box.used || box.bound == nullptr) {
            continue;
        }
        bool live = false;
        for (int i = 0; i < blockCount; i++) {
            if (blocks[i] == box.bound) {
                live = true;
                break;
            }
        }
        if (!live) {
            box.bound = nullptr;
            box.localPush = false;
        }
    }
    for (int i = 0; i < blockCount; i++) {
        Actor* actor = blocks[i];
        PushedBox* box = nullptr;
        for (PushedBox& candidate : gBoxes) {
            if (candidate.used && candidate.bound == actor) {
                box = &candidate;
                break;
            }
        }
        if (box == nullptr) {
            box = FindBox(gPlayState->sceneId, actor->room, actor->params, actor->home.pos.x, actor->home.pos.y,
                          actor->home.pos.z);
        }
        if (box == nullptr) {
            box = AddBox(gPlayState->sceneId, actor->room, actor->params, actor->home.pos.x, actor->home.pos.y,
                         actor->home.pos.z);
            box->yaw = actor->shape.rot.y;
        }
        box->bound = actor;
        if (box->snapped) {
            box->snapped = false;
            continue;
        }
        if (DistSq(actor->world.pos.x, actor->world.pos.y, actor->world.pos.z, box->x, box->y, box->z) > 1.0f) {
            box->x = actor->world.pos.x;
            box->y = actor->world.pos.y;
            box->z = actor->world.pos.z;
            box->yaw = actor->shape.rot.y;
            box->localPush = true;
            box->moved = DistSq(box->x, box->y, box->z, box->spawnX, box->spawnY, box->spawnZ) > 64.0f;
            box->dirty = box->moved;
        }
    }

    gBoxTick++;
    bool resend = (gBoxTick % 40) == 0;
    BoxPacket packet = {};
    packet.cycleEpoch = gCycleEpoch;
    for (PushedBox& box : gBoxes) {
        if (!box.used || !box.moved || (!box.dirty && !resend)) {
            continue;
        }
        if (packet.count >= kBoxSamples) {
            SendPacket(PKT_BOXES, packet);
            packet = {};
            packet.cycleEpoch = gCycleEpoch;
        }
        BoxSample& sample = packet.boxes[packet.count++];
        sample.scene = box.scene;
        sample.params = box.params;
        sample.yaw = box.yaw;
        sample.room = box.room;
        sample.spawnX = box.spawnX;
        sample.spawnY = box.spawnY;
        sample.spawnZ = box.spawnZ;
        sample.x = box.x;
        sample.y = box.y;
        sample.z = box.z;
        box.dirty = false;
    }
    if (packet.count > 0) {
        SendPacket(PKT_BOXES, packet);
    }
}

} // namespace coop
