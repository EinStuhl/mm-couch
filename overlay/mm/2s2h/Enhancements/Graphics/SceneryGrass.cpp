#include "2s2h/ShipInit.hpp"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"

#include <libultraship/bridge/consolevariablebridge.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

extern "C" {
#include "z64.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
extern Mtx gIdentityMtx;
}

// Short scenery grass. Where it grows, and what color it is, is a map that was
// baked before the game runs. The clumps are built once from that map and kept.
// Drawing submits those lists. Sunlight tints them, so dusk does not rebuild them.
static constexpr float kRadius = 860.0f;
static constexpr float kFadeNear = 700.0f;
static constexpr float kFadeFar = 860.0f;
static constexpr float kAboveFeet = 36.0f;
static constexpr float kBelowFeet = 140.0f;
static constexpr const char* kCvar = "gEnhancements.Graphics.SceneryGrass";

// One row per area. Change a single line to thicken or quiet that place.
// Field is the default for anywhere not listed.
enum class GrassKind : uint8_t { None, Field, Meadow, Lawn, Scrub };

struct GrassTune {
    float spacing;
    int maxTufts;
    bool paintDirt;
};

struct GrassArea {
    s16 scene;
    GrassKind kind;
    const char* name;
};

static GrassTune TuneOf(GrassKind kind) {
    switch (kind) {
        case GrassKind::Meadow:
            return { 14.0f, 6000, true };
        case GrassKind::Lawn:
            return { 12.0f, 2800, true };
        case GrassKind::Field:
            return { 18.0f, 4200, true };
        case GrassKind::Scrub:
            return { 30.0f, 1100, false };
        default:
            return { 26.0f, 0, false };
    }
}

static const GrassArea kGrassAreas[] = {
    { SCENE_00KEIKOKU, GrassKind::Meadow, "Termina Field" },
    { SCENE_F01, GrassKind::Meadow, "Romani Ranch" },
    { SCENE_ROMANYMAE, GrassKind::Meadow, "Milk Road" },
    { SCENE_KOEPONARACE, GrassKind::Meadow, "Gorman Track" },
    { SCENE_24KEMONOMITI, GrassKind::Meadow, "Road to Southern Swamp" },
    { SCENE_21MITURINMAE, GrassKind::Meadow, "Woodfall" },
    { SCENE_20SICHITAI2, GrassKind::Field, "Southern Swamp (Clear)" },
    { SCENE_20SICHITAI, GrassKind::Field, "Southern Swamp (poison)" },
    { SCENE_22DEKUCITY, GrassKind::Field, "Deku Palace" },
    { SCENE_13HUBUKINOMITI, GrassKind::Field, "Path to Mountain Village" },
    { SCENE_10YUKIYAMANOMURA2, GrassKind::Field, "Mountain Village (spring)" },
    { SCENE_17SETUGEN2, GrassKind::Field, "Path to Goron Village (spring)" },
    { SCENE_IKANAMAE, GrassKind::Field, "Road to Ikana" },
    { SCENE_TOWN, GrassKind::Lawn, "East Clock Town" },
    { SCENE_ICHIBA, GrassKind::None, "West Clock Town" },
    { SCENE_BACKTOWN, GrassKind::Lawn, "North Clock Town" },
    { SCENE_CLOCKTOWER, GrassKind::Lawn, "South Clock Town" },
    { SCENE_ALLEY, GrassKind::Lawn, "Laundry Pool" },
    { SCENE_DEKUTES, GrassKind::Scrub, "Deku Scrub Playground" },
    { SCENE_IKANA, GrassKind::Scrub, "Ikana Canyon" },
    { SCENE_BOTI, GrassKind::Scrub, "Ikana Graveyard" },
    { SCENE_30GYOSON, GrassKind::Scrub, "Great Bay Coast" },
    { SCENE_31MISAKI, GrassKind::Scrub, "Zora Cape" },
    { SCENE_11GORONNOSATO2, GrassKind::Scrub, "Goron Village (spring)" },
    { SCENE_MITURIN, GrassKind::Scrub, "Woodfall Temple" },
    { SCENE_10YUKIYAMANOMURA, GrassKind::None, "Mountain Village (winter)" },
    { SCENE_11GORONNOSATO, GrassKind::None, "Goron Village (winter)" },
    { SCENE_14YUKIDAMANOMITI, GrassKind::None, "Path to Snowhead" },
    { SCENE_17SETUGEN, GrassKind::None, "Path to Goron Village (winter)" },
    { SCENE_GORONRACE, GrassKind::None, "Goron Racetrack" },
};

static GrassKind KindForScene(s16 scene) {
    for (const GrassArea& area : kGrassAreas) {
        if (area.scene == scene) {
            return area.kind;
        }
    }
    return GrassKind::Field;
}

struct Tuft {
    float x;
    float y;
    float z;
    float yaw;
    float height;
    float width;
    float phase;
    int cellX;
    int cellZ;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t lightRef;
    uint8_t pendingR;
    uint8_t pendingG;
    uint8_t pendingB;
    uint8_t agree;
    uint8_t material;
    bool hasColor;
    bool hidden;
    float appear;
};


enum class PropShape : uint8_t { Pebble, Rock, Stick, Twigs, Flower, Blooms };

struct Prop {
    float x;
    float y;
    float z;
    float yaw;
    float size;
    float dist2;
    PropShape shape;
    uint8_t hue;
    uint32_t salt;
};

static std::vector<Tuft> sTufts;
static std::vector<Prop> sDrawnProps;
static std::vector<Vtx> sVerts;
static std::vector<Gfx> sDl;
static int sTuftStamp = 0;
static int sMeshStamp = -1;
static int sMeshFrame = -1000;
static bool sDlClosed = false;
static Mtx sOriginMtx;

static uint32_t MixHash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}


// One cell of the prebaked grass map. The file is written before the game runs.
static constexpr uint8_t kMapNone = 0;
static constexpr uint8_t kMapLawn = 1;

struct MapCell {
    int16_t floorY = 0;
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t material = 0xFF;
    uint8_t kind = kMapNone;
    bool hasFloor = false;
};

static std::vector<MapCell> sMap;
static int sMapX0 = 0;
static int sMapZ0 = 0;
static int sMapW = 0;
static int sMapH = 0;
static float sMapCell = 48.0f;
static s16 sMapScene = -32768;
static bool sMapReady = false;

struct GrassChunk {
    std::vector<Vtx> verts;
    std::vector<Gfx> dl;
};

static std::vector<GrassChunk> sChunks;
static s16 sChunkScene = -32768;


