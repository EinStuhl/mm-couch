#include "2s2h/Multiplayer/CoopInternal.h"

namespace coop {

void AcceptHorseClaim(const HorseClaimPacket& claim) {
    if (!gIsHost || claim.id >= MM_COOP_SLOTS || claim.claimant >= MM_COOP_SLOTS || !gHorseValid[claim.id]) {
        return;
    }
    bool grant = !gHorseStates[claim.id].mounted && gHorseStates[claim.id].rideable &&
                 gHorseStates[claim.id].scene == claim.scene;
    if (grant) {
        gHorseStates[claim.id].owner = claim.claimant;
        gHorseStates[claim.id].mounted = 1;
        HorseOwnerPacket owner = {claim.id, claim.claimant, claim.scene};
        SendPacket(PKT_HORSE_OWNER, owner);
    }
    SendPacket(PKT_HORSE, gHorseStates[claim.id]);
}

void AcceptHorseState(const HorsePacket& state) {
    if (state.id >= MM_COOP_SLOTS || state.owner >= MM_COOP_SLOTS || state.anim >= ENHORSE_ANIM_MAX) {
        return;
    }
    if (gIsHost && gHorseValid[state.id] && gHorseStates[state.id].owner != state.owner) {
        return;
    }
    if (gIsHost && !gHorseValid[state.id] && state.id != state.owner) {
        return;
    }
    gHorseStates[state.id] = state;
    gHorseValid[state.id] = true;
    if (gPendingHorseId == state.id && state.owner != gLocalSlot) {
        gPendingHorseId = -1;
    }
    if (gIsHost) {
        SendPacket(PKT_HORSE, state);
    }
}

bool RequestHorseMount(Actor* horse, int mountSide) {
    if (!SaveReady() || horse == nullptr) {
        return true;
    }
    for (int id = 0; id < MM_COOP_SLOTS; id++) {
        if (gHorses[id] != horse) {
            continue;
        }
        if (!gHorseValid[id]) {
            return true;
        }
        if (gHorseStates[id].mounted || !gHorseStates[id].rideable) {
            return false;
        }
        if (gPendingHorseId == id) {
            return false;
        }
        HorseClaimPacket claim = {static_cast<uint8_t>(id), gLocalSlot, gPlayState->sceneId};
        if (gIsHost) {
            AcceptHorseClaim(claim);
            return gHorseStates[id].owner == gLocalSlot;
        }
        gPendingHorseId = id;
        gPendingMountSide = mountSide;
        gPendingHorseFrame = gCoopFrame;
        SendPacket(PKT_HORSE_CLAIM, claim);
        return false;
    }
    return true;
}

bool HorseActorIsLive(Actor* candidate) {
    if (candidate == nullptr || gPlayState == nullptr) {
        return false;
    }
    for (Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_BG].first; actor != nullptr; actor = actor->next) {
        if (actor == candidate) {
            return actor->id == ACTOR_EN_HORSE && actor->update != nullptr;
        }
    }
    return false;
}

