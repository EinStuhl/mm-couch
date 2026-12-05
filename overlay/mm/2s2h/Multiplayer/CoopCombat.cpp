#include "2s2h/Multiplayer/CoopInternal.h"

namespace coop {

void ResetEnemyDeaths() {
    std::memset(gDead, 0, sizeof(gDead));
    std::memset(gTracked, 0, sizeof(gTracked));
    gTrackedScene = -2;
    gDamageQueue.clear();
    gDeadResend = 0;
}

bool IsCombatant(const Actor* actor) {
    return actor->id != ACTOR_EN_INVADEPOH &&
           (actor->category == ACTORCAT_ENEMY || actor->category == ACTORCAT_BOSS);
}

uint8_t EnemyOrdinal(const Actor* actor) {
    if (actor->category >= ACTORCAT_MAX) {
        return 0;
    }
    uint8_t ordinal = 0;
    for (Actor* cur = gPlayState->actorCtx.actorLists[actor->category].first; cur != nullptr; cur = cur->next) {
        if (cur == actor) {
            break;
        }
        if (cur->id == actor->id && cur->params == actor->params &&
            SameHome(cur, actor->home.pos.x, actor->home.pos.y, actor->home.pos.z)) {
            ordinal++;
        }
    }
    return ordinal;
}

TrackedEnemy* FindTracked(const Actor* actor, uint8_t ordinal) {
    for (TrackedEnemy& tracked : gTracked) {
        if (!tracked.used || tracked.id != actor->id || tracked.params != actor->params || tracked.ordinal != ordinal) {
            continue;
        }
        if (SameHome(actor, tracked.homeX, tracked.homeY, tracked.homeZ)) {
            return &tracked;
        }
    }
    return nullptr;
}

TrackedEnemy* FindTrackedHome(const Actor* actor) {
    for (TrackedEnemy& tracked : gTracked) {
        if (!tracked.used || tracked.id != actor->id) {
            continue;
        }
        if (SameHome(actor, tracked.homeX, tracked.homeY, tracked.homeZ)) {
            return &tracked;
        }
    }
    return nullptr;
}

void RememberHealth(const Actor* actor, uint8_t health) {
    if (!IsCombatant(actor) || !SaveReady()) {
        return;
    }
    if (gTrackedScene != gPlayState->sceneId) {
        std::memset(gTracked, 0, sizeof(gTracked));
        gTrackedScene = gPlayState->sceneId;
    }
    uint8_t ordinal = EnemyOrdinal(actor);
    TrackedEnemy* tracked = FindTracked(actor, ordinal);
    if (tracked == nullptr) {
        for (TrackedEnemy& slot : gTracked) {
            if (!slot.used) {
                tracked = &slot;
                break;
            }
        }
    }
    if (tracked == nullptr) {
        return;
    }
    tracked->used = true;
    tracked->seen = true;
    tracked->id = actor->id;
    tracked->params = actor->params;
    tracked->ordinal = ordinal;
    tracked->category = actor->category;
    tracked->room = actor->room;
    tracked->health = health;
    tracked->homeX = actor->home.pos.x;
    tracked->homeY = actor->home.pos.y;
    tracked->homeZ = actor->home.pos.z;
}

void ForgetEnemy(const Actor* actor) {
    TrackedEnemy* tracked = FindTrackedHome(actor);
    if (tracked != nullptr) {
        tracked->used = false;
    }
}

void QueueEnemyHealth(const Actor* actor, uint8_t health) {
    if (!IsCombatant(actor)) {
        return;
    }
    uint8_t ordinal = EnemyOrdinal(actor);
    for (DamageHit& hit : gDamageQueue) {
        if (hit.id == actor->id && hit.params == actor->params && hit.ordinal == ordinal && hit.category == actor->category &&
            fabsf(hit.homeX - actor->home.pos.x) < 2.0f && fabsf(hit.homeY - actor->home.pos.y) < 2.0f &&
            fabsf(hit.homeZ - actor->home.pos.z) < 2.0f) {
            if (health < hit.health) {
                hit.health = health;
            }
            return;
        }
    }
    if (gDamageQueue.size() >= 48) {
        gDamageQueue.erase(gDamageQueue.begin());
    }
    DamageHit hit = {};
    hit.homeX = actor->home.pos.x;
    hit.homeY = actor->home.pos.y;
    hit.homeZ = actor->home.pos.z;
    hit.id = actor->id;
    hit.params = actor->params;
    hit.x = actor->world.pos.x;
    hit.y = actor->world.pos.y;
    hit.z = actor->world.pos.z;
    hit.category = actor->category;
    hit.ordinal = ordinal;
    hit.health = health;
    hit.room = actor->room;
    gDamageQueue.push_back(hit);
}

bool DeadMatches(const DeadEnemy& dead, int16_t scene, int16_t id, int8_t room, float homeX, float homeY, float homeZ) {
    if (!dead.used || dead.scene != scene || dead.id != id) {
        return false;
    }
    if (dead.room >= 0 && room >= 0 && dead.room != room) {
        return false;
    }
    float dx = dead.homeX - homeX;
    float dy = dead.homeY - homeY;
    float dz = dead.homeZ - homeZ;
    return dx * dx + dy * dy + dz * dz < 4.0f;
}

void RememberDead(int16_t scene, int16_t id, int16_t params, uint8_t category, int8_t room, float homeX, float homeY,
                  float homeZ, float x, float y, float z) {
    for (const DeadEnemy& dead : gDead) {
        if (!DeadMatches(dead, scene, id, room, homeX, homeY, homeZ)) {
            continue;
        }
        float dx = dead.x - x;
        float dy = dead.y - y;
        float dz = dead.z - z;
        if (dx * dx + dy * dy + dz * dz < 400.0f) {
            return;
        }
    }
    DeadEnemy* slot = nullptr;
    for (DeadEnemy& dead : gDead) {
        if (!dead.used) {
            slot = &dead;
            break;
        }
    }
    if (slot == nullptr) {
        slot = &gDead[0];
    }
    slot->used = true;
    slot->scene = scene;
    slot->category = category;
    slot->id = id;
    slot->params = params;
    slot->room = room;
    slot->homeX = homeX;
    slot->homeY = homeY;
    slot->homeZ = homeZ;
    slot->x = x;
    slot->y = y;
    slot->z = z;
}

void RememberDeadActor(const Actor* actor) {
    if (gPlayState == nullptr) {
        return;
    }
    uint8_t category = actor->category;
    if (category != ACTORCAT_ENEMY && category != ACTORCAT_BOSS) {
        TrackedEnemy* tracked = FindTrackedHome(actor);
        category = tracked != nullptr ? tracked->category : static_cast<uint8_t>(ACTORCAT_ENEMY);
    }
    RememberDead(gPlayState->sceneId, actor->id, actor->params, category, actor->room, actor->home.pos.x,
                 actor->home.pos.y, actor->home.pos.z, actor->world.pos.x, actor->world.pos.y, actor->world.pos.z);
}

Actor* FindLivingEnemy(int16_t id, int8_t room, float homeX, float homeY, float homeZ, float x, float y, float z) {
    if (gPlayState == nullptr) {
        return nullptr;
    }
    Actor* best = nullptr;
    float bestDist = 0.0f;
    int categories[] = {ACTORCAT_ENEMY, ACTORCAT_BOSS};
    for (int category : categories) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[category].first; actor != nullptr; actor = actor->next) {
            if (actor->id != id || actor->update == nullptr || actor->colChkInfo.health == 0 ||
                !SameHome(actor, homeX, homeY, homeZ)) {
                continue;
            }
            if (room >= 0 && actor->room >= 0 && actor->room != room) {
                continue;
            }
            float dx = actor->world.pos.x - x;
            float dy = actor->world.pos.y - y;
            float dz = actor->world.pos.z - z;
            float dist = dx * dx + dy * dy + dz * dz;
            if (best == nullptr || dist < bestDist) {
                best = actor;
                bestDist = dist;
            }
        }
    }
    return best;
}