static bool LoadGrassMap(s16 scene) {
    if (sMapReady && sMapScene == scene) {
        return true;
    }

    sMap.clear();
    sMapW = 0;
    sMapH = 0;
    sMapReady = false;
    sMapScene = scene;
    sChunks.clear();
    sChunkScene = -32768;

    std::string fileName = "scene_" + std::to_string(scene) + ".bin";
    std::string beside;
    char exe[4096];
    ssize_t exeLen = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (exeLen > 0) {
        exe[exeLen] = '\0';
        beside = exe;
        size_t slash = beside.find_last_of('/');
        if (slash != std::string::npos) {
            beside.resize(slash);
        }
        beside += "/grassmaps/" + fileName;
    }
    std::string fromEnv;
    const char* envDir = std::getenv("MM_GRASS_DIR");
    if (envDir != nullptr && envDir[0] != '\0') {
        fromEnv = std::string(envDir) + "/" + fileName;
    }

    FILE* file = nullptr;
    if (!fromEnv.empty()) {
        file = std::fopen(fromEnv.c_str(), "rb");
    }
    if (file == nullptr && !beside.empty()) {
        file = std::fopen(beside.c_str(), "rb");
    }
    if (file == nullptr) {
        return false;
    }

    char magic[4];
    int32_t cell = 0;
    int32_t originX = 0;
    int32_t originZ = 0;
    int32_t width = 0;
    int32_t height = 0;
    bool headerOk = std::fread(magic, 1, 4, file) == 4 && std::memcmp(magic, "GRS1", 4) == 0 &&
                    std::fread(&cell, sizeof(cell), 1, file) == 1 &&
                    std::fread(&originX, sizeof(originX), 1, file) == 1 &&
                    std::fread(&originZ, sizeof(originZ), 1, file) == 1 &&
                    std::fread(&width, sizeof(width), 1, file) == 1 &&
                    std::fread(&height, sizeof(height), 1, file) == 1 && cell > 0 && width > 0 && height > 0 &&
                    width <= 800 && height <= 800;
    if (!headerOk) {
        std::fclose(file);
        return false;
    }

    sMap.resize(static_cast<size_t>(width) * static_cast<size_t>(height));
    for (MapCell& out : sMap) {
        int16_t floorY = 0;
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
        uint8_t kind = 0;
        if (std::fread(&floorY, sizeof(floorY), 1, file) != 1 || std::fread(&r, 1, 1, file) != 1 ||
            std::fread(&g, 1, 1, file) != 1 || std::fread(&b, 1, 1, file) != 1 ||
            std::fread(&kind, 1, 1, file) != 1) {
            sMap.clear();
            std::fclose(file);
            return false;
        }
        out.floorY = floorY;
        out.r = r;
        out.g = g;
        out.b = b;
        out.kind = (kind == 1 || kind == 2) ? kMapLawn : kMapNone;
        out.material = kind == 2 ? SURFACE_MATERIAL_TALL_GRASS : SURFACE_MATERIAL_GRASS;
        out.hasFloor = kind != 0;
    }
    std::fclose(file);

    sMapCell = static_cast<float>(cell);
    sMapX0 = originX;
    sMapZ0 = originZ;
    sMapW = width;
    sMapH = height;
    sMapReady = true;
    return true;
}

static void ShapeTuft(Tuft& tuft, uint32_t hash) {
    tuft.yaw = (hash & 4095u) * (6.2831853f / 4096.0f);
    // Short, and uneven. Individual blades scale this again while drawing.
    tuft.height = 5.0f + ((hash >> 12) & 15u) * 0.35f;
    tuft.width = 1.4f + ((hash >> 18) & 7u) * 0.12f;
    tuft.phase = (hash & 1023u) * 0.017f;
}

// Read the baked map. A lawn cell always grows the same tufts. Nothing here
// tests the ground again or keeps only the nearest handful.
static void CopyMapTufts(PlayState* play, Player* player) {
    sTufts.clear();
    if (!LoadGrassMap(play->sceneId)) {
        return;
    }
    GrassTune tune = TuneOf(KindForScene(play->sceneId));
    if (tune.maxTufts <= 0 || tune.spacing < 1.0f) {
        return;
    }

    Vec3f pos = player->actor.world.pos;
    float feet = player->actor.floorHeight;
    if (feet <= BGCHECK_Y_MIN) {
        feet = pos.y;
    }
    float spacing = tune.spacing;
    float reach2 = kRadius * kRadius;
    int col0 = static_cast<int>(std::floor((pos.x - kRadius - static_cast<float>(sMapX0)) / sMapCell));
    int col1 = static_cast<int>(std::floor((pos.x + kRadius - static_cast<float>(sMapX0)) / sMapCell));
    int row0 = static_cast<int>(std::floor((pos.z - kRadius - static_cast<float>(sMapZ0)) / sMapCell));
    int row1 = static_cast<int>(std::floor((pos.z + kRadius - static_cast<float>(sMapZ0)) / sMapCell));
    if (col0 < 0) {
        col0 = 0;
    }
    if (row0 < 0) {
        row0 = 0;
    }
    if (col1 >= sMapW) {
        col1 = sMapW - 1;
    }
    if (row1 >= sMapH) {
        row1 = sMapH - 1;
    }

    auto Clamp = [](int v) {
        if (v < 0) {
            return 0;
        }
        if (v > 255) {
            return 255;
        }
        return v;
    };

    for (int row = row0; row <= row1; row++) {
        for (int col = col0; col <= col1; col++) {
            const MapCell& cell =
                sMap[static_cast<size_t>(row) * static_cast<size_t>(sMapW) + static_cast<size_t>(col)];
            if (cell.kind != kMapLawn) {
                continue;
            }
            float floorY = static_cast<float>(cell.floorY);
            if (floorY > feet + kAboveFeet || floorY < feet - kBelowFeet) {
                continue;
            }
            float originX = static_cast<float>(sMapX0) + static_cast<float>(col) * sMapCell;
            float originZ = static_cast<float>(sMapZ0) + static_cast<float>(row) * sMapCell;
            int slots = static_cast<int>(std::floor(sMapCell / spacing));
            if (slots < 1) {
                slots = 1;
            }
            for (int ix = 0; ix < slots; ix++) {
                for (int iz = 0; iz < slots; iz++) {
                    uint32_t hash = MixHash(static_cast<uint32_t>(col * slots + ix) * 374761393u ^
                                            static_cast<uint32_t>(row * slots + iz) * 668265263u ^
                                            static_cast<uint32_t>(play->sceneId) * 1442695041u);
                    float jitterX = ((static_cast<int>(hash & 2047u) - 1024) / 1024.0f) * (spacing * 0.28f);
                    float jitterZ = ((static_cast<int>((hash >> 11) & 2047u) - 1024) / 1024.0f) * (spacing * 0.28f);
                    float x = originX + (static_cast<float>(ix) + 0.5f) * spacing + jitterX;
                    float z = originZ + (static_cast<float>(iz) + 0.5f) * spacing + jitterZ;
                    float dx = x - pos.x;
                    float dz = z - pos.z;
                    if (dx * dx + dz * dz > reach2) {
                        continue;
                    }
                    Tuft tuft;
                    tuft.x = x;
                    tuft.y = floorY;
                    tuft.z = z;
                    ShapeTuft(tuft, hash);
                    if (cell.material == SURFACE_MATERIAL_TALL_GRASS) {
                        tuft.height *= 1.7f;
                    }
                    tuft.cellX = col;
                    tuft.cellZ = row;
                    tuft.material = cell.material;
                    int jitter = static_cast<int>(hash & 15u) - 8;
                    tuft.r = static_cast<uint8_t>(Clamp(cell.r + jitter));
                    tuft.g = static_cast<uint8_t>(Clamp(cell.g + jitter));
                    tuft.b = static_cast<uint8_t>(Clamp(cell.b + jitter / 2));
                    tuft.lightRef = 255;
                    tuft.pendingR = tuft.pendingG = tuft.pendingB = 0;
                    tuft.agree = 0;
                    tuft.hasColor = true;
                    tuft.hidden = false;
                    tuft.appear = 1.0f;
                    sTufts.push_back(tuft);
                }
            }
        }
    }
}


