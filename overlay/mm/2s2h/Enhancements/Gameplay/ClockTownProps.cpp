#include "2s2h/ShipInit.hpp"
#include "2s2h/GameInteractor/GameInteractor.h"

#include <cmath>

extern "C" {
#include "z64.h"
#include "functions.h"
extern PlayState* gPlayState;
}

// Real crates, pots, and flower pots. Each one sits beside a door or a sign,
// on the open street side, clear of the doorway. Nothing is drawn with the grass.

static bool IsClockTown(s16 scene) {
    return scene == SCENE_TOWN || scene == SCENE_ICHIBA || scene == SCENE_BACKTOWN || scene == SCENE_CLOCKTOWER ||
           scene == SCENE_ALLEY;
}

static bool EnsureObject(PlayState* play, s16 objectId) {
    if (Object_GetSlot(&play->objectCtx, objectId) > OBJECT_SLOT_NONE) {
        return true;
    }
    if (play->objectCtx.numEntries >= 34) {
        return false;
    }
    play->objectCtx.slots[play->objectCtx.numEntries].id = objectId;
    play->objectCtx.numEntries++;
    return Object_GetSlot(&play->objectCtx, objectId) > OBJECT_SLOT_NONE;
}

static bool FloorAt(PlayState* play, float x, float z, float nearY, float& outY) {
    Vec3f ray;
    ray.x = x;
    ray.y = nearY + 140.0f;
    ray.z = z;
    CollisionPoly* poly = nullptr;
    s32 bgId = 0;
    f32 floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &ray);
    if (poly == nullptr || floorY <= BGCHECK_Y_MIN || poly->normal.y < 26000) {
        return false;
    }
    if (std::fabs(floorY - nearY) > 22.0f) {
        return false;
    }
    outY = floorY;
    return true;
}

static bool Crowded(PlayState* play, float x, float y, float z) {
    for (int category = 0; category < ACTORCAT_MAX; category++) {
        if (category == ACTORCAT_PLAYER || category == ACTORCAT_ITEMACTION || category == ACTORCAT_BG) {
            continue;
        }
        for (Actor* actor = play->actorCtx.actorLists[category].first; actor != nullptr; actor = actor->next) {
            float dx = actor->world.pos.x - x;
            float dy = actor->world.pos.y - y;
            float dz = actor->world.pos.z - z;
            if (dy * dy < (70.0f * 70.0f) && dx * dx + dz * dz < (48.0f * 48.0f)) {
                return true;
            }
        }
    }
    return false;
}

static bool NearAnotherDoor(PlayState* play, Actor* self, float x, float z) {
    for (Actor* door = play->actorCtx.actorLists[ACTORCAT_DOOR].first; door != nullptr; door = door->next) {
        if (door == self || door->id != ACTOR_EN_DOOR) {
            continue;
        }
        float dx = door->world.pos.x - x;
        float dz = door->world.pos.z - z;
        if (dx * dx + dz * dz < (88.0f * 88.0f)) {
            return true;
        }
    }
    return false;
}

// +1 is the way the anchor faces, -1 is behind it. The street is the side that
// still has ground a little further out. A building face does not.
static int StreetSign(PlayState* play, Actor* anchor) {
    float yaw = anchor->shape.rot.y * (3.14159265f / 32768.0f);
    float fx = std::sin(yaw);
    float fz = std::cos(yaw);
    float unused = 0.0f;
    bool front = FloorAt(play, anchor->world.pos.x + fx * 150.0f, anchor->world.pos.z + fz * 150.0f,
                         anchor->world.pos.y, unused);
    bool back = FloorAt(play, anchor->world.pos.x - fx * 150.0f, anchor->world.pos.z - fz * 150.0f,
                        anchor->world.pos.y, unused);
    if (front == back) {
        bool frontFar = FloorAt(play, anchor->world.pos.x + fx * 240.0f, anchor->world.pos.z + fz * 240.0f,
                                anchor->world.pos.y, unused);
        bool backFar = FloorAt(play, anchor->world.pos.x - fx * 240.0f, anchor->world.pos.z - fz * 240.0f,
                               anchor->world.pos.y, unused);
        if (frontFar && !backFar) {
            return 1;
        }
        if (backFar && !frontFar) {
            return -1;
        }
        return front ? 1 : 0;
    }
    return front ? 1 : -1;
}