/* Remote damage is an ordered event. Actor_ApplyDamage is the game's own health step.
 * Local AI keeps moving the actor; a forged sword collider is not part of that. */
bool ApplyOwnedDamage(Actor* actor, uint8_t health) {
    if (gPlayState == nullptr || actor == nullptr || health >= actor->colChkInfo.health || ActorInOwnCutscene(actor)) {
        return false;
    }
    uint8_t amount = static_cast<uint8_t>(actor->colChkInfo.health - health);
    actor->colChkInfo.damage = amount;
    if (actor->colChkInfo.damageTable != nullptr) {
        actor->colChkInfo.damageEffect = (actor->colChkInfo.damageTable->attack[0x09] >> 4) & 0xF;
    } else {
        actor->colChkInfo.damageEffect = 0;
    }
    Actor_ApplyDamage(actor);
    Actor_SetColorFilter(actor, COLORFILTER_COLORFLAG_RED, 255, COLORFILTER_BUFFLAG_OPA, 12);
    Player* player = GET_PLAYER(gPlayState);
    if (player != nullptr && player->csAction != PLAYER_CSACTION_NONE) {
        gReleaseAfterDamage = true;
    }
    return true;
}

/* True only while this actor's own cutscene is the one playing. The id stays
 * assigned after the intro, and treating that as "busy" kept bosses at full health. */
