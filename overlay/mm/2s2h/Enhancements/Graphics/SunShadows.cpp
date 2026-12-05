#include "2s2h/ShipInit.hpp"

#include <libultraship/bridge/consolevariablebridge.h>

#include <math.h>

extern "C" {
#include "variables.h"
void gfx_set_sun_shadow_query(bool (*fn)(float dir[3], float focus[3], float* extent));
}

// sunPos is where the game draws the sun. Positive Y is above the horizon.
// The shadow stays up through the day. Cutting it off at a fixed height turned the
// whole scene bright every time the clock crossed that line, faster as time sped up.
bool SunIsHighEnough(PlayState* play) {
    if (play == nullptr || play->envCtx.lightMode != LIGHT_MODE_TIME || play->envCtx.sunDisabled) {
        return false;
    }
    f32 x = play->envCtx.sunPos.x;
    f32 y = play->envCtx.sunPos.y;
    f32 z = play->envCtx.sunPos.z;
    f32 len = sqrtf(x * x + y * y + z * z);
    return len > 1.0f && (y / len) >= 0.04f;
}

static void Normalize3(float v[3]) {
    float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len < 0.0001f) {
        v[0] = 0.0f;
        v[1] = 1.0f;
        v[2] = 0.0f;
        return;
    }
    v[0] /= len;
    v[1] /= len;
    v[2] /= len;
}

static const float kShadowExtent = 2600.0f;

static bool ShadowFocus(PlayState* play, float focus[3]) {
    if (play == nullptr) {
        return false;
    }
    Player* player = GET_PLAYER(play);
    if (player == nullptr) {
        return false;
    }
    focus[0] = player->actor.world.pos.x;
    focus[1] = player->actor.world.pos.y + 40.0f;
    focus[2] = player->actor.world.pos.z;

    // The square used to be centered on Link, so its edge sat just behind him.
    // Slide the center toward the camera and widen it. The light distance stays put.
    Camera* cam = GET_ACTIVE_CAM(play);
    if (cam != nullptr) {
        float dx = cam->eye.x - focus[0];
        float dz = cam->eye.z - focus[2];
        float flat = sqrtf(dx * dx + dz * dz);
        if (flat > 80.0f) {
            float shift = 700.0f;
            if (shift > flat * 0.65f) {
                shift = flat * 0.65f;
            }
            focus[0] += dx / flat * shift;
            focus[2] += dz / flat * shift;
        }
    }
    return true;
}

static bool QuerySunShadow(float dir[3], float focus[3], float* extent) {
    if (extent == nullptr || !SunIsHighEnough(gPlayState) || !ShadowFocus(gPlayState, focus)) {
        return false;
    }

    dir[0] = gPlayState->envCtx.sunPos.x;
    dir[1] = gPlayState->envCtx.sunPos.y;
    dir[2] = gPlayState->envCtx.sunPos.z;
    Normalize3(dir);
    *extent = kShadowExtent;
    return true;
}

// Actors and room pieces the camera culls never reach the shadow pass, so their
// shadows pop with them. Keep a caster whose bounds still overlap the sun map.
extern "C" s32 SunShadows_CasterInMap(PlayState* play, f32 x, f32 y, f32 z, f32 radius) {
    float focus[3];
    float dx;
    float dy;
    float dz;
    float reach;

    if (!CVarGetInteger("gEnhancements.Graphics.SunShadows", 1) || !SunIsHighEnough(play) ||
        !ShadowFocus(play, focus)) {
        return 0;
    }
    if (radius < 0.0f) {
        radius = 0.0f;
    }
    // The map is a square in light space. 1.5 covers that square after it is rotated
    // into world space, plus the caster's own radius.
    reach = (kShadowExtent + radius) * 1.5f;
    dx = x - focus[0];
    dy = y - focus[1];
    dz = z - focus[2];
    return ((dx * dx) + (dy * dy) + (dz * dz)) < (reach * reach);
}

static void RegisterSunShadows() {
    gfx_set_sun_shadow_query(QuerySunShadow);
}

static RegisterShipInitFunc sSunShadowInit(RegisterSunShadows);