static void SpawnBeside(PlayState* play, Actor* anchor, float along, int kind, bool crate, bool pot, bool flower,
                        int& placed) {
    if (placed >= 6) {
        return;
    }
    int street = StreetSign(play, anchor);
    if (street == 0) {
        return;
    }

    float yaw = anchor->shape.rot.y * (3.14159265f / 32768.0f);
    float fx = std::sin(yaw) * static_cast<float>(street);
    float fz = std::cos(yaw) * static_cast<float>(street);
    float rx = std::cos(yaw);
    float rz = -std::sin(yaw);
    float sides[2] = { along, -along };

    for (float side : sides) {
        float x = anchor->world.pos.x + fx * 30.0f + rx * side;
        float z = anchor->world.pos.z + fz * 30.0f + rz * side;
        float y = 0.0f;
        if (!FloorAt(play, x, z, anchor->world.pos.y, y)) {
            continue;
        }
        if (Crowded(play, x, y, z) || NearAnotherDoor(play, anchor, x, z)) {
            continue;
        }
        Player* player = GET_PLAYER(play);
        if (player != nullptr) {
            float dx = player->actor.world.pos.x - x;
            float dz = player->actor.world.pos.z - z;
            if (dx * dx + dz * dz < (90.0f * 90.0f)) {
                continue;
            }
        }

        s16 actorId = ACTOR_OBJ_KIBAKO;
        s32 params = 0x8000;
        if (kind == 1 && pot) {
            actorId = ACTOR_OBJ_TSUBO;
            params = 0x100;
        } else if (kind == 2 && flower) {
            actorId = ACTOR_OBJ_FLOWERPOT;
            params = 0;
        } else if (!crate) {
            if (pot) {
                actorId = ACTOR_OBJ_TSUBO;
                params = 0x100;
            } else if (flower) {
                actorId = ACTOR_OBJ_FLOWERPOT;
                params = 0;
            } else {
                return;
            }
        }

        s16 face = anchor->shape.rot.y;
        if (street < 0) {
            face = static_cast<s16>(face + 0x8000);
        }
        if (Actor_Spawn(&play->actorCtx, play, actorId, x, y, z, 0, face, 0, params) != nullptr) {
            placed++;
        }
        return;
    }
}

// A standing brazier, already lit, with no switch.
static constexpr s32 kLitTorch = 0x287F;

struct TorchSpot {
    float x;
    float y;
    float z;
};

struct TorchPlan {
    s16 scene;
    int target;
    float gap;
};

// West is one row of shop doors, so torches go in the street, far apart.
// North keeps two on the south path. South's plaza only has a couple of
// doors, so the rest of its lights come from the open ground.
static TorchPlan PlanFor(s16 scene) {
    switch (scene) {
        case SCENE_ICHIBA:
            return { SCENE_ICHIBA, 2, 880.0f };
        case SCENE_TOWN:
            return { SCENE_TOWN, 3, 500.0f };
        case SCENE_BACKTOWN:
            return { SCENE_BACKTOWN, 2, 380.0f };
        case SCENE_CLOCKTOWER:
            return { SCENE_CLOCKTOWER, 5, 340.0f };
        case SCENE_ALLEY:
            return { SCENE_ALLEY, 2, 300.0f };
        default:
            return { scene, 0, 400.0f };
    }
}

// Same test the half-day actor pass uses. Exactly 6:00 and exactly 18:00 are still day.
static bool TownNight() {
    return (CURRENT_TIME < CLOCK_TIME(6, 0)) || (CURRENT_TIME > CLOCK_TIME(18, 0));
}

// North's far edge is the grass, and the cave mouth is in that same north wall.
// A torch just east of that mouth is the one beside the cave.
static bool NorthTooFar(float x, float z) {
    if (z < -2100.0f) {
        return true;
    }
    if (x < -1100.0f || x > 620.0f) {
        return true;
    }
    return false;
}

