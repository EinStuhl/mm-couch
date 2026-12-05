#include "2s2h/ShipInit.hpp"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"

#include <libultraship/bridge/consolevariablebridge.h>

#include <cmath>
#include <cstdint>
#include <unordered_set>
#include <vector>

extern "C" {
#include "z64.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
}

// Sticks and stones live in the world, the same way crates do. They are placed
// once on open ground and stay there, so walking does not fade them in.
// Flowers stay with the grass, in occasional patches.

static constexpr const char* kCvar = "gEnhancements.Graphics.SceneryGrass";
static constexpr const char kStickDL[] = "__OTR__objects/gameplay_keep/gDekuStickDL";
static constexpr float kReach = 1700.0f;
static constexpr float kStep = 240.0f;
static constexpr float kStickCull = 1150.0f;
static constexpr int kRockCap = 64;
static constexpr int kStickCap = 96;

struct Stick {
    float x;
    float y;
    float z;
    s16 yaw;
    s16 roll;
    float scale;
};

enum class Spot { Empty, Wait, Reject, Ok };

static std::unordered_set<uint64_t> sDone;
static std::vector<Stick> sSticks;
static int sRocks = 0;
static s16 sScene = -32768;
static s8 sRoom = -128;
static float sScanX = 0.0f;
static float sScanZ = 0.0f;
static bool sScanned = false;

static bool DressScene(s16 scene) {
    switch (scene) {
        case SCENE_00KEIKOKU:
        case SCENE_F01:
        case SCENE_ROMANYMAE:
        case SCENE_KOEPONARACE:
        case SCENE_24KEMONOMITI:
        case SCENE_21MITURINMAE:
        case SCENE_20SICHITAI2:
        case SCENE_20SICHITAI:
        case SCENE_22DEKUCITY:
        case SCENE_13HUBUKINOMITI:
        case SCENE_10YUKIYAMANOMURA2:
        case SCENE_17SETUGEN2:
        case SCENE_IKANAMAE:
        case SCENE_DEKUTES:
        case SCENE_IKANA:
        case SCENE_BOTI:
        case SCENE_30GYOSON:
        case SCENE_31MISAKI:
        case SCENE_11GORONNOSATO2:
            return true;
        default:
            return false;
    }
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

static uint32_t MixHash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static uint64_t CellKey(int cellX, int cellZ) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ);
}

static bool UnderWater(PlayState* play, float x, float z, float y) {
    WaterBox* box = nullptr;
    f32 surface = 0.0f;
    s32 bgId = 0;
    return WaterBox_GetSurfaceImpl(play, &play->colCtx, x, z, &surface, &box, &bgId) && y < surface - 2.0f;
}

static bool Occupied(PlayState* play, float x, float y, float z) {
    for (int category = 0; category < ACTORCAT_MAX; category++) {
        if (category == ACTORCAT_PLAYER || category == ACTORCAT_ITEMACTION) {
            continue;
        }
        for (Actor* actor = play->actorCtx.actorLists[category].first; actor != nullptr; actor = actor->next) {
            float dx = actor->world.pos.x - x;
            float dy = actor->world.pos.y - y;
            float dz = actor->world.pos.z - z;
            if (dy * dy < (80.0f * 80.0f) && dx * dx + dz * dz < (20.0f * 20.0f)) {
                return true;
            }
        }
    }
    return false;
}

static Spot Inspect(PlayState* play, float x, float z, float feet, float& outY) {
    Vec3f ray;
    ray.x = x;
    ray.y = feet + 160.0f;
    ray.z = z;
    CollisionPoly* poly = nullptr;
    s32 bgId = 0;
    f32 floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &ray);
    if (poly == nullptr || floorY <= BGCHECK_Y_MIN) {
        return Spot::Empty;
    }
    if (poly->normal.y < 26000) {
        return Spot::Reject;
    }
    if (floorY > feet + 48.0f || floorY < feet - 220.0f) {
        return Spot::Wait;
    }
    SurfaceMaterial material = SurfaceType_GetMaterial(&play->colCtx, poly, bgId);
    bool ground = material == SURFACE_MATERIAL_GRASS || material == SURFACE_MATERIAL_TALL_GRASS ||
                  material == SURFACE_MATERIAL_DIRT || material == SURFACE_MATERIAL_DIRT_SHALLOW ||
                  material == SURFACE_MATERIAL_DIRT_SOFT;
    if (!ground || UnderWater(play, x, z, floorY)) {
        return Spot::Reject;
    }
    outY = floorY;
    return Spot::Ok;
}