static s16 PackCoord(float v) {
    if (v > 32767.0f) {
        return 32767;
    }
    if (v < -32768.0f) {
        return -32768;
    }
    return static_cast<s16>(v);
}

// Same hue, just lighter. Moving only red and green is what turned the tips yellow.
// Flat ground facing up, lit the same way the scene is: ambient, plus each sun
// only while it is above the ground. These are the lights already on the lawn.
static void GroundLight(PlayState* play, int out[3]) {
    out[0] = play->lightCtx.ambientColor[0];
    out[1] = play->lightCtx.ambientColor[1];
    out[2] = play->lightCtx.ambientColor[2];

    const LightDirectional* dirs[2] = { &play->envCtx.dirLight1.params.dir, &play->envCtx.dirLight2.params.dir };
    for (const LightDirectional* dir : dirs) {
        float dx = dir->x / 127.0f;
        float dy = dir->y / 127.0f;
        float dz = dir->z / 127.0f;
        float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len < 0.001f) {
            continue;
        }
        float intensity = dy / len;
        if (intensity <= 0.0f) {
            continue;
        }
        out[0] += static_cast<int>(intensity * dir->color[0]);
        out[1] += static_cast<int>(intensity * dir->color[1]);
        out[2] += static_cast<int>(intensity * dir->color[2]);
    }
    for (int channel = 0; channel < 3; channel++) {
        if (out[channel] > 255) {
            out[channel] = 255;
        }
        if (out[channel] < 0) {
            out[channel] = 0;
        }
    }
}


static uint8_t Shade(uint8_t albedo, int light) {
    int v = static_cast<int>(albedo) * light / 255;
    if (v > 255) {
        v = 255;
    }
    return static_cast<uint8_t>(v);
}

static uint8_t Lift(uint8_t c) {
    int v = static_cast<int>(c) + static_cast<int>(c) / 8;
    if (v > 255) {
        v = 255;
    }
    return static_cast<uint8_t>(v);
}

static Vtx ColorVertex(float x, float y, float z, uint8_t r, uint8_t g, uint8_t b, uint8_t a);

static uint8_t ClampChannel(int c) {
    if (c < 0) {
        return 0;
    }
    if (c > 255) {
        return 255;
    }
    return static_cast<uint8_t>(c);
}

static void EmitTri(const Vec3f& origin, float x0, float y0, float z0, int r0, int g0, int b0, float x1, float y1,
                    float z1, int r1, int g1, int b1, float x2, float y2, float z2, int r2, int g2, int b2, int lum,
                    uint8_t alpha) {
    size_t base = sVerts.size();
    sVerts.push_back(ColorVertex(x0 - origin.x, y0 - origin.y, z0 - origin.z, Shade(ClampChannel(r0), lum),
                                 Shade(ClampChannel(g0), lum), Shade(ClampChannel(b0), lum), alpha));
    sVerts.push_back(ColorVertex(x1 - origin.x, y1 - origin.y, z1 - origin.z, Shade(ClampChannel(r1), lum),
                                 Shade(ClampChannel(g1), lum), Shade(ClampChannel(b1), lum), alpha));
    sVerts.push_back(ColorVertex(x2 - origin.x, y2 - origin.y, z2 - origin.z, Shade(ClampChannel(r2), lum),
                                 Shade(ClampChannel(g2), lum), Shade(ClampChannel(b2), lum), alpha));
    sDl.push_back(gsSPVertex(reinterpret_cast<uintptr_t>(&sVerts[base]), 3, 0));
    sDl.push_back(gsSP1Triangle(0, 1, 2, 0));
}

static void EmitRock(const Vec3f& origin, const Prop& prop, int lum, uint8_t alpha) {
    bool pebble = prop.shape == PropShape::Pebble;
    int sides = pebble ? 4 : 5;
    float rad = (pebble ? 2.6f : 5.4f) * prop.size;
    float height = (pebble ? 1.35f : 3.2f) * prop.size;
    float lift = 0.9f;
    float topX = prop.x + std::sin(prop.yaw) * rad * 0.18f;
    float topZ = prop.z + std::cos(prop.yaw) * rad * 0.18f;
    float topY = prop.y + lift + height;
    for (int side = 0; side < sides; side++) {
        float a0 = prop.yaw + side * 6.2831853f / sides;
        float a1 = prop.yaw + (side + 1) * 6.2831853f / sides;
        uint32_t h0 = MixHash(prop.salt ^ static_cast<uint32_t>(side * 131));
        float r0 = rad * (0.72f + (h0 & 255u) / 255.0f * 0.5f);
        float r1 = rad * (0.72f + ((h0 >> 8) & 255u) / 255.0f * 0.5f);
        float x0 = prop.x + std::sin(a0) * r0;
        float z0 = prop.z + std::cos(a0) * r0;
        float x1 = prop.x + std::sin(a1) * r1;
        float z1 = prop.z + std::cos(a1) * r1;
        int gray = 96 + static_cast<int>(h0 & 31u);
        int r = gray + 10;
        int g = gray + 4;
        int b = gray - 4;
        if (!pebble && side == (static_cast<int>(prop.salt) & 3)) {
            r -= 16;
            g += 22;
            b -= 8;
        }
        float y0 = prop.y + lift + ((h0 >> 16) & 3u) * 0.15f;
        float y1 = prop.y + lift + ((h0 >> 18) & 3u) * 0.15f;
        EmitTri(origin, x0, y0, z0, r, g, b, x1, y1, z1, r - 8, g - 6, b - 6, topX, topY, topZ, r + 28, g + 24, b + 18,
                lum, alpha);
    }
}