static bool TooClose(const TorchSpot* spots, int count, float x, float z, float gap) {
    float gap2 = gap * gap;
    for (int i = 0; i < count; i++) {
        float dx = spots[i].x - x;
        float dz = spots[i].z - z;
        if (dx * dx + dz * dz < gap2) {
            return true;
        }
    }
    return false;
}

static bool GroundAt(PlayState* play, float x, float z, float streetY, float& outY) {
    Vec3f ray;
    ray.x = x;
    ray.y = streetY + 400.0f;
    ray.z = z;
    CollisionPoly* poly = nullptr;
    s32 bgId = 0;
    f32 floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &ray);
    if (poly == nullptr || floorY <= BGCHECK_Y_MIN || poly->normal.y < 20000) {
        return false;
    }
    if (std::fabs(floorY - streetY) > 140.0f) {
        return false;
    }
    f32 waterY = 0.0f;
    WaterBox* box = nullptr;
    if (WaterBox_GetSurface1_2(play, &play->colCtx, x, z, &waterY, &box) && waterY > floorY - 30.0f) {
        return false;
    }
    outY = floorY;
    return true;
}

// The brazier is a solid stand. A spot in a wall still has floor under it, so
// also require open floor a step out and no wall inside that step.
static bool Embedded(PlayState* play, float x, float y, float z) {
    float unused = 0.0f;
    int open = 0;
    const float ring = 32.0f;
    for (int i = 0; i < 8; i++) {
        float ang = i * (3.14159265f / 4.0f);
        if (GroundAt(play, x + std::cos(ang) * ring, z + std::sin(ang) * ring, y, unused)) {
            open++;
        }
    }
    if (open < 6) {
        return true;
    }

    Vec3f from;
    from.x = x;
    from.y = y + 28.0f;
    from.z = z;
    const float reach = 44.0f;
    const float dirX[4] = { reach, -reach, 0.0f, 0.0f };
    const float dirZ[4] = { 0.0f, 0.0f, reach, -reach };
    for (int i = 0; i < 4; i++) {
        Vec3f to;
        to.x = x + dirX[i];
        to.y = from.y;
        to.z = z + dirZ[i];
        Vec3f hit;
        CollisionPoly* poly = nullptr;
        s32 bgId = 0;
        if (!BgCheck_EntityLineTest1(&play->colCtx, &from, &to, &hit, &poly, true, false, false, true, &bgId)) {
            continue;
        }
        float dx = hit.x - x;
        float dz = hit.z - z;
        if (dx * dx + dz * dz < (reach * reach)) {
            return true;
        }
    }
    return false;
}

// 4 means open ground. 3 means one side is a wall. Fewer than that is a corner.
static int OpenSides(PlayState* play, float x, float z, float streetY) {
    float unused = 0.0f;
    int open = 0;
    const float step = 120.0f;
    const float sampleX[4] = { step, -step, 0.0f, 0.0f };
    const float sampleZ[4] = { 0.0f, 0.0f, step, -step };
    for (int i = 0; i < 4; i++) {
        if (GroundAt(play, x + sampleX[i], z + sampleZ[i], streetY, unused)) {
            open++;
        }
    }
    return open;
}

static bool NearDoor(PlayState* play, float x, float z, float reach) {
    float reach2 = reach * reach;
    for (Actor* door = play->actorCtx.actorLists[ACTORCAT_DOOR].first; door != nullptr; door = door->next) {
        if (door->id != ACTOR_EN_DOOR) {
            continue;
        }
        float dx = door->world.pos.x - x;
        float dz = door->world.pos.z - z;
        if (dx * dx + dz * dz < reach2) {
            return true;
        }
    }
    return false;
}

static bool SpawnTorch(PlayState* play, float x, float y, float z, s16 yaw, TorchSpot* spots, int& nspots,
                       int& placed, int target) {
    if (placed >= target || nspots >= 12 || play->actorCtx.totalLoadedActors >= 220) {
        return false;
    }
    if (Embedded(play, x, y, z) || Crowded(play, x, y, z)) {
        return false;
    }
    Player* player = GET_PLAYER(play);
    if (player != nullptr) {
        float dx = player->actor.world.pos.x - x;
        float dz = player->actor.world.pos.z - z;
        if (dx * dx + dz * dz < (120.0f * 120.0f)) {
            return false;
        }
    }
    if (Actor_SpawnAsChildAndCutscene(&play->actorCtx, play, ACTOR_OBJ_SYOKUDAI, x, y, z, 0, yaw, 0, kLitTorch,
                                      CS_ID_NONE, HALFDAYBIT_NIGHTS, nullptr) == nullptr) {
        return false;
    }
    spots[nspots].x = x;
    spots[nspots].y = y;
    spots[nspots].z = z;
    nspots++;
    placed++;
    return true;
}