static bool SpawnRock(PlayState* play, float x, float y, float z) {
    if (sRocks >= kRockCap || play->actorCtx.totalLoadedActors >= 220) {
        return false;
    }
    if (Actor_Spawn(&play->actorCtx, play, ACTOR_EN_ISHI, x, y, z, 0, 0, 0, 0) == nullptr) {
        return false;
    }
    sRocks++;
    return true;
}

static void AddStick(float x, float y, float z, s16 yaw, uint32_t hash) {
    if (static_cast<int>(sSticks.size()) >= kStickCap) {
        return;
    }
    Stick stick;
    stick.x = x;
    stick.y = y + 1.6f;
    stick.z = z;
    stick.yaw = yaw;
    stick.roll = static_cast<s16>((hash & 0x7FFu) - 0x400u);
    stick.scale = 0.008f + ((hash >> 12) & 255u) / 255.0f * 0.006f;
    sSticks.push_back(stick);
}

static void ResetIfRoom(PlayState* play) {
    s8 room = play->roomCtx.curRoom.num;
    if (sScene == play->sceneId && sRoom == room) {
        return;
    }
    sDone.clear();
    sSticks.clear();
    sRocks = 0;
    sScanned = false;
    sScene = play->sceneId;
    sRoom = room;
}

static void PlaceFieldProps() {
    if (!CVarGetInteger(kCvar, 1)) {
        return;
    }
    PlayState* play = gPlayState;
    if (play == nullptr || play->colCtx.colHeader == nullptr || !DressScene(play->sceneId)) {
        return;
    }
    ResetIfRoom(play);
    Player* player = GET_PLAYER(play);
    if (player == nullptr) {
        return;
    }

    float px = player->actor.world.pos.x;
    float pz = player->actor.world.pos.z;
    float movedX = px - sScanX;
    float movedZ = pz - sScanZ;
    if (sScanned && movedX * movedX + movedZ * movedZ < (320.0f * 320.0f)) {
        return;
    }
    if (sRocks >= kRockCap && static_cast<int>(sSticks.size()) >= kStickCap) {
        sScanX = px;
        sScanZ = pz;
        sScanned = true;
        return;
    }

    bool rocks = EnsureObject(play, GAMEPLAY_FIELD_KEEP);
    float feet = player->actor.floorHeight;
    if (feet <= BGCHECK_Y_MIN) {
        feet = player->actor.world.pos.y;
    }

    int minX = static_cast<int>(std::floor((px - kReach) / kStep));
    int maxX = static_cast<int>(std::floor((px + kReach) / kStep));
    int minZ = static_cast<int>(std::floor((pz - kReach) / kStep));
    int maxZ = static_cast<int>(std::floor((pz + kReach) / kStep));

    for (int cellX = minX; cellX <= maxX; cellX++) {
        for (int cellZ = minZ; cellZ <= maxZ; cellZ++) {
            uint64_t key = CellKey(cellX, cellZ);
            if (sDone.find(key) != sDone.end()) {
                continue;
            }
            uint32_t hash = MixHash(static_cast<uint32_t>(cellX) * 374761393u ^
                                    static_cast<uint32_t>(cellZ) * 668265263u ^
                                    static_cast<uint32_t>(play->sceneId) * 1442695041u ^ 0x57A11Eu);
            uint32_t roll = hash % 7u;
            if (roll > 2u) {
                sDone.insert(key);
                continue;
            }

            float jx = ((static_cast<int>(hash & 255u) - 128) / 128.0f) * kStep * 0.32f;
            float jz = ((static_cast<int>((hash >> 8) & 255u) - 128) / 128.0f) * kStep * 0.32f;
            float x = cellX * kStep + jx;
            float z = cellZ * kStep + jz;
            float dx = x - px;
            float dz = z - pz;
            if (dx * dx + dz * dz > (kReach * kReach)) {
                continue;
            }

            float y = 0.0f;
            Spot spot = Inspect(play, x, z, feet, y);
            if (spot == Spot::Wait) {
                continue;
            }
            if (spot != Spot::Ok || Occupied(play, x, y, z)) {
                sDone.insert(key);
                continue;
            }
            if (dx * dx + dz * dz < (80.0f * 80.0f)) {
                sDone.insert(key);
                continue;
            }

            if (roll == 2u) {
                if (static_cast<int>(sSticks.size()) >= kStickCap) {
                    continue;
                }
                float ang = (hash & 4095u) * (6.2831853f / 4096.0f);
                s16 yaw = static_cast<s16>(hash & 0xFFFFu);
                int count = 2 + static_cast<int>((hash >> 6) & 1u);
                for (int i = 0; i < count; i++) {
                    float ox = std::cos(ang + i * 1.4f) * (4.0f + i * 5.0f);
                    float oz = std::sin(ang + i * 1.4f) * (4.0f + i * 5.0f);
                    AddStick(x + ox, y, z + oz, static_cast<s16>(yaw + i * 0x2C00), hash ^ static_cast<uint32_t>(i * 97));
                }
                sDone.insert(key);
                continue;
            }

            if (!rocks || sRocks >= kRockCap || play->actorCtx.totalLoadedActors >= 220) {
                continue;
            }
            if (!SpawnRock(play, x, y, z)) {
                sDone.insert(key);
                continue;
            }
            if (roll == 1u && sRocks < kRockCap && play->actorCtx.totalLoadedActors < 220) {
                float ang = (hash & 4095u) * (6.2831853f / 4096.0f);
                float x2 = x + std::cos(ang) * 26.0f;
                float z2 = z + std::sin(ang) * 26.0f;
                float y2 = 0.0f;
                if (Inspect(play, x2, z2, feet, y2) == Spot::Ok && !Occupied(play, x2, y2, z2)) {
                    SpawnRock(play, x2, y2, z2);
                }
            }
            sDone.insert(key);
        }
    }

    sScanX = px;
    sScanZ = pz;
    sScanned = true;
}