static void EmitStick(const Vec3f& origin, float x, float y, float z, float yaw, float size, uint32_t salt, int lum,
                      uint8_t alpha) {
    float len = 8.2f * size;
    float width = 0.85f * size;
    float fx = std::sin(yaw);
    float fz = std::cos(yaw);
    float rx = std::cos(yaw);
    float rz = -std::sin(yaw);
    float xA = x - fx * len;
    float zA = z - fz * len;
    float xB = x + fx * len;
    float zB = z + fz * len;
    float yA = y + 0.85f;
    float yB = y + 0.85f + 0.85f * size;
    int bark = 92 + static_cast<int>(salt & 15u);
    int r = bark + 18;
    int g = bark - 18;
    int b = bark - 48;
    EmitTri(origin, xA + rx * width, yA, zA + rz * width, r + 20, g + 16, b + 10, xA - rx * width, yA, zA - rz * width,
            r, g, b, xB + rx * width, yB, zB + rz * width, r + 8, g + 6, b + 4, lum, alpha);
    EmitTri(origin, xA - rx * width, yA, zA - rz * width, r, g, b, xB - rx * width, yB, zB - rz * width, r - 10, g - 8,
            b - 6, xB + rx * width, yB, zB + rz * width, r + 8, g + 6, b + 4, lum, alpha);
    float drop = 0.55f * size;
    EmitTri(origin, xA + rx * width, yA, zA + rz * width, r - 16, g - 12, b - 8, xB + rx * width, yB, zB + rz * width,
            r - 12, g - 10, b - 6, xB + rx * width * 0.25f, yB - drop, zB + rz * width * 0.25f, r - 24, g - 18, b - 12,
            lum, alpha);
}

static void EmitFlower(const Vec3f& origin, float x, float y, float z, float yaw, float size, uint8_t hue, uint32_t salt,
                       int lum, uint8_t alpha, float frames, float windX, float windZ, float windSpeed) {
    static const int kPetal[5][3] = {
        { 232, 196, 48 }, { 238, 234, 214 }, { 214, 116, 150 }, { 118, 154, 214 }, { 222, 136, 54 },
    };
    int pi = hue % 5;
    float stem = 6.4f * size;
    float sway = std::sin(frames * 0.085f + static_cast<float>(salt) * 0.01f) * (0.45f + windSpeed * 0.012f);
    float tipX = x + windX * sway;
    float tipZ = z + windZ * sway;
    float sw = 0.32f * size;
    float sx = std::sin(yaw);
    float sz = std::cos(yaw);
    EmitTri(origin, x - sx * sw, y + 0.7f, z - sz * sw, 58, 108, 40, x + sx * sw, y + 0.7f, z + sz * sw, 72, 124, 48,
            tipX, y + stem, tipZ, 86, 138, 52, lum, alpha);
    EmitTri(origin, x - sz * sw, y + 0.7f, z + sx * sw, 52, 100, 36, x + sz * sw, y + 0.7f, z - sx * sw, 64, 116, 42,
            tipX, y + stem, tipZ, 80, 132, 48, lum, alpha);

    int petals = 5;
    for (int petal = 0; petal < petals; petal++) {
        float angle = yaw + petal * (6.2831853f / 5.0f) + ((salt >> (petal * 3)) & 7u) * 0.02f;
        float reach = 3.5f * size * (0.82f + ((MixHash(salt ^ static_cast<uint32_t>(petal * 17)) & 255u) / 255.0f) * 0.35f);
        float petalSway = sway * (0.65f + petal * 0.08f);
        float px = x + std::sin(angle) * reach + windX * petalSway;
        float pz = z + std::cos(angle) * reach + windZ * petalSway;
        float py = y + stem * 0.9f + 0.35f * size;
        float mid = reach * 0.42f;
        float baseY = y + stem * 0.58f;
        float left = angle - 0.46f;
        float right = angle + 0.46f;
        EmitTri(origin, x + std::sin(left) * mid, baseY, z + std::cos(left) * mid, kPetal[pi][0] - 30, kPetal[pi][1] - 24,
                kPetal[pi][2] - 18, x + std::sin(right) * mid, baseY, z + std::cos(right) * mid, kPetal[pi][0] - 18,
                kPetal[pi][1] - 10, kPetal[pi][2] - 8, px, py, pz, kPetal[pi][0], kPetal[pi][1], kPetal[pi][2], lum,
                alpha);
    }
    float c = 0.72f * size;
    float cy = y + stem * 0.7f;
    EmitTri(origin, tipX + c, cy, tipZ, 196, 150, 36, tipX - c * 0.5f, cy + 0.2f, tipZ + c, 176, 124, 28, tipX - c * 0.5f,
            cy + 0.2f, tipZ - c, 210, 168, 48, lum, alpha);
}

static bool FlowerProp(PropShape shape) {
    return shape == PropShape::Flower || shape == PropShape::Blooms;
}

static float PropFade(float dist) {
    float fadeStart = kFadeNear + 40.0f;
    float fadeEnd = kFadeFar;
    if (dist <= fadeStart) {
        return 1.0f;
    }
    if (dist >= fadeEnd) {
        return 0.0f;
    }
    float t = (dist - fadeStart) / (fadeEnd - fadeStart);
    t = t * t * (3.0f - 2.0f * t);
    return 1.0f - t;
}

static void ConsiderProp(Prop prop, int cap) {
    if (prop.dist2 > (kFadeFar * kFadeFar)) {
        return;
    }
    sDrawnProps.push_back(prop);
    if (static_cast<int>(sDrawnProps.size()) > cap + 80) {
        std::nth_element(sDrawnProps.begin(), sDrawnProps.begin() + cap, sDrawnProps.end(),
                         [](const Prop& a, const Prop& b) { return a.dist2 < b.dist2; });
        sDrawnProps.resize(cap);
    }
}

