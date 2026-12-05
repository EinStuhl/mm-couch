#include "2s2h/Multiplayer/CoopInternal.h"

namespace coop {

void CapturePose(MmCoopPose* pose) {
    std::memset(pose, 0, sizeof(*pose));
    pose->active = 1;
    pose->sceneId = gPlayState->sceneId;
    pose->room = -1;
    pose->form = gSaveContext.save.playerForm;
    pose->model = MmCoop_ProfileModel();
    Player* player = GET_PLAYER(gPlayState);
    if (player == nullptr) {
        return;
    }
    pose->x = player->actor.world.pos.x;
    pose->y = player->actor.world.pos.y;
    pose->z = player->actor.world.pos.z;
    pose->yaw = player->actor.shape.rot.y;
    pose->pitch = player->actor.shape.rot.x;
    pose->roll = player->actor.shape.rot.z;
    pose->speed = player->actor.speed;
    pose->horseId = MM_COOP_SLOTS;
    if ((player->rideActor != nullptr) && (player->rideActor->id == ACTOR_EN_HORSE)) {
        EnHorse* horse = reinterpret_cast<EnHorse*>(player->rideActor);
        if (horse->type == HORSE_TYPE_2) {
            pose->horseMounted = 1;
            for (int id = 0; id < MM_COOP_SLOTS; id++) {
                if (gHorses[id] == player->rideActor) {
                    pose->horseId = id;
                    break;
                }
            }
            pose->horseAnim = (horse->animIndex >= 0 && horse->animIndex < ENHORSE_ANIM_MAX)
                                  ? horse->animIndex
                                  : ENHORSE_ANIM_IDLE;
            pose->horseFrame = horse->skin.skelAnime.curFrame;
            pose->horseX = horse->actor.world.pos.x;
            pose->horseY = horse->actor.world.pos.y;
            pose->horseZ = horse->actor.world.pos.z;
            pose->horseYaw = horse->actor.shape.rot.y;
            pose->horsePitch = horse->actor.shape.rot.x;
            pose->horseRoll = horse->actor.shape.rot.z;
            pose->horseScaleX = horse->actor.scale.x;
            pose->horseScaleY = horse->actor.scale.y;
            pose->horseScaleZ = horse->actor.scale.z;
            pose->horseYOffset = horse->actor.shape.yOffset;
        }
    }
    pose->scaleX = player->actor.scale.x;
    pose->scaleY = player->actor.scale.y;
    pose->scaleZ = player->actor.scale.z;
    pose->yOffset = player->actor.shape.yOffset;
    pose->modelYOffset = player->unk_AB8;
    pose->movementFlags = player->skelAnime.movementFlags;
    pose->swordSkin = MmCoop_ProfileEquipment(MM_EQUIPMENT_SWORD);
    pose->shieldSkin = MmCoop_ProfileEquipment(MM_EQUIPMENT_SHIELD);
    pose->shieldRaised = player->rightHandType == PLAYER_MODELTYPE_RH_SHIELD;
    pose->shield = player->currentShield;
    pose->heldAction = player->heldItemAction;
    pose->swordHealth = gSaveContext.save.saveInfo.playerData.swordHealth;
    pose->stickLength = player->unk_B0C;
    pose->soundId = player->actor.sfxId;
    if (player->skelAnime.jointTable != nullptr) {
        for (int limb = 0; limb < PLAYER_LIMB_MAX; limb++) {
            pose->joints[limb].x = player->skelAnime.jointTable[limb].x;
            pose->joints[limb].y = player->skelAnime.jointTable[limb].y;
            pose->joints[limb].z = player->skelAnime.jointTable[limb].z;
        }
        pose->jointsValid = 1;
    }
    pose->melee = player->meleeWeaponState;
    pose->attacking = (player->cylinder.base.atFlags & AT_ON) != 0 ? 1 : 0;
    pose->attackRadius = player->cylinder.dim.radius;
    std::strncpy(pose->name, gNick.c_str(), sizeof(pose->name) - 1);
}

void PublishPose() {
    if (!SaveReady() || (!gIsHost && !gWelcome)) {
        return;
    }
    PosePacket packet = {};
    packet.slot = gLocalSlot;
    CapturePose(&packet.pose);
    gLivePose[gLocalSlot] = packet.pose;
    SendPacket(PKT_POSE, packet);

    if (gSyncMode == 2) {
        int bucket = (gSaveContext.save.time >> 9) & (MM_COOP_SCHEDULE - 1);
        gSchedule[gLocalSlot][bucket] = packet.pose;
        gScheduleValid[gLocalSlot][bucket] = 1;
        if (bucket != gLastScheduleBucket) {
            gLastScheduleBucket = bucket;
            SchedulePacket sample = {};
            sample.slot = gLocalSlot;
            sample.bucket = static_cast<uint8_t>(bucket);
            sample.pose = packet.pose;
            SendPacket(PKT_SCHEDULE, sample);
        }
    }
}

void UpdatePuppets() {
    if (!SaveReady()) {
        return;
    }
    if (gPuppetScene != gPlayState->sceneId) {
        gPuppetScene = gPlayState->sceneId;
        for (Actor*& puppet : gPuppets) {
            puppet = nullptr;
        }
    }
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        gMmCoopPoses[slot].active = 0;
        if (slot == gLocalSlot) {
            continue;
        }
        const MmCoopPose* source = nullptr;
        if (gLivePose[slot].active && gLivePose[slot].sceneId == gPlayState->sceneId) {
            source = &gLivePose[slot];
        } else if (gSyncMode == 2) {
            int bucket = (gSaveContext.save.time >> 9) & (MM_COOP_SCHEDULE - 1);
            if (gScheduleValid[slot][bucket] && gSchedule[slot][bucket].sceneId == gPlayState->sceneId) {
                source = &gSchedule[slot][bucket];
            }
        }
        if (source == nullptr) {
            if (gPuppets[slot] != nullptr && gPuppets[slot]->id == ACTOR_EN_MM_COOP) {
                Actor_Kill(gPuppets[slot]);
            }
            gPuppets[slot] = nullptr;
            continue;
        }
        gMmCoopPoses[slot] = *source;
        gMmCoopPoses[slot].active = 1;
        if (gPuppets[slot] == nullptr || gPuppets[slot]->id != ACTOR_EN_MM_COOP) {
            gPuppets[slot] = Actor_Spawn(&gPlayState->actorCtx, gPlayState, ACTOR_EN_MM_COOP, source->x, source->y,
                                         source->z, 0, source->yaw, 0, slot);
            if (gPuppets[slot] != nullptr) {
                NameTag_RegisterForActorWithOptions(gPuppets[slot], source->name,
                                                    {.yOffset = 70, .noZBuffer = true});
            }
        }
    }
}