bool ActorInOwnCutscene(const Actor* actor) {
    if (actor == nullptr || gPlayState == nullptr || actor->csId == CS_ID_NONE) {
        return false;
    }
    return CutsceneManager_GetCurrentCsId() == actor->csId;
}

void ApplyEnemyHealth(Actor* actor, uint8_t health) {
    if (!IsCombatant(actor) || actor->update == nullptr || health >= actor->colChkInfo.health ||
        ActorInOwnCutscene(actor)) {
        return;
    }
    RememberHealth(actor, actor->colChkInfo.health);
    TrackedEnemy* tracked = FindTracked(actor, EnemyOrdinal(actor));
    if (tracked != nullptr) {
        if (!tracked->pending || health < tracked->pendingHealth) {
            tracked->pendingAge = 0;
        }
        tracked->pending = true;
        tracked->pendingHealth = health;
    }
    if (ApplyOwnedDamage(actor, health) && actor->colChkInfo.health <= health && tracked != nullptr) {
        tracked->pending = false;
    }
}

void FinishDeadEnemy(Actor* actor) {
    if (ActorInOwnCutscene(actor)) {
        return;
    }
    /* Boss and Dinolfos death handlers set encounter state and spawn rewards.
     * Removing the actor directly skips those handlers on the other player. */
    if (actor->category == ACTORCAT_BOSS || actor->id == ACTOR_EN_DINOFOS) {
        if (actor->colChkInfo.health != 0) {
            ApplyOwnedDamage(actor, 0);
        }
        return;
    }
    gApplyingDamage = true;
    actor->colChkInfo.health = 0;
    Actor_Kill(actor);
    gApplyingDamage = false;
}

void ChasePendingHits() {
    if (!SaveReady() || gPlayState == nullptr) {
        return;
    }
    for (TrackedEnemy& tracked : gTracked) {
        if (!tracked.used || !tracked.pending) {
            continue;
        }
        Actor* actor = FindLivingEnemy(tracked.id, tracked.room, tracked.homeX, tracked.homeY, tracked.homeZ,
                                       tracked.homeX, tracked.homeY, tracked.homeZ);
        if (actor == nullptr) {
            tracked.pending = false;
            continue;
        }
        if (actor->colChkInfo.health <= tracked.pendingHealth) {
            tracked.pending = false;
            continue;
        }
        if (ActorInOwnCutscene(actor)) {
            continue;
        }
        ApplyOwnedDamage(actor, tracked.pendingHealth);
        if (actor->colChkInfo.health <= tracked.pendingHealth) {
            tracked.pending = false;
            if (tracked.pendingHealth == 0 && actor->update != nullptr) {
                FinishDeadEnemy(actor);
            }
        }
    }
}