static void GatherProps(PlayState* play, Player* player) {
    sDrawnProps.clear();
    GrassKind kind = KindForScene(play->sceneId);
    if (kind == GrassKind::None || kind == GrassKind::Lawn) {
        return;
    }
    // Most of a region is bare grass. A rare region is a flower patch, and the
    // few tufts that qualify in it each draw a small bunch.
    uint32_t rarity = kind == GrassKind::Scrub ? 28u : kind == GrassKind::Field ? 22u : 17u;
    int cap = 28;
    Vec3f pos = player->actor.world.pos;

    for (const Tuft& tuft : sTufts) {
        if (tuft.hidden || tuft.appear < 0.35f) {
            continue;
        }
        uint32_t region = MixHash(static_cast<uint32_t>(tuft.cellX >> 3) * 2246822519u ^
                                  static_cast<uint32_t>(tuft.cellZ >> 3) * 3266489917u ^
                                  static_cast<uint32_t>(play->sceneId) * 668265263u);
        if ((region % rarity) != 0u) {
            continue;
        }
        uint32_t hash = MixHash(static_cast<uint32_t>(tuft.cellX) * 374761393u ^
                                static_cast<uint32_t>(tuft.cellZ) * 668265263u ^
                                static_cast<uint32_t>(play->sceneId) ^ 0x51F15Eu);
        if ((hash % 20u) != 0u) {
            continue;
        }

        Prop prop;
        prop.x = tuft.x;
        prop.y = tuft.y;
        prop.z = tuft.z;
        prop.yaw = (hash & 4095u) * (6.2831853f / 4096.0f);
        prop.size = 0.7f + ((hash >> 9) & 255u) / 255.0f * 0.36f;
        prop.shape = PropShape::Blooms;
        prop.hue = static_cast<uint8_t>(region & 3u);
        prop.salt = hash;
        float dx = prop.x - pos.x;
        float dz = prop.z - pos.z;
        prop.dist2 = dx * dx + dz * dz;
        ConsiderProp(prop, cap);

        if ((hash & 3u) != 0u) {
            Prop extra = prop;
            extra.x += std::cos(prop.yaw) * 9.0f;
            extra.z += -std::sin(prop.yaw) * 9.0f;
            extra.yaw += 0.9f;
            extra.size *= 0.84f;
            extra.salt ^= 0xA5A5u;
            extra.hue = static_cast<uint8_t>((extra.hue + 1u) % 5u);
            float ex = extra.x - pos.x;
            float ez = extra.z - pos.z;
            extra.dist2 = ex * ex + ez * ez;
            ConsiderProp(extra, cap);
        }
    }
    if (static_cast<int>(sDrawnProps.size()) > cap) {
        std::nth_element(sDrawnProps.begin(), sDrawnProps.begin() + cap, sDrawnProps.end(),
                         [](const Prop& a, const Prop& b) { return a.dist2 < b.dist2; });
        sDrawnProps.resize(cap);
    }
}


static void EmitProps(const Vec3f& origin, int lum, float frames, float windX, float windZ, float windSpeed,
                      bool flowers) {
    for (const Prop& prop : sDrawnProps) {
        bool flower = FlowerProp(prop.shape);
        if (flower != flowers) {
            continue;
        }
        float fade = PropFade(std::sqrt(prop.dist2));
        if (fade <= 0.04f) {
            continue;
        }
        uint8_t alpha = static_cast<uint8_t>(fade * 255.0f);
        if (prop.shape == PropShape::Pebble || prop.shape == PropShape::Rock) {
            EmitRock(origin, prop, lum, alpha);
        } else if (prop.shape == PropShape::Stick) {
            EmitStick(origin, prop.x, prop.y, prop.z, prop.yaw, prop.size, prop.salt, lum, alpha);
        } else if (prop.shape == PropShape::Twigs) {
            EmitStick(origin, prop.x, prop.y, prop.z, prop.yaw, prop.size * 0.85f, prop.salt, lum, alpha);
            EmitStick(origin, prop.x, prop.y, prop.z, prop.yaw + 1.15f, prop.size * 0.7f, prop.salt ^ 99u, lum, alpha);
        } else if (prop.shape == PropShape::Flower) {
            EmitFlower(origin, prop.x, prop.y, prop.z, prop.yaw, prop.size, prop.hue, prop.salt, lum, alpha, frames,
                       windX, windZ, windSpeed);
        } else if (prop.shape == PropShape::Blooms) {
            for (int i = 0; i < 3; i++) {
                float angle = prop.yaw + i * 2.094395f;
                EmitFlower(origin, prop.x + std::sin(angle) * 4.4f * prop.size, prop.y,
                           prop.z + std::cos(angle) * 4.4f * prop.size, prop.yaw + i * 0.7f, prop.size * 0.78f,
                           static_cast<uint8_t>((prop.hue + i) % 5u), prop.salt ^ static_cast<uint32_t>(i * 257), lum,
                           alpha, frames, windX, windZ, windSpeed);
            }
        }
    }
}

static Vtx ColorVertex(float x, float y, float z, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    Vtx vtx;
    vtx.v.ob[0] = PackCoord(x);
    vtx.v.ob[1] = PackCoord(y);
    vtx.v.ob[2] = PackCoord(z);
    vtx.v.flag = 0;
    vtx.v.tc[0] = 0;
    vtx.v.tc[1] = 0;
    vtx.v.cn[0] = r;
    vtx.v.cn[1] = g;
    vtx.v.cn[2] = b;
    vtx.v.cn[3] = a;
    return vtx;
}