void UpdateSharedHorses() {
    if (!SaveReady() || (!gIsHost && !gWelcome)) {
        return;
    }
    if (gHorseScene != gPlayState->sceneId) {
        gHorseScene = gPlayState->sceneId;
        std::memset(gHorses, 0, sizeof(gHorses));
        gPendingHorseId = -1;
        gTransitionHorseId = gLastRiddenHorseId;
        Player* rider = GET_PLAYER(gPlayState);
        if (gTransitionHorseId >= 0 && gTransitionHorseId < MM_COOP_SLOTS && rider != nullptr &&
            rider->rideActor != nullptr && rider->rideActor->id == ACTOR_EN_HORSE) {
            gHorses[gTransitionHorseId] = rider->rideActor;
        }
    }
    for (Actor*& horse : gHorses) {
        if (!HorseActorIsLive(horse)) {
            horse = nullptr;
        }
    }

    if (gTransitionHorseId >= 0 && gHorses[gTransitionHorseId] != nullptr) {
        gTransitionHorseId = -1;
    }
    int localHorseId = gTransitionHorseId >= 0 ? gTransitionHorseId : gLocalSlot;
    if (gHorses[localHorseId] == nullptr) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_BG].first; actor != nullptr; actor = actor->next) {
            if (actor->id != ACTOR_EN_HORSE || actor->update == nullptr ||
                reinterpret_cast<EnHorse*>(actor)->type != HORSE_TYPE_2 ||
                reinterpret_cast<EnHorse*>(actor)->action == ENHORSE_ACTION_INACTIVE) {
                continue;
            }
            bool mapped = false;
            for (Actor* horse : gHorses) {
                mapped |= horse == actor;
            }
            if (!mapped) {
                gHorses[localHorseId] = actor;
                gTransitionHorseId = -1;
                break;
            }
        }
    }

    Player* player = GET_PLAYER(gPlayState);
    gLastRiddenHorseId = -1;
    if (player != nullptr && player->rideActor != nullptr) {
        for (int id = 0; id < MM_COOP_SLOTS; id++) {
            if (gHorses[id] == player->rideActor) {
                gLastRiddenHorseId = id;
                break;
            }
        }
    }
    for (int id = 0; id < MM_COOP_SLOTS; id++) {
        if (!gHorseValid[id]) {
            continue;
        }
        const HorsePacket& state = gHorseStates[id];
        if (state.scene != gPlayState->sceneId) {
            if (state.owner != gLocalSlot && gHorses[id] != nullptr &&
                (player == nullptr || player->rideActor != gHorses[id])) {
                Actor_Kill(gHorses[id]);
                gHorses[id] = nullptr;
            }
            continue;
        }
        if (gHorses[id] == nullptr) {
            gHorses[id] = Actor_Spawn(&gPlayState->actorCtx, gPlayState, ACTOR_EN_HORSE,
                                      state.x, state.y, state.z, state.pitch, state.yaw, state.roll,
                                      ENHORSE_PARAMS(ENHORSE_PARAM_4000, ENHORSE_1));
        }
        Actor* actor = gHorses[id];
        if (actor == nullptr || state.owner == gLocalSlot || (player != nullptr && player->rideActor == actor)) {
            continue;
        }
        EnHorse* horse = reinterpret_cast<EnHorse*>(actor);
        actor->world.pos = {state.x, state.y, state.z};
        actor->prevPos = actor->world.pos;
        actor->shape.rot.x = state.pitch;
        actor->shape.rot.y = state.yaw;
        actor->shape.rot.z = state.roll;
        actor->world.rot.y = state.yaw;
        actor->speed = 0.0f;
        if (horse->skin.skeletonHeader != nullptr) {
            if (horse->animIndex != state.anim) {
                Animation_Change(&horse->skin.skelAnime, gHorseAnimations[state.anim], 0.0f, state.frame,
                                 Animation_GetLastFrame(gHorseAnimations[state.anim]), ANIMMODE_LOOP, 0.0f);
                horse->animIndex = state.anim;
            }
            horse->skin.skelAnime.curFrame = state.frame;
            horse->skin.skelAnime.playSpeed = 0.0f;
            SkelAnime_Update(&horse->skin.skelAnime);
        }
        if (state.mounted || !state.rideable) {
            horse->stateFlags |= ENHORSE_UNRIDEABLE;
        } else {
            horse->stateFlags &= ~ENHORSE_UNRIDEABLE;
        }
    }

    for (int id = 0; id < MM_COOP_SLOTS; id++) {
        Actor* actor = gHorses[id];
        if (actor == nullptr || (gHorseValid[id] && gHorseStates[id].owner != gLocalSlot)) {
            continue;
        }
        EnHorse* horse = reinterpret_cast<EnHorse*>(actor);
        if (horse->type != HORSE_TYPE_2) {
            continue;
        }
        HorsePacket state = {};
        state.id = id;
        state.owner = gLocalSlot;
        state.mounted = player != nullptr && player->rideActor == actor;
        state.rideable = !(horse->stateFlags & ENHORSE_UNRIDEABLE) && horse->action != ENHORSE_ACTION_INACTIVE;
        state.scene = gPlayState->sceneId;
        state.anim = (horse->animIndex >= 0 && horse->animIndex < ENHORSE_ANIM_MAX) ? horse->animIndex : 0;
        state.frame = horse->skin.skelAnime.curFrame;
        state.x = actor->world.pos.x;
        state.y = actor->world.pos.y;
        state.z = actor->world.pos.z;
        state.yaw = actor->shape.rot.y;
        state.pitch = actor->shape.rot.x;
        state.roll = actor->shape.rot.z;
        gHorseStates[id] = state;
        gHorseValid[id] = true;
        SendPacket(PKT_HORSE, state);
    }
}

} // namespace coop