float BodyRadius(uint8_t form) {
    switch (form) {
        case PLAYER_FORM_FIERCE_DEITY:
            return 26.0f;
        case PLAYER_FORM_GORON:
            return 36.0f;
        case PLAYER_FORM_ZORA:
            return 22.0f;
        case PLAYER_FORM_DEKU:
            return 14.0f;
        default:
            return 18.0f;
    }
}

/* Runs after movement. Overlap with another player is already handled by their solid cylinder.
 * A swing, spin, pound, or roll adds a shove so the person who got hit slides away. */
void PushPlayers() {
    if (!SaveReady() || gPlayState->pauseCtx.state != PAUSE_STATE_OFF || Player_InCsMode(gPlayState)) {
        return;
    }
    Player* player = GET_PLAYER(gPlayState);
    if (player == nullptr) {
        return;
    }
    if ((player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_TALKING | PLAYER_STATE1_800000)) != 0) {
        return;
    }

    float myRadius = BodyRadius(static_cast<uint8_t>(player->transformation));
    for (int slot = 0; slot < MM_COOP_SLOTS; slot++) {
        if (gHitCooldown[slot] > 0) {
            gHitCooldown[slot]--;
        }
        if (slot == gLocalSlot || !gMmCoopPoses[slot].active) {
            continue;
        }
        const MmCoopPose* pose = &gMmCoopPoses[slot];
        float dx = player->actor.world.pos.x - pose->x;
        float dy = player->actor.world.pos.y - pose->y;
        float dz = player->actor.world.pos.z - pose->z;
        if (fabsf(dy) > 80.0f) {
            continue;
        }
        float dist = sqrtf(dx * dx + dz * dz);
        if (dist < 1.0f) {
            dx = Math_SinS(player->actor.shape.rot.y);
            dz = Math_CosS(player->actor.shape.rot.y);
            dist = 1.0f;
        }
        float facing = (dx * Math_SinS(pose->yaw) + dz * Math_CosS(pose->yaw)) / dist;
        bool sword = pose->melee != 0 && dist < (myRadius + (pose->form == PLAYER_FORM_FIERCE_DEITY ? 78.0f : 52.0f)) &&
                     facing > 0.2f;
        bool blast = pose->attacking && pose->attackRadius >= 28 && dist < (myRadius + pose->attackRadius + 8.0f);
        if ((!sword && !blast) || gHitCooldown[slot] > 0) {
            continue;
        }
        float power = 11.0f;
        if (pose->form == PLAYER_FORM_GORON || pose->form == PLAYER_FORM_FIERCE_DEITY) {
            power = 16.0f;
        }
        if (player->transformation == PLAYER_FORM_GORON) {
            power *= 0.6f;
        } else if (player->transformation == PLAYER_FORM_DEKU) {
            power *= 1.4f;
        }
        if (power > player->pushedSpeed) {
            player->pushedSpeed = power;
            player->pushedYaw = Math_Atan2S_XY(dz, dx);
        }
        gHitCooldown[slot] = 16;
    }
}

} // namespace coop

MmCoopPose gMmCoopPoses[MM_COOP_SLOTS];