static void DrawSticks(PlayState* play, Player* player) {
    if (sSticks.empty() || play->state.gfxCtx == nullptr) {
        return;
    }

    float px = player->actor.world.pos.x;
    float pz = player->actor.world.pos.z;
    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL25_Opa(play->state.gfxCtx);
    u8 slot = play->objectCtx.mainKeepSlot;
    // A twig is thinner than a sun-shadow texel. Left in the map, it pops in and out as the camera moves.
    gSPSetExtraGeometryMode(POLY_OPA_DISP++, G_EX_NO_SHADOW);

    int index = 0;
    for (const Stick& stick : sSticks) {
        int stickIndex = index++;
        float dx = stick.x - px;
        float dz = stick.z - pz;
        if (dx * dx + dz * dz > (kStickCull * kStickCull)) {
            continue;
        }
        // One record per stick. A shared slot blends a stick into whichever one was drawn in that slot last frame.
        static int sStickInterp;
        FrameInterpolation_RecordOpenChild(&sStickInterp, stickIndex);
        FrameInterpolation_IgnoreActorMtx();
        Matrix_Translate(stick.x, stick.y, stick.z, MTXMODE_NEW);
        Matrix_RotateYS(stick.yaw, MTXMODE_APPLY);
        Matrix_RotateXS(static_cast<s16>(0x4000 + stick.roll / 2), MTXMODE_APPLY);
        Matrix_Scale(stick.scale, stick.scale, stick.scale, MTXMODE_APPLY);
        MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);
        gSPSegment(POLY_OPA_DISP++, 0x06, reinterpret_cast<uintptr_t>(play->objectCtx.slots[slot].segment));
        gSPSegment(POLY_OPA_DISP++, 0x0C, reinterpret_cast<uintptr_t>(gCullBackDList));
        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)kStickDL);
        FrameInterpolation_RecordCloseChild();
    }

    gSPClearExtraGeometryMode(POLY_OPA_DISP++, G_EX_NO_SHADOW);
    CLOSE_DISPS(play->state.gfxCtx);
}

static void OnFieldPropsDraw() {
    if (!CVarGetInteger(kCvar, 1)) {
        return;
    }
    PlayState* play = gPlayState;
    if (play == nullptr || IS_PAUSED(&play->pauseCtx)) {
        return;
    }
    PlaceFieldProps();
    Player* player = GET_PLAYER(play);
    if (player == nullptr) {
        return;
    }
    DrawSticks(play, player);
}

static void OnFieldPropsRoom(s8, s8) {
    PlaceFieldProps();
}

static void RegisterFieldGroundProps() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::AfterRoomSceneCommands>(OnFieldPropsRoom);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>(OnFieldPropsDraw);
}

static RegisterShipInitFunc sFieldGroundProps(RegisterFieldGroundProps);