static void BuildMesh(PlayState* play, Player* player) {
    GatherProps(play, player);
    sVerts.clear();
    sDl.clear();
    sDlClosed = false;
    if (sTufts.empty() && sDrawnProps.empty()) {
        return;
    }

    // Flowers are three blooms of eight triangles. The list stores pointers into
    // this buffer, so it must not grow again after the first vertex is written.
    sVerts.reserve(static_cast<size_t>(sTufts.size()) * 12 + sDrawnProps.size() * 80 + 64);
    sDl.reserve(static_cast<size_t>(sTufts.size()) * 6 + sDrawnProps.size() * 40 + 32);
    sDl.reserve(static_cast<size_t>(sTufts.size()) * 10 + sDrawnProps.size() * 28 + 16);

    // World-space vertices with the identity modelview, the same path the collision
    // viewer uses. A player-relative matrix goes through frame interpolation and was
    // landing off in the wrong place, so the blades never showed up in the park.
    // Maps bigger than an s16 fall back to a plain translation that interpolation
    // does not record.
    bool worldFits = true;
    for (const Tuft& tuft : sTufts) {
        if (std::fabs(tuft.x) > 30000.0f || std::fabs(tuft.y) > 30000.0f || std::fabs(tuft.z) > 30000.0f) {
            worldFits = false;
            break;
        }
    }
    if (worldFits) {
        for (const Prop& prop : sDrawnProps) {
            if (std::fabs(prop.x) > 30000.0f || std::fabs(prop.y) > 30000.0f || std::fabs(prop.z) > 30000.0f) {
                worldFits = false;
                break;
            }
        }
    }
    Vec3f origin;
    origin.x = 0.0f;
    origin.y = 0.0f;
    origin.z = 0.0f;
    if (!worldFits) {
        origin = player->actor.world.pos;
        guTranslate(&sOriginMtx, origin.x, origin.y, origin.z);
    }

    float windX = play->envCtx.windDirection.x;
    float windZ = play->envCtx.windDirection.z;
    float windLen = std::sqrt(windX * windX + windZ * windZ);
    if (windLen < 1.0f) {
        windX = 1.0f;
        windZ = 0.0f;
        windLen = 1.0f;
    }
    windX /= windLen;
    windZ /= windLen;
    float windSpeed = play->envCtx.windSpeed;
    if (windSpeed < 0.0f) {
        windSpeed = 0.0f;
    }
    if (windSpeed > 80.0f) {
        windSpeed = 80.0f;
    }

    // Alpha blend, so the ring around the player dissolves instead of popping.
    uint32_t rm = Z_CMP | IM_RD | CVG_DST_FULL | FORCE_BL | ZMODE_XLU;
    uint32_t blc1 = GBL_c1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA);
    uint32_t blc2 = GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA);

    sDl.push_back(gsDPPipeSync());
    sDl.push_back(gsSPTexture(0, 0, 0, G_TX_RENDERTILE, G_OFF));
    sDl.push_back(gsDPSetCycleType(G_CYC_1CYCLE));
    sDl.push_back(gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE));
    sDl.push_back(gsDPSetRenderMode(rm | blc1, rm | blc2));
    sDl.push_back(gsSPLoadGeometryMode(G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH));
    sDl.push_back(gsSPMatrix(worldFits ? &gIdentityMtx : &sOriginMtx, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH));

    float frames = static_cast<float>(play->gameplayFrames);
    Vec3f playerPos = player->actor.world.pos;
    int light[3];
    GroundLight(play, light);
    int lum = (light[0] + light[1] + light[2]) / 3;
    if (lum < 16) {
        lum = 16;
    }
    EmitProps(origin, lum, frames, windX, windZ, windSpeed, false);

    // Blades only. The rocks and flowers above already loaded their own vertices.
    size_t batchBase = sVerts.size();
    int batchTris = 0;
    auto FlushBlades = [&]() {
        if (batchTris <= 0) {
            return;
        }
        sDl.push_back(gsSPVertex(reinterpret_cast<uintptr_t>(&sVerts[batchBase]), batchTris * 3, 0));
        for (int tri = 0; tri < batchTris; tri++) {
            int i0 = tri * 3;
            sDl.push_back(gsSP1Triangle(i0, i0 + 1, i0 + 2, 0));
        }
        batchBase = sVerts.size();
        batchTris = 0;
    };

    for (const Tuft& tuft : sTufts) {
        if (tuft.hidden) {
            continue;
        }
        float dx = tuft.x - playerPos.x;
        float dz = tuft.z - playerPos.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        // Spread both ends of the fade so it is a wide band, not one circle.
        float stagger = (tuft.phase * 17.0f) - std::floor(tuft.phase * 17.0f);
        float fadeStart = kFadeNear + stagger * 36.0f;
        float fadeEnd = kFadeFar - (1.0f - stagger) * 24.0f;
        float fade = 1.0f;
        if (dist > fadeStart) {
            float t = (dist - fadeStart) / (fadeEnd - fadeStart);
            if (t < 0.0f) {
                t = 0.0f;
            }
            if (t > 1.0f) {
                t = 1.0f;
            }
            float smooth = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
            fade = 1.0f - smooth;
        }
        fade *= tuft.appear;
        if (fade <= 0.004f) {
            continue;
        }

        float push = 0.0f;
        float pushX = 0.0f;
        float pushZ = 0.0f;
        if (dist < 48.0f && dist > 0.5f) {
            push = (1.0f - dist / 48.0f) * 2.2f;
            pushX = dx / dist;
            pushZ = dz / dist;
        }

        float height = tuft.height * (0.94f + 0.06f * fade);
        float width = tuft.width;
        // The stored color is the ground itself. Scale all three channels by the
        // same amount when the sun changes, so the lawn's hue stays on the blade.
        int ref = tuft.lightRef >= 16 ? tuft.lightRef : 16;
        int cur = (light[0] + light[1] + light[2]) / 3;
        if (cur < 1) {
            cur = 1;
        }
        int scale = cur * 255 / ref;
        if (scale > 255) {
            scale = 255;
        }
        uint8_t baseR = Shade(tuft.r, scale);
        uint8_t baseG = Shade(tuft.g, scale);
        uint8_t baseB = Shade(tuft.b, scale);
        uint8_t tipR = Lift(baseR);
        uint8_t tipG = Lift(baseG);
        uint8_t tipB = Lift(baseB);
        uint8_t baseA = static_cast<uint8_t>(fade * 255.0f);
        uint8_t tipA = static_cast<uint8_t>(fade * (0.55f + 0.45f * fade) * 255.0f);

        uint32_t tuftHash = MixHash(static_cast<uint32_t>(tuft.cellX) * 374761393u ^
                                    static_cast<uint32_t>(tuft.cellZ) * 668265263u ^ 0x9E3779B9u);
        int blades = dist > 560.0f ? 2 : 3;
        if (dist <= 560.0f && (tuftHash & 7u) == 0u) {
            blades = 4;
        }

        for (int blade = 0; blade < blades; blade++) {
            uint32_t bladeHash = MixHash(tuftHash ^ static_cast<uint32_t>(blade * 747796405));
            float bladeHeight = height * (0.62f + ((bladeHash & 255u) / 255.0f) * 0.7f);
            float bladeWidth = width * (0.55f + (((bladeHash >> 8) & 255u) / 255.0f) * 0.9f);
            float yawJitter = ((static_cast<int>(bladeHash & 1023u) - 512) / 512.0f) * 0.7f;
            float yaw = tuft.yaw + blade * 2.05f + yawJitter;
            float fx = std::sin(yaw);
            float fz = std::cos(yaw);
            float rx = std::cos(yaw);
            float rz = -std::sin(yaw);
            float half = bladeWidth * 0.5f;
            float phase = tuft.phase + frames * 0.11f + blade * 0.7f;
            float wave = std::sin(phase) * 0.75f + std::sin(phase * 0.37f + 1.3f) * 0.25f;
            float bend = (0.22f + windSpeed * 0.01f) * wave * (bladeHeight / 5.0f);
            float tipX = tuft.x + fx * (bladeHeight * 0.22f) + windX * bend + pushX * push;
            float tipZ = tuft.z + fz * (bladeHeight * 0.22f) + windZ * bend + pushZ * push;
            float tipY = tuft.y + bladeHeight;
            float yLift = 0.25f;

            sVerts.push_back(ColorVertex(tuft.x + rx * half - origin.x, tuft.y + yLift - origin.y,
                                         tuft.z + rz * half - origin.z, baseR, baseG, baseB, baseA));
            sVerts.push_back(ColorVertex(tuft.x - rx * half - origin.x, tuft.y + yLift - origin.y,
                                         tuft.z - rz * half - origin.z, baseR, baseG, baseB, baseA));
            sVerts.push_back(ColorVertex(tipX - origin.x, tipY - origin.y, tipZ - origin.z, tipR, tipG, tipB, tipA));
            batchTris++;
            if (batchTris == 10) {
                FlushBlades();
            }
        }
    }
    FlushBlades();
    EmitProps(origin, lum, frames, windX, windZ, windSpeed, true);
}