void NoteEnemyDeath(Actor* actor) {
    /* Room changes kill enemies that still have health. A fight only reaches here at 0.
     * Dinolfos leaves the enemy list before the actor is deleted, so a tracked prop still counts. */
    if (gApplyingDamage || !SaveReady() || actor == nullptr || actor->colChkInfo.health != 0) {
        return;
    }
    if (!IsCombatant(actor) && FindTrackedHome(actor) == nullptr) {
        return;
    }
    RememberDeadActor(actor);
    QueueEnemyHealth(actor, 0);
    ForgetEnemy(actor);
}

void NoteEnemySpawn(Actor* actor) {
    if (!SaveReady() || gPlayState == nullptr || actor == nullptr || !IsCombatant(actor)) {
        return;
    }
    int records = 0;
    for (const DeadEnemy& dead : gDead) {
        if (DeadMatches(dead, gPlayState->sceneId, actor->id, actor->room, actor->home.pos.x, actor->home.pos.y,
                        actor->home.pos.z)) {
            records++;
        }
    }
    if (records == 0) {
        return;
    }
    int satisfying = 0;
    int categories[] = {ACTORCAT_ENEMY, ACTORCAT_BOSS};
    for (int category : categories) {
        for (Actor* other = gPlayState->actorCtx.actorLists[category].first; other != nullptr; other = other->next) {
            if (other->id != actor->id || !SameHome(other, actor->home.pos.x, actor->home.pos.y, actor->home.pos.z)) {
                continue;
            }
            if (actor->room >= 0 && other->room >= 0 && other->room != actor->room) {
                continue;
            }
            if (other->update == nullptr || other->colChkInfo.health == 0) {
                satisfying++;
            }
        }
    }
    if (satisfying >= records) {
        return;
    }
    FinishDeadEnemy(actor);
}

void ReapDeadEnemies() {
    if (gPlayState == nullptr) {
        return;
    }
    Actor* claimed[48];
    int claimedCount = 0;
    int categories[] = {ACTORCAT_ENEMY, ACTORCAT_BOSS};
    for (const DeadEnemy& dead : gDead) {
        if (!dead.used || dead.scene != gPlayState->sceneId) {
            continue;
        }
        Actor* best = nullptr;
        float bestDist = 0.0f;
        for (int category : categories) {
            for (Actor* actor = gPlayState->actorCtx.actorLists[category].first; actor != nullptr; actor = actor->next) {
                if (actor->id != dead.id || actor->update == nullptr || actor->colChkInfo.health == 0 ||
                    !SameHome(actor, dead.homeX, dead.homeY, dead.homeZ)) {
                    continue;
                }
                if (dead.room >= 0 && actor->room >= 0 && actor->room != dead.room) {
                    continue;
                }
                bool used = false;
                for (int i = 0; i < claimedCount; i++) {
                    if (claimed[i] == actor) {
                        used = true;
                        break;
                    }
                }
                if (used) {
                    continue;
                }
                float dx = actor->world.pos.x - dead.x;
                float dy = actor->world.pos.y - dead.y;
                float dz = actor->world.pos.z - dead.z;
                float dist = dx * dx + dy * dy + dz * dz;
                if (best == nullptr || dist < bestDist) {
                    best = actor;
                    bestDist = dist;
                }
            }
        }
        if (best == nullptr) {
            continue;
        }
        if (claimedCount < 48) {
            claimed[claimedCount++] = best;
        }
        ApplyEnemyHealth(best, 0);
    }
}

