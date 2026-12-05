#include "2s2h/ShipInit.hpp"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"

#include <libultraship/bridge/consolevariablebridge.h>

#include <cmath>
#include <cstdint>
#include <vector>

extern "C" {
#include "z64.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
extern Mtx gIdentityMtx;
}

// Leaves, dust, fireflies, rain, and snow around the camera. The game only
// spawns those where a weather actor was placed, so most of Termina sits still.
// This uses its own random stream and never touches the gameplay RNG.

static constexpr const char* kCvar = "gEnhancements.Graphics.AmbientLife";
static constexpr int kCount = 380;
static constexpr float kReach = 740.0f;
static constexpr float kFadeStart = 520.0f;

enum class Kind : uint8_t { None, Leaf, Mote, Firefly, Rain, Snow };
enum class Weather : uint8_t { Quiet, Day, Night, Rain, Snow };

struct Particle {
    float x, y, z;
    float vx, vy, vz;
    float spin;
    float spinRate;
    float phase;
    float size;
    Kind kind;
    uint8_t tint;
    bool alive;
};

static Particle sParts[kCount];
static bool sReady = false;
static s16 sScene = -1;
static uint32_t sRng = 0xA341316Cu;
static std::vector<Vtx> sVerts;
static std::vector<Gfx> sDl;
static Mtx sOriginMtx;

static float Rand01() {
    sRng = sRng * 1664525u + 1013904223u;
    return static_cast<float>(sRng >> 8) * (1.0f / 16777216.0f);
}