static void PlaceTorchBy(PlayState* play, Actor* anchor, float along, TorchSpot* spots, int& nspots,
                         int& placed, int target, float gap) {
    if (placed >= target) {
        return;
    }
    int street = StreetSign(play, anchor);
    if (street == 0) {
        return;
    }
    float yaw = anchor->shape.rot.y * (3.14159265f / 32768.0f);
    float fx = std::sin(yaw) * static_cast<float>(street);
    float fz = std::cos(yaw) * static_cast<float>(street);
    float rx = std::cos(yaw);
    float rz = -std::sin(yaw);
    float sides[2] = { -along, along + 40.0f };
    s16 face = anchor->shape.rot.y;
    if (street < 0) {
        face = static_cast<s16>(face + 0x8000);
    }
    for (float side : sides) {
        float x = anchor->world.pos.x + fx * 72.0f + rx * side;
        float z = anchor->world.pos.z + fz * 72.0f + rz * side;
        float y = 0.0f;
        if (play->sceneId == SCENE_BACKTOWN && NorthTooFar(x, z)) {
            continue;
        }
        if (TooClose(spots, nspots, x, z, gap) || !FloorAt(play, x, z, anchor->world.pos.y, y)) {
            continue;
        }
        if (SpawnTorch(play, x, y, z, face, spots, nspots, placed, target)) {
            return;
        }
    }
}