void SendSceneDeaths(int16_t scene) {
    bool any = false;
    for (const DeadEnemy& dead : gDead) {
        if (dead.used && dead.scene == scene) {
            any = true;
            break;
        }
    }
    if (!any) {
        return;
    }
    DamagePacket packet = {};
        packet.slot = gLocalSlot;
        packet.scene = scene;
        packet.cycleEpoch = gCycleEpoch;
        packet.eventGen = ++gDamageGen;
    for (const DeadEnemy& dead : gDead) {
        if (!dead.used || dead.scene != scene) {
            continue;
        }
        if (packet.count >= kDamageHits) {
            SendPacket(PKT_DAMAGE, packet);
            packet.count = 0;
            packet.eventGen = ++gDamageGen;
        }
        DamageHit& hit = packet.hits[packet.count++];
        hit = {};
        hit.homeX = dead.homeX;
        hit.homeY = dead.homeY;
        hit.homeZ = dead.homeZ;
        hit.x = dead.x;
        hit.y = dead.y;
        hit.z = dead.z;
        hit.id = dead.id;
        hit.params = dead.params;
        hit.category = dead.category;
        hit.health = 0;
        hit.room = dead.room;
    }
    if (packet.count > 0) {
        SendPacket(PKT_DAMAGE, packet);
    }
}

void ResendDead() {
    if (!SaveReady() || (!gIsHost && !gWelcome)) {
        return;
    }
    gDeadResend++;
    if (gDeadResend < 20) {
        return;
    }
    gDeadResend = 0;
    if (gPlayState != nullptr) {
        SendSceneDeaths(gPlayState->sceneId);
    }
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        if (slot == gLocalSlot || gRemoteScene[slot] < 0) {
            continue;
        }
        if (gPlayState != nullptr && gRemoteScene[slot] == gPlayState->sceneId) {
            continue;
        }
        SendSceneDeaths(gRemoteScene[slot]);
    }
}

void KillLivingBoss(int16_t id) {
    Actor* found[24];
    int count = 0;
    int categories[] = {ACTORCAT_ENEMY, ACTORCAT_BOSS};
    for (int category : categories) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[category].first; actor != nullptr; actor = actor->next) {
            if (actor->id != id || actor->update == nullptr || actor->colChkInfo.health == 0 ||
                ActorInOwnCutscene(actor)) {
                continue;
            }
            if (count < 24) {
                found[count++] = actor;
            }
        }
    }
    for (int i = 0; i < count; i++) {
        FinishDeadEnemy(found[i]);
    }
}

void ReapClearedBosses() {
    if (!SaveReady()) {
        return;
    }
    int16_t scene = gPlayState->sceneId;
    if (scene == SCENE_MITURIN_BS && CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_WOODFALL_TEMPLE)) {
        KillLivingBoss(ACTOR_BOSS_01);
    } else if (scene == SCENE_HAKUGIN_BS && CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_SNOWHEAD_TEMPLE)) {
        KillLivingBoss(ACTOR_BOSS_HAKUGIN);
    } else if (scene == SCENE_SEA_BS && CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE)) {
        KillLivingBoss(ACTOR_BOSS_03);
    } else if (scene == SCENE_INISIE_BS && CHECK_WEEKEVENTREG(WEEKEVENTREG_CLEARED_STONE_TOWER_TEMPLE)) {
        KillLivingBoss(ACTOR_BOSS_02);
    }
    int room = gPlayState->roomCtx.curRoom.num;
    if (room >= 0 && Flags_GetClear(gPlayState, room)) {
        KillLivingBoss(ACTOR_BOSS_04);
    }
}

void NoteEnemyHealth() {
    if (!SaveReady()) {
        return;
    }
    ReapClearedBosses();
    if (gTrackedScene != gPlayState->sceneId) {
        std::memset(gTracked, 0, sizeof(gTracked));
        gTrackedScene = gPlayState->sceneId;
        gDamageQueue.clear();
    }
    ResendDead();
    ReapDeadEnemies();
    ChasePendingHits();
    for (TrackedEnemy& tracked : gTracked) {
        tracked.seen = false;
    }
    int categories[] = {ACTORCAT_ENEMY, ACTORCAT_BOSS};
    for (int category : categories) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[category].first; actor != nullptr; actor = actor->next) {
            if (actor->update == nullptr || actor->id == ACTOR_EN_INVADEPOH) {
                continue;
            }
            uint8_t ordinal = EnemyOrdinal(actor);
            TrackedEnemy* tracked = FindTracked(actor, ordinal);
            uint8_t health = actor->colChkInfo.health;
            if (tracked != nullptr && health < tracked->health) {
                if (!(tracked->pending && health >= tracked->pendingHealth)) {
                    QueueEnemyHealth(actor, health);
                }
                if (health == 0) {
                    RememberDeadActor(actor);
                }
            }
            bool landed = tracked != nullptr && tracked->pending && health <= tracked->pendingHealth;
            RememberHealth(actor, health);
            if (landed) {
                tracked->pending = false;
            }
        }
    }
    for (TrackedEnemy& tracked : gTracked) {
        if (tracked.used && !tracked.seen) {
            tracked.used = false;
        }
    }
}