static float RandRange(float lo, float hi) {
    return lo + (hi - lo) * Rand01();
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

static float SunElev(PlayState* play) {
    float x = play->envCtx.sunPos.x;
    float y = play->envCtx.sunPos.y;
    float z = play->envCtx.sunPos.z;
    float len = std::sqrt(x * x + y * y + z * z);
    if (len < 1.0f) {
        return -1.0f;
    }
    return y / len;
}

static Weather CurrentWeather(PlayState* play) {
    if (play->envCtx.lightMode != LIGHT_MODE_TIME || play->envCtx.sunDisabled) {
        return Weather::Quiet;
    }
    if (play->envCtx.precipitation[PRECIP_SNOW_CUR] > 8) {
        return Weather::Snow;
    }
    if (play->envCtx.precipitation[PRECIP_RAIN_CUR] > 8) {
        return Weather::Rain;
    }
    if (SunElev(play) < 0.18f) {
        return Weather::Night;
    }
    return Weather::Day;
}

static bool InTown(PlayState* play) {
    switch (play->sceneId) {
        case SCENE_TOWN:
        case SCENE_ICHIBA:
        case SCENE_BACKTOWN:
        case SCENE_CLOCKTOWER:
        case SCENE_ALLEY:
            return true;
        default:
            return false;
    }
}

static Kind KindFor(int index, Weather weather, bool town) {
    // Clock Town is paved. A handful of leaves is enough; a field's worth looks wrong.
    if (town) {
        switch (weather) {
            case Weather::Rain:
                return index < 80 ? Kind::Rain : Kind::None;
            case Weather::Snow:
                return index < 70 ? Kind::Snow : Kind::None;
            case Weather::Night:
                return index < 6 ? Kind::Leaf : (index < 28 ? Kind::Firefly : Kind::None);
            case Weather::Day:
                return index < 12 ? Kind::Leaf : (index < 28 ? Kind::Mote : Kind::None);
            default:
                return Kind::None;
        }
    }
    switch (weather) {
        case Weather::Rain:
            return index < 260 ? Kind::Rain : (index < 300 ? Kind::Leaf : Kind::Mote);
        case Weather::Snow:
            return index < 280 ? Kind::Snow : Kind::Mote;
        case Weather::Night:
            return index < 36 ? Kind::Leaf : (index < 150 ? Kind::Firefly : Kind::Mote);
        case Weather::Day:
            return index < 120 ? Kind::Leaf : (index < 200 ? Kind::Mote : Kind::None);
        default:
            return Kind::None;
    }
}

static void Respawn(Particle& part, Kind kind, float cx, float cy, float cz, bool fill) {
    float ang = RandRange(0.0f, 6.2831853f);
    float radius = fill ? RandRange(30.0f, kReach) : RandRange(kReach * 0.72f, kReach);
    float ySpan = (kind == Kind::Rain || kind == Kind::Snow) ? 460.0f : 260.0f;
    float yBase = (kind == Kind::Rain || kind == Kind::Snow) ? 40.0f : -30.0f;
    part.x = cx + std::sin(ang) * radius;
    part.z = cz + std::cos(ang) * radius;
    part.y = cy + yBase + Rand01() * ySpan;
    part.kind = kind;
    part.spin = RandRange(0.0f, 6.2831853f);
    part.spinRate = RandRange(-0.18f, 0.18f);
    part.phase = RandRange(0.0f, 6.2831853f);
    part.tint = static_cast<uint8_t>(Rand01() * 4.0f);
    part.alive = true;
    part.vx = 0.0f;
    part.vy = 0.0f;
    part.vz = 0.0f;
    switch (kind) {
        case Kind::Leaf:
            part.size = RandRange(8.0f, 13.0f);
            part.vy = RandRange(-0.35f, 0.08f);
            break;
        case Kind::Mote:
            part.size = RandRange(0.35f, 0.7f);
            part.vy = RandRange(-0.04f, 0.08f);
            break;
        case Kind::Firefly:
            part.size = RandRange(0.7f, 1.05f);
            part.vy = 0.0f;
            break;
        case Kind::Rain:
            part.size = RandRange(7.0f, 13.0f);
            part.vy = RandRange(-22.0f, -16.0f);
            break;
        case Kind::Snow:
            part.size = RandRange(0.7f, 1.3f);
            part.vy = RandRange(-2.4f, -1.1f);
            break;
        case Kind::None:
            break;
    }
}

static void Simulate(PlayState* play, const Vec3f& eye, float windX, float windZ, float windSpeed, Weather weather,
                     bool town) {
    float frames = static_cast<float>(play->gameplayFrames);
    float gust = 0.55f + 0.45f * std::sin(frames * 0.017f);
    gust += 0.25f * std::sin(frames * 0.006f + 1.7f);
    if (gust < 0.2f) {
        gust = 0.2f;
    }
    float push = (0.12f + windSpeed * 0.012f) * gust;
    if (town) {
        push *= 0.35f;
    }

    for (int i = 0; i < kCount; i++) {
        Particle& part = sParts[i];
        Kind want = KindFor(i, weather, town);
        if (want == Kind::None) {
            part.alive = false;
            continue;
        }
        if (!part.alive || part.kind != want) {
            Respawn(part, want, eye.x, eye.y, eye.z, true);
        }

        float flutter = std::sin(frames * 0.11f + part.phase);
        switch (part.kind) {
            case Kind::None:
                break;
            case Kind::Leaf:
                part.vx += windX * push + flutter * 0.05f;
                part.vz += windZ * push + std::cos(frames * 0.09f + part.phase) * 0.05f;
                part.vy += -0.045f + flutter * 0.06f;
                part.spin += part.spinRate + windSpeed * 0.002f;
                break;
            case Kind::Mote:
                part.vx += windX * push * 0.35f;
                part.vz += windZ * push * 0.35f;
                part.vy += std::sin(frames * 0.05f + part.phase) * 0.02f;
                break;
            case Kind::Firefly:
                part.vx += std::sin(frames * 0.04f + part.phase) * 0.08f;
                part.vz += std::cos(frames * 0.033f + part.phase) * 0.08f;
                part.vy += std::sin(frames * 0.07f + part.phase * 2.0f) * 0.04f;
                part.vx *= 0.92f;
                part.vy *= 0.92f;
                part.vz *= 0.92f;
                break;
            case Kind::Rain:
                part.vx = windX * (1.4f + windSpeed * 0.03f);
                part.vz = windZ * (1.4f + windSpeed * 0.03f);
                if (part.vy > -14.0f) {
                    part.vy = -16.0f;
                }
                break;
            case Kind::Snow:
                part.vx += windX * push * 0.5f + flutter * 0.03f;
                part.vz += windZ * push * 0.5f;
                part.vy += -0.02f;
                if (part.vy < -2.8f) {
                    part.vy = -2.8f;
                }
                part.spin += 0.02f;
                break;
        }

        if (part.kind != Kind::Rain && part.kind != Kind::Firefly) {
            part.vx *= 0.985f;
            part.vz *= 0.985f;
            part.vy *= 0.99f;
        }

        part.x += part.vx;
        part.y += part.vy;
        part.z += part.vz;

        float dx = part.x - eye.x;
        float dy = part.y - eye.y;
        float dz = part.z - eye.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        bool fellThrough = part.y < eye.y - 90.0f && part.kind != Kind::Firefly;
        bool tooHigh = part.y > eye.y + 560.0f;
        if (dist > kReach || fellThrough || tooHigh) {
            Respawn(part, want, eye.x, eye.y, eye.z, false);
        }
    }
}

static void Billboard(float cx, float cy, float cz, float px, float py, float pz, float& rx, float& ry, float& rz,
                      float& ux, float& uy, float& uz) {
    float vx = cx - px;
    float vy = cy - py;
    float vz = cz - pz;
    float len = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (len < 0.001f) {
        rx = 1.0f;
        ry = 0.0f;
        rz = 0.0f;
        ux = 0.0f;
        uy = 1.0f;
        uz = 0.0f;
        return;
    }
    vx /= len;
    vy /= len;
    vz /= len;
    rx = vz;
    ry = 0.0f;
    rz = -vx;
    float rlen = std::sqrt(rx * rx + rz * rz);
    if (rlen < 0.001f) {
        rx = 1.0f;
        rz = 0.0f;
    } else {
        rx /= rlen;
        rz /= rlen;
    }
    ux = vy * rz - vz * ry;
    uy = vz * rx - vx * rz;
    uz = vx * ry - vy * rx;
}

static void Disc(float x, float y, float z, float rx, float ry, float rz, float ux, float uy, float uz, float radius,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t coreA, uint8_t rimA, const Vec3f& origin) {
    constexpr int kSeg = 8;
    size_t base = sVerts.size();
    sVerts.push_back(ColorVertex(x - origin.x, y - origin.y, z - origin.z, r, g, b, coreA));
    for (int i = 0; i < kSeg; i++) {
        float t = static_cast<float>(i) / static_cast<float>(kSeg) * 6.2831853f;
        float c = std::cos(t);
        float s = std::sin(t);
        sVerts.push_back(ColorVertex(x + (rx * c + ux * s) * radius - origin.x, y + (ry * c + uy * s) * radius - origin.y,
                                     z + (rz * c + uz * s) * radius - origin.z, r, g, b, rimA));
    }
    sDl.push_back(gsSPVertex(reinterpret_cast<uintptr_t>(&sVerts[base]), kSeg + 1, 0));
    for (int i = 0; i < kSeg; i++) {
        sDl.push_back(gsSP1Triangle(0, 1 + i, 1 + ((i + 1) % kSeg), 0));
    }
}

static void Quad(float x, float y, float z, float rx, float ry, float rz, float ux, float uy, float uz, float w,
                 float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, const Vec3f& origin) {
    size_t base = sVerts.size();
    sVerts.push_back(ColorVertex(x - rx * w - ux * h - origin.x, y - ry * w - uy * h - origin.y,
                                 z - rz * w - uz * h - origin.z, r, g, b, a));
    sVerts.push_back(ColorVertex(x + rx * w - ux * h - origin.x, y + ry * w - uy * h - origin.y,
                                 z + rz * w - uz * h - origin.z, r, g, b, a));
    sVerts.push_back(ColorVertex(x + rx * w + ux * h - origin.x, y + ry * w + uy * h - origin.y,
                                 z + rz * w + uz * h - origin.z, r, g, b, static_cast<uint8_t>(a / 3)));
    sVerts.push_back(ColorVertex(x - rx * w + ux * h - origin.x, y - ry * w + uy * h - origin.y,
                                 z - rz * w + uz * h - origin.z, r, g, b, static_cast<uint8_t>(a / 3)));
    sDl.push_back(gsSPVertex(reinterpret_cast<uintptr_t>(&sVerts[base]), 4, 0));
    sDl.push_back(gsSP1Triangle(0, 1, 2, 0));
    sDl.push_back(gsSP1Triangle(0, 2, 3, 0));
}

static void LeafColor(uint8_t tint, int light, uint8_t& r, uint8_t& g, uint8_t& b) {
    switch (tint) {
        case 1:
            r = 196;
            g = 168;
            b = 64;
            break;
        case 2:
            r = 148;
            g = 92;
            b = 48;
            break;
        case 3:
            r = 176;
            g = 72;
            b = 46;
            break;
        default:
            r = 72;
            g = 150;
            b = 58;
            break;
    }
    r = static_cast<uint8_t>(r * light / 255);
    g = static_cast<uint8_t>(g * light / 255);
    b = static_cast<uint8_t>(b * light / 255);
}

static void Emit(PlayState* play, const Vec3f& eye, const Vec3f& origin, int light) {
    float frames = static_cast<float>(play->gameplayFrames);
    for (const Particle& part : sParts) {
        if (!part.alive) {
            continue;
        }
        float dx = part.x - eye.x;
        float dz = part.z - eye.z;
        float dist = std::sqrt(dx * dx + dz * dz);
        if (dist < 16.0f) {
            continue;
        }
        float fade = 1.0f;
        if (dist > kFadeStart) {
            fade = 1.0f - (dist - kFadeStart) / (kReach - kFadeStart);
        }
        if (fade < 0.04f) {
            continue;
        }
        float rx, ry, rz, ux, uy, uz;
        uint8_t r, g, b, a;
        switch (part.kind) {
            case Kind::Leaf: {
                float c = std::cos(part.spin);
                float s = std::sin(part.spin);
                float tilt = 0.25f + 0.75f * std::fabs(std::sin(part.spin * 0.5f));
                rx = c;
                ry = 0.0f;
                rz = s;
                ux = -s * 0.25f;
                uy = tilt;
                uz = c * 0.25f;
                float nx = ry * uz - rz * uy;
                float ny = rz * ux - rx * uz;
                float nz = rx * uy - ry * ux;
                float nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
                if (nlen > 0.001f) {
                    nx /= nlen;
                    ny /= nlen;
                    nz /= nlen;
                }
                LeafColor(part.tint, light, r, g, b);
                a = static_cast<uint8_t>(fade * 220.0f);
                uint8_t stemR = static_cast<uint8_t>(r * 2 / 3);
                uint8_t stemG = static_cast<uint8_t>(g * 2 / 3);
                uint8_t stemB = static_cast<uint8_t>(b * 2 / 3);
                uint8_t tipR = r + (255 - r) / 5;
                uint8_t tipG = g + (255 - g) / 5;
                uint8_t tipB = b + (255 - b) / 5;
                float len = part.size;
                float wid = len * 0.22f;
                // along, across, curl. Stem and tip pinch in so it is a leaf, not a card.
                const float shape[7][3] = {
                    { 0.02f, 0.0f, 0.08f },  { 0.52f, 0.0f, 0.0f },   { 0.18f, 1.0f, 0.16f },
                    { -0.08f, 0.55f, 0.0f }, { -0.46f, 0.0f, 0.0f }, { -0.08f, -0.55f, 0.0f },
                    { 0.18f, -1.0f, -0.12f },
                };
                size_t base = sVerts.size();
                for (int v = 0; v < 7; v++) {
                    float along = shape[v][0] * len;
                    float across = shape[v][1] * wid;
                    float curl = shape[v][2] * wid;
                    bool tip = v == 1;
                    bool stem = v == 4;
                    sVerts.push_back(ColorVertex(part.x + ux * along + rx * across + nx * curl - origin.x,
                                                 part.y + uy * along + ry * across + ny * curl - origin.y,
                                                 part.z + uz * along + rz * across + nz * curl - origin.z,
                                                 tip ? tipR : (stem ? stemR : r), tip ? tipG : (stem ? stemG : g),
                                                 tip ? tipB : (stem ? stemB : b),
                                                 stem ? static_cast<uint8_t>(a * 3 / 5) : a));
                }
                sDl.push_back(gsSPVertex(reinterpret_cast<uintptr_t>(&sVerts[base]), 7, 0));
                sDl.push_back(gsSP1Triangle(0, 1, 2, 0));
                sDl.push_back(gsSP1Triangle(0, 2, 3, 0));
                sDl.push_back(gsSP1Triangle(0, 3, 4, 0));
                sDl.push_back(gsSP1Triangle(0, 4, 5, 0));
                sDl.push_back(gsSP1Triangle(0, 5, 6, 0));
                sDl.push_back(gsSP1Triangle(0, 6, 1, 0));
                break;
            }
            case Kind::Mote: {
                Billboard(eye.x, eye.y, eye.z, part.x, part.y, part.z, rx, ry, rz, ux, uy, uz);
                r = static_cast<uint8_t>(220 * light / 255);
                g = static_cast<uint8_t>(206 * light / 255);
                b = static_cast<uint8_t>(170 * light / 255);
                a = static_cast<uint8_t>(fade * 110.0f);
                Disc(part.x, part.y, part.z, rx, ry, rz, ux, uy, uz, part.size, r, g, b, a, 0, origin);
                break;
            }
            case Kind::Firefly: {
                Billboard(eye.x, eye.y, eye.z, part.x, part.y, part.z, rx, ry, rz, ux, uy, uz);
                float blink = 0.25f + 0.75f * (0.5f + 0.5f * std::sin(frames * 0.18f + part.phase));
                a = static_cast<uint8_t>(fade * blink * 220.0f);
                Disc(part.x, part.y, part.z, rx, ry, rz, ux, uy, uz, part.size * 3.2f, 120, 150, 50,
                     static_cast<uint8_t>(a / 5), 0, origin);
                Disc(part.x, part.y, part.z, rx, ry, rz, ux, uy, uz, part.size, 255, 245, 150, a,
                     static_cast<uint8_t>(a / 3), origin);
                break;
            }
            case Kind::Rain: {
                float vx = part.vx;
                float vy = part.vy;
                float vz = part.vz;
                float len = std::sqrt(vx * vx + vy * vy + vz * vz);
                if (len < 0.001f) {
                    break;
                }
                vx /= len;
                vy /= len;
                vz /= len;
                float sx = vy * (eye.z - part.z) - vz * (eye.y - part.y);
                float sy = vz * (eye.x - part.x) - vx * (eye.z - part.z);
                float sz = vx * (eye.y - part.y) - vy * (eye.x - part.x);
                float sl = std::sqrt(sx * sx + sy * sy + sz * sz);
                if (sl < 0.001f) {
                    break;
                }
                sx /= sl;
                sy /= sl;
                sz /= sl;
                a = static_cast<uint8_t>(fade * 150.0f);
                Quad(part.x, part.y, part.z, sx, sy, sz, vx, vy, vz, 0.45f, part.size, 170, 186, 205, a, origin);
                break;
            }
            case Kind::Snow: {
                Billboard(eye.x, eye.y, eye.z, part.x, part.y, part.z, rx, ry, rz, ux, uy, uz);
                float tw = 0.75f + 0.25f * std::sin(frames * 0.2f + part.phase);
                a = static_cast<uint8_t>(fade * tw * 210.0f);
                Disc(part.x, part.y, part.z, rx, ry, rz, ux, uy, uz, part.size, 245, 248, 255, a, 0, origin);
                break;
            }
            case Kind::None:
                break;
        }
    }
}

static void DrawAmbientLife() {
    if (!CVarGetInteger(kCvar, 1)) {
        return;
    }
    PlayState* play = gPlayState;
    if (play == nullptr || play->state.gfxCtx == nullptr || IS_PAUSED(&play->pauseCtx)) {
        return;
    }
    Camera* cam = GET_ACTIVE_CAM(play);
    if (cam == nullptr) {
        return;
    }

    Weather weather = CurrentWeather(play);
    if (play->sceneId != sScene) {
        sScene = play->sceneId;
        sReady = false;
    }
    if (weather == Weather::Quiet) {
        sReady = false;
        return;
    }
    if (!sReady) {
        for (Particle& part : sParts) {
            part.alive = false;
        }
        sReady = true;
    }

    float windX = play->envCtx.windDirection.x;
    float windZ = play->envCtx.windDirection.z;
    float windLen = std::sqrt(windX * windX + windZ * windZ);
    if (windLen < 1.0f) {
        windX = 0.85f;
        windZ = 0.53f;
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

    Simulate(play, cam->eye, windX, windZ, windSpeed, weather, InTown(play));

    int amb = (play->envCtx.lightSettings.ambientColor[0] + play->envCtx.lightSettings.ambientColor[1] +
               play->envCtx.lightSettings.ambientColor[2]) /
              3;
    int sun = (play->envCtx.lightSettings.light1Color[0] + play->envCtx.lightSettings.light1Color[1] +
               play->envCtx.lightSettings.light1Color[2]) /
              6;
    int light = amb + sun;
    if (light < 48) {
        light = 48;
    }
    if (light > 255) {
        light = 255;
    }

    sVerts.clear();
    sDl.clear();
    sVerts.reserve(static_cast<size_t>(kCount) * 8);
    sDl.reserve(static_cast<size_t>(kCount) * 6 + 16);

    Vec3f origin;
    origin.x = 0.0f;
    origin.y = 0.0f;
    origin.z = 0.0f;
    bool worldFits = std::fabs(cam->eye.x) < 28000.0f && std::fabs(cam->eye.y) < 28000.0f &&
                     std::fabs(cam->eye.z) < 28000.0f;
    if (!worldFits) {
        origin = cam->eye;
        guTranslate(&sOriginMtx, origin.x, origin.y, origin.z);
    }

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

    Emit(play, cam->eye, origin, light);
    if (sDl.size() <= 8) {
        return;
    }
    sDl.push_back(gsSPEndDisplayList());

    OPEN_DISPS(play->state.gfxCtx);
    Gfx* gfx = POLY_XLU_DISP;
    gSPDisplayList(gfx++, sDl.data());
    POLY_XLU_DISP = gfx;
    CLOSE_DISPS(play->state.gfxCtx);
}

static void RegisterAmbientLife() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnPlayDrawWorldEnd>(DrawAmbientLife);
}

static RegisterShipInitFunc sAmbientLifeInit(RegisterAmbientLife);