static void FillOpenGround(PlayState* play, float streetY, TorchSpot* spots, int& nspots, int& placed,
                           int target, float gap, int wantOpen) {
    CollisionHeader* col = play->colCtx.colHeader;
    if (col == nullptr || placed >= target) {
        return;
    }
    struct Cand {
        float x;
        float y;
        float z;
    };
    Cand cand[96];
    int found = 0;
    float minX = col->minBounds.x + 160.0f;
    float maxX = col->maxBounds.x - 160.0f;
    float minZ = col->minBounds.z + 160.0f;
    float maxZ = col->maxBounds.z - 160.0f;
    for (float x = minX; x <= maxX && found < 96; x += 240.0f) {
        for (float z = minZ; z <= maxZ && found < 96; z += 240.0f) {
            float y = 0.0f;
            if (!GroundAt(play, x, z, streetY, y)) {
                continue;
            }
            if (OpenSides(play, x, z, streetY) != wantOpen) {
                continue;
            }
            if (play->sceneId == SCENE_BACKTOWN && NorthTooFar(x, z)) {
                continue;
            }
            if (Embedded(play, x, y, z) || NearDoor(play, x, z, 90.0f) || TooClose(spots, nspots, x, z, gap)) {
                continue;
            }
            cand[found].x = x;
            cand[found].y = y;
            cand[found].z = z;
            found++;
        }
    }

    Player* player = GET_PLAYER(play);
    while (placed < target && found > 0) {
        int best = -1;
        float bestScore = -1.0e9f;
        for (int i = 0; i < found; i++) {
            if (TooClose(spots, nspots, cand[i].x, cand[i].z, gap)) {
                continue;
            }
            float score;
            if (placed == 0 && player != nullptr) {
                float dx = cand[i].x - player->actor.world.pos.x;
                float dz = cand[i].z - player->actor.world.pos.z;
                float dist = std::sqrt(dx * dx + dz * dz);
                if (dist < 180.0f) {
                    continue;
                }
                score = -dist;
            } else {
                score = 1.0e9f;
                for (int s = 0; s < nspots; s++) {
                    float dx = cand[i].x - spots[s].x;
                    float dz = cand[i].z - spots[s].z;
                    float dist = std::sqrt(dx * dx + dz * dz);
                    if (dist < score) {
                        score = dist;
                    }
                }
                if (placed == 0) {
                    score = 0.0f;
                }
            }
            if (score > bestScore) {
                bestScore = score;
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        if (!SpawnTorch(play, cand[best].x, cand[best].y, cand[best].z, 0, spots, nspots, placed, target)) {
            cand[best] = cand[found - 1];
            found--;
            continue;
        }
    }
}

static void PlaceClockTownTorches(PlayState* play) {
    if (!TownNight()) {
        return;
    }
    TorchPlan plan = PlanFor(play->sceneId);
    if (plan.target <= 0 || !EnsureObject(play, OBJECT_SYOKUDAI)) {
        return;
    }

    TorchSpot spots[12];
    int nspots = 0;
    int placed = 0;
    for (Actor* torch = play->actorCtx.actorLists[ACTORCAT_PROP].first; torch != nullptr && nspots < 12;
         torch = torch->next) {
        if (torch->id != ACTOR_OBJ_SYOKUDAI) {
            continue;
        }
        spots[nspots].x = torch->world.pos.x;
        spots[nspots].y = torch->world.pos.y;
        spots[nspots].z = torch->world.pos.z;
        nspots++;
        if (torch->params == kLitTorch) {
            placed++;
        }
    }
    if (placed >= plan.target) {
        return;
    }

    // West's doors are one shopfront. A torch per door stacks them along that wall.
    if (play->sceneId != SCENE_ICHIBA) {
        for (Actor* door = play->actorCtx.actorLists[ACTORCAT_DOOR].first; door != nullptr && placed < plan.target;
             door = door->next) {
            if (door->id != ACTOR_EN_DOOR) {
                continue;
            }
            PlaceTorchBy(play, door, 70.0f, spots, nspots, placed, plan.target, plan.gap);
        }
    }

    float streetY = 0.0f;
    Player* player = GET_PLAYER(play);
    if (player != nullptr) {
        streetY = player->actor.world.pos.y;
    }
    // West wants the open street. The other districts take a wall first, then the street.
    if (play->sceneId == SCENE_ICHIBA) {
        FillOpenGround(play, streetY, spots, nspots, placed, plan.target, plan.gap, 4);
        FillOpenGround(play, streetY, spots, nspots, placed, plan.target, plan.gap, 3);
    } else {
        FillOpenGround(play, streetY, spots, nspots, placed, plan.target, plan.gap, 3);
        FillOpenGround(play, streetY, spots, nspots, placed, plan.target, plan.gap, 4);
    }
}

static void PlaceClockTownProps(s8, s8) {
    PlayState* play = gPlayState;
    if (play == nullptr || !IsClockTown(play->sceneId) || play->colCtx.colHeader == nullptr) {
        return;
    }

    bool crate = EnsureObject(play, OBJECT_KIBAKO);
    bool pot = EnsureObject(play, OBJECT_TSUBO);
    bool flower = EnsureObject(play, OBJECT_FLOWERPOT);
    if (!crate && !pot && !flower) {
        return;
    }

    int placed = 0;
    int kind = play->sceneId == SCENE_ALLEY ? 1 : 0;
    for (Actor* door = play->actorCtx.actorLists[ACTORCAT_DOOR].first; door != nullptr && placed < 4;
         door = door->next) {
        if (door->id != ACTOR_EN_DOOR) {
            continue;
        }
        SpawnBeside(play, door, 78.0f, kind % 3, crate, pot, flower, placed);
        kind++;
    }

    for (Actor* sign = play->actorCtx.actorLists[ACTORCAT_PROP].first; sign != nullptr && placed < 6;
         sign = sign->next) {
        if (sign->id != ACTOR_EN_KANBAN) {
            continue;
        }
        SpawnBeside(play, sign, 46.0f, 2, false, pot, flower, placed);
    }

    PlaceClockTownTorches(play);
}

extern "C" void ClockTown_PlaceNightTorches(PlayState* play) {
    if (play == nullptr || !IsClockTown(play->sceneId) || play->colCtx.colHeader == nullptr) {
        return;
    }
    PlaceClockTownTorches(play);
}

static void RegisterClockTownProps() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::AfterRoomSceneCommands>(PlaceClockTownProps);
}

static RegisterShipInitFunc sClockTownProps(RegisterClockTownProps);