void FlushDamage() {
    if (!SaveReady() || (!gIsHost && !gWelcome) || gDamageQueue.empty()) {
        return;
    }
    while (!gDamageQueue.empty()) {
        DamagePacket packet = {};
        packet.slot = gLocalSlot;
        packet.scene = gPlayState->sceneId;
        packet.cycleEpoch = gCycleEpoch;
        packet.eventGen = ++gDamageGen;
        while (!gDamageQueue.empty() && packet.count < kDamageHits) {
            packet.hits[packet.count++] = gDamageQueue.front();
            gDamageQueue.erase(gDamageQueue.begin());
        }
        SendPacket(PKT_DAMAGE, packet);
    }
}

void ApplyDamagePacket(const DamagePacket& packet) {
    if (!SaveReady() || packet.slot >= MM_COOP_SLOTS || packet.slot == gLocalSlot ||
        !ProgressSyncRules::SameCycle(packet.cycleEpoch, gCycleEpoch)) {
        return;
    }
    if (packet.eventGen != 0 && packet.eventGen <= gDamageSeen[packet.slot]) {
        return;
    }
    if (packet.eventGen != 0) {
        gDamageSeen[packet.slot] = packet.eventGen;
    }
    int count = packet.count;
    if (count > kDamageHits) {
        count = kDamageHits;
    }
    for (int i = 0; i < count; i++) {
        const DamageHit& hit = packet.hits[i];
        if (hit.id == ACTOR_EN_INVADEPOH) continue;
        if (hit.health == 0) {
            RememberDead(packet.scene, hit.id, hit.params, hit.category, hit.room, hit.homeX, hit.homeY, hit.homeZ,
                         hit.x, hit.y, hit.z);
        }
        if (gPlayState->sceneId != packet.scene) {
            continue;
        }
        Actor* actor = FindLivingEnemy(hit.id, hit.room, hit.homeX, hit.homeY, hit.homeZ, hit.x, hit.y, hit.z);
        if (actor == nullptr) {
            ActorSample sample = {};
            sample.id = hit.id;
            sample.params = hit.params;
            sample.category = hit.category;
            sample.ordinal = hit.ordinal;
            sample.homeX = hit.homeX;
            sample.homeY = hit.homeY;
            sample.homeZ = hit.homeZ;
            actor = FindSharedActor(sample);
        }
        if (actor == nullptr) {
            continue;
        }
        ApplyEnemyHealth(actor, hit.health);
    }
}

/* A damage event asked for control back. Release once the cutscene itself is gone. */
void ReleaseStuckPlayer() {
    if (!gReleaseAfterDamage || !SaveReady() || gPlayState->pauseCtx.state != PAUSE_STATE_OFF) {
        return;
    }
    Player* player = GET_PLAYER(gPlayState);
    if (player == nullptr || player->csAction == PLAYER_CSACTION_NONE || player->getItemId != GI_NONE) {
        gReleaseAfterDamage = false;
        return;
    }
    if (gPlayState->csCtx.state != CS_STATE_IDLE || CutsceneManager_GetCurrentCsId() != CS_ID_NONE) {
        return;
    }
    Player_SetCsAction(gPlayState, &player->actor, PLAYER_CSACTION_END);
    gReleaseAfterDamage = false;
}

} // namespace coop