static void SubmitGrass(PlayState* play) {
    if (sDl.empty()) {
        return;
    }

    OPEN_DISPS(play->state.gfxCtx);
    Gfx* gfx = POLY_OPA_DISP;
    if (!sDlClosed) {
        sDl.push_back(gsSPEndDisplayList());
        sDlClosed = true;
    }
    // Blades do not cast a sun shadow. Leaving the list in that pass
    // transforms every blade a second time.
    gSPSetExtraGeometryMode(gfx++, G_EX_NO_SHADOW);
    gSPDisplayList(gfx++, sDl.data());
    gSPClearExtraGeometryMode(gfx++, G_EX_NO_SHADOW);
    POLY_OPA_DISP = gfx;
    CLOSE_DISPS(play->state.gfxCtx);
}

struct StoredTuft {
    float x;
    float y;
    float z;
    float yaw;
    float height;
    float width;
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

static bool LawnAt(float x, float z, int& col, int& row, MapCell& cell) {
    col = static_cast<int>(std::floor((x - static_cast<float>(sMapX0)) / sMapCell));
    row = static_cast<int>(std::floor((z - static_cast<float>(sMapZ0)) / sMapCell));
    if (col < 0 || row < 0 || col >= sMapW || row >= sMapH) {
        return false;
    }
    cell = sMap[static_cast<size_t>(row) * static_cast<size_t>(sMapW) + static_cast<size_t>(col)];
    return cell.kind == kMapLawn;
}

// Patches of a few tufts, built once. Whole regions are either a patch or bare,
// so the blades sit in clumps instead of a carpet that follows Link.
static void BakeStoredGrass(PlayState* play) {
    sChunks.clear();
    sVerts.clear();
    sDl.clear();
    GrassKind kind = KindForScene(play->sceneId);
    if (TuneOf(kind).maxTufts <= 0 || sMap.empty()) {
        return;
    }

    int region = kind == GrassKind::Scrub ? 8 : 5;
    int keep = kind == GrassKind::Scrub ? 1 : kind == GrassKind::Lawn ? 4 : 3;
    int clump = kind == GrassKind::Scrub ? 3 : 4;
    constexpr int kStep = 2;
    constexpr int kChunkCells = 16;
    int chunksX = (sMapW + kChunkCells - 1) / kChunkCells;
    int chunksZ = (sMapH + kChunkCells - 1) / kChunkCells;
    if (chunksX < 1 || chunksZ < 1) {
        return;
    }

    std::vector<std::vector<StoredTuft>> bins(static_cast<size_t>(chunksX * chunksZ));
    std::vector<std::vector<Prop>> flowers(bins.size());
    auto Clamp = [](int v) {
        if (v < 0) {
            return 0;
        }
        if (v > 255) {
            return 255;
        }
        return v;
    };

    for (int row = 0; row < sMapH; row += kStep) {
        for (int col = 0; col < sMapW; col += kStep) {
            const MapCell& cell =
                sMap[static_cast<size_t>(row) * static_cast<size_t>(sMapW) + static_cast<size_t>(col)];
            if (cell.kind != kMapLawn) {
                continue;
            }
            uint32_t regionHash = MixHash(static_cast<uint32_t>(col / region) * 2246822519u ^
                                          static_cast<uint32_t>(row / region) * 3266489917u ^
                                          static_cast<uint32_t>(play->sceneId) * 668265263u);
            if (static_cast<int>(regionHash % 5u) >= keep) {
                continue;
            }

            uint32_t clumpHash = MixHash(static_cast<uint32_t>(col) * 374761393u ^
                                        static_cast<uint32_t>(row) * 668265263u ^ regionHash);
            float anchorX = static_cast<float>(sMapX0) + (static_cast<float>(col) + 0.5f) * sMapCell;
            float anchorZ = static_cast<float>(sMapZ0) + (static_cast<float>(row) + 0.5f) * sMapCell;
            anchorX += ((static_cast<int>(clumpHash & 255u) - 128) / 128.0f) * 10.0f;
            anchorZ += ((static_cast<int>((clumpHash >> 8) & 255u) - 128) / 128.0f) * 10.0f;

            int binCol = col / kChunkCells;
            int binRow = row / kChunkCells;
            if (binCol >= chunksX) {
                binCol = chunksX - 1;
            }
            if (binRow >= chunksZ) {
                binRow = chunksZ - 1;
            }
            auto& bin = bins[static_cast<size_t>(binRow * chunksX + binCol)];

            for (int i = 0; i < clump; i++) {
                uint32_t hash = MixHash(clumpHash ^ static_cast<uint32_t>(i * 747796405));
                float angle = (hash & 4095u) * (6.2831853f / 4096.0f);
                float radius = 1.6f + ((hash >> 12) & 255u) / 255.0f * 6.5f;
                float x = anchorX + std::sin(angle) * radius;
                float z = anchorZ + std::cos(angle) * radius;
                int hitCol = 0;
                int hitRow = 0;
                MapCell hit;
                if (!LawnAt(x, z, hitCol, hitRow, hit)) {
                    x = anchorX;
                    z = anchorZ;
                    if (!LawnAt(x, z, hitCol, hitRow, hit)) {
                        continue;
                    }
                }
                StoredTuft tuft;
                tuft.x = x;
                tuft.y = static_cast<float>(hit.floorY);
                tuft.z = z;
                tuft.yaw = (hash & 4095u) * (6.2831853f / 4096.0f);
                tuft.height = 5.0f + ((hash >> 12) & 15u) * 0.35f;
                tuft.width = 1.4f + ((hash >> 18) & 7u) * 0.12f;
                if (hit.material == SURFACE_MATERIAL_TALL_GRASS) {
                    tuft.height *= 1.7f;
                }
                int jitter = static_cast<int>(hash & 15u) - 8;
                tuft.r = static_cast<uint8_t>(Clamp(hit.r + jitter));
                tuft.g = static_cast<uint8_t>(Clamp(hit.g + jitter));
                tuft.b = static_cast<uint8_t>(Clamp(hit.b + jitter / 2));
                bin.push_back(tuft);
            }

            if (kind != GrassKind::Lawn && (clumpHash % 11u) == 0u && !bin.empty()) {
                const StoredTuft& at = bin.back();
                Prop prop;
                prop.x = at.x;
                prop.y = at.y;
                prop.z = at.z;
                prop.yaw = at.yaw;
                prop.size = 0.75f + ((clumpHash >> 9) & 255u) / 255.0f * 0.3f;
                prop.dist2 = 0.0f;
                prop.shape = PropShape::Flower;
                prop.hue = static_cast<uint8_t>(regionHash & 3u);
                prop.salt = clumpHash;
                flowers[static_cast<size_t>(binRow * chunksX + binCol)].push_back(prop);
            }
        }
    }

    Vec3f origin;
    origin.x = 0.0f;
    origin.y = 0.0f;
    origin.z = 0.0f;
    for (size_t i = 0; i < bins.size(); i++) {
        if (bins[i].empty() && flowers[i].empty()) {
            continue;
        }
        sVerts.clear();
        sDl.clear();
        sVerts.reserve(bins[i].size() * 12 + flowers[i].size() * 40 + 16);
        sDl.reserve(bins[i].size() * 4 + flowers[i].size() * 20 + 8);

        for (const Prop& prop : flowers[i]) {
            EmitFlower(origin, prop.x, prop.y, prop.z, prop.yaw, prop.size, prop.hue, prop.salt, 255, 255, 0.0f, 0.0f,
                       0.0f, 0.0f);
        }

        size_t batchBase = sVerts.size();
        int batchTris = 0;
        auto Flush = [&]() {
            if (batchTris <= 0) {
                return;
            }
            sDl.push_back(gsSPVertex(reinterpret_cast<uintptr_t>(&sVerts[batchBase]), batchTris * 3, 0));
            for (int tri = 0; tri < batchTris; tri++) {
                int i0 = tri * 3;
                sDl.push_back(gsSP1Triangle(i0, i0 + 1, i0 + 2, 0));
            }
            batchBase = sVerts.size();
            batchTris = 0;
        };

        for (const StoredTuft& tuft : bins[i]) {
            uint32_t tuftHash = MixHash(static_cast<uint32_t>(tuft.x) * 374761393u ^
                                        static_cast<uint32_t>(tuft.z) * 668265263u ^ 0x9E3779B9u);
            for (int blade = 0; blade < 3; blade++) {
                uint32_t bladeHash = MixHash(tuftHash ^ static_cast<uint32_t>(blade * 747796405));
                float bladeHeight = tuft.height * (0.62f + ((bladeHash & 255u) / 255.0f) * 0.7f);
                float bladeWidth = tuft.width * (0.55f + (((bladeHash >> 8) & 255u) / 255.0f) * 0.9f);
                float yaw = tuft.yaw + blade * 2.05f + ((static_cast<int>(bladeHash & 1023u) - 512) / 512.0f) * 0.7f;
                float fx = std::sin(yaw);
                float fz = std::cos(yaw);
                float rx = std::cos(yaw);
                float rz = -std::sin(yaw);
                float half = bladeWidth * 0.5f;
                float lean = 0.18f * bladeHeight;
                float tipX = tuft.x + fx * lean;
                float tipZ = tuft.z + fz * lean;
                float tipY = tuft.y + bladeHeight;
                uint8_t tipR = Lift(tuft.r);
                uint8_t tipG = Lift(tuft.g);
                uint8_t tipB = Lift(tuft.b);
                sVerts.push_back(ColorVertex(tuft.x + rx * half, tuft.y + 0.25f, tuft.z + rz * half, tuft.r, tuft.g,
                                             tuft.b, 255));
                sVerts.push_back(ColorVertex(tuft.x - rx * half, tuft.y + 0.25f, tuft.z - rz * half, tuft.r, tuft.g,
                                             tuft.b, 255));
                sVerts.push_back(ColorVertex(tipX, tipY, tipZ, tipR, tipG, tipB, 255));
                batchTris++;
                if (batchTris == 10) {
                    Flush();
                }
            }
        }
        Flush();
        if (sDl.empty()) {
            continue;
        }
        sDl.push_back(gsSPEndDisplayList());
        GrassChunk chunk;
        chunk.verts = std::move(sVerts);
        chunk.dl = std::move(sDl);
        sChunks.push_back(std::move(chunk));
    }
    sVerts.clear();
    sDl.clear();
}

static void SubmitStoredGrass(PlayState* play) {
    if (sChunks.empty()) {
        return;
    }

    int light[3];
    GroundLight(play, light);
    int lum = (light[0] + light[1] + light[2]) / 3;
    if (lum < 16) {
        lum = 16;
    }

    OPEN_DISPS(play->state.gfxCtx);
    Gfx* gfx = POLY_OPA_DISP;
    gSPSetExtraGeometryMode(gfx++, G_EX_NO_SHADOW);
    gDPPipeSync(gfx++);
    gSPTexture(gfx++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCycleType(gfx++, G_CYC_1CYCLE);
    gDPSetCombineLERP(gfx++, PRIMITIVE, 0, SHADE, 0, 0, 0, 0, SHADE, PRIMITIVE, 0, SHADE, 0, 0, 0, 0, SHADE);
    gDPSetPrimColor(gfx++, 0, 0, lum, lum, lum, 255);
    gDPSetRenderMode(gfx++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    gSPLoadGeometryMode(gfx++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    gSPMatrix(gfx++, &gIdentityMtx, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    for (GrassChunk& chunk : sChunks) {
        gSPDisplayList(gfx++, chunk.dl.data());
    }
    gSPClearExtraGeometryMode(gfx++, G_EX_NO_SHADOW);
    POLY_OPA_DISP = gfx;
    CLOSE_DISPS(play->state.gfxCtx);
}

static void DrawSceneryGrass() {
    if (!CVarGetInteger(kCvar, 1)) {
        return;
    }

    PlayState* play = gPlayState;
    if (play == nullptr || play->state.gfxCtx == nullptr || IS_PAUSED(&play->pauseCtx)) {
        return;
    }

    if (!LoadGrassMap(play->sceneId)) {
        return;
    }
    if (sChunkScene != play->sceneId) {
        BakeStoredGrass(play);
        sChunkScene = play->sceneId;
    }
    SubmitStoredGrass(play);
}

static void RegisterSceneryGrass() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>(DrawSceneryGrass);
}

static RegisterShipInitFunc sSceneryGrassInit(RegisterSceneryGrass);
