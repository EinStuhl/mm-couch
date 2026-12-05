#include "2s2h/Enhancements/Graphics/FriendMoon.h"

#include <math.h>
#include <stb_image.h>

extern "C" {
#include "variables.h"
}

#include "friend_moon_png.inc"

// The vanilla moon is a crater texture with the eyes, brows, and teeth modeled
// on top. This draws a sphere of the same radius and paints one photo across
// the face, so those features are not left sticking out of the picture.
// +Z is the front, matching object_fall, and the photo's center sits there.

static constexpr int kSlices = 31;
static constexpr int kRow = kSlices + 1;
static constexpr int kStacks = 40;
static constexpr int kRows = kStacks + 1;
static constexpr float kRadius = 5000.0f;
static constexpr int kTex = 768;
static constexpr float kPi = 3.14159265358979323846f;

static Vtx sVerts[kRows * kRow];
static bool sVertsReady = false;
static u8* sPixels = nullptr;

static void FriendMoon_BuildVerts(void) {
    for (int stack = 0; stack < kRows; stack++) {
        float vNorm = (float)stack / (float)kStacks;
        float lat = (0.5f - vNorm) * kPi;
        float y = sinf(lat) * kRadius;
        float ring = cosf(lat) * kRadius;

        for (int slice = 0; slice < kRow; slice++) {
            float lon = ((float)slice / (float)kSlices) * (2.0f * kPi) - kPi;
            float x = sinf(lon) * ring;
            float z = cosf(lon) * ring;
            float len = sqrtf(x * x + y * y + z * z);
            if (len < 1.0f) {
                len = 1.0f;
            }

            // Orthographic unwrap: the inscribed circle of the texture is the
            // disk you see looking at the moon, so the portrait is not pinched
            // toward the poles the way a spherical unwrap would pinch it.
            float u = 0.5f + (x / len) * 0.5f;
            float v = 0.5f - (y / len) * 0.5f;
            if (u < 0.0f) {
                u = 0.0f;
            } else if (u > 1.0f) {
                u = 1.0f;
            }
            if (v < 0.0f) {
                v = 0.0f;
            } else if (v > 1.0f) {
                v = 1.0f;
            }

            Vtx* vtx = &sVerts[stack * kRow + slice];
            vtx->v.ob[0] = (s16)lrintf(x);
            vtx->v.ob[1] = (s16)lrintf(y);
            vtx->v.ob[2] = (s16)lrintf(z);
            vtx->v.flag = 0;
            vtx->v.tc[0] = (s16)lrintf(u * (float)kTex * 32.0f);
            vtx->v.tc[1] = (s16)lrintf(v * (float)kTex * 32.0f);
            // Lighting is off for this draw. White shade keeps the photo at
            // the brightness baked into the texture.
            vtx->v.cn[0] = 255;
            vtx->v.cn[1] = 255;
            vtx->v.cn[2] = 255;
            vtx->v.cn[3] = 255;
        }
    }
    sVertsReady = true;
}

static u8* FriendMoon_Pixels(void) {
    if (sPixels == nullptr) {
        int width = 0;
        int height = 0;
        int components = 0;
        sPixels = stbi_load_from_memory(gFriendMoonPng, (int)gFriendMoonPngSize, &width, &height, &components, 4);
    }
    return sPixels;
}

extern "C" void FriendMoon_Draw(PlayState* play) {
    u8* pixels = FriendMoon_Pixels();
    if (pixels == nullptr) {
        return;
    }
    if (!sVertsReady) {
        FriendMoon_BuildVerts();
    }

    OPEN_DISPS(play->state.gfxCtx);

    // Scene lights would multiply the portrait by a night-time gray. The
    // roundness is already in the texture. Put lighting back afterwards so
    // the next actor still inherits the usual opaque setup.
    // Culling stays off so the portrait is visible even if a band's winding
    // faces inward. The moon is a closed shell, so the extra side is hidden
    // behind the one you are looking at.
    gSPClearGeometryMode(POLY_OPA_DISP++, G_LIGHTING | G_CULL_BACK);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
    gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);

    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetTextureImage(POLY_OPA_DISP++, G_IM_FMT_RGBA, G_IM_SIZ_32b, kTex, pixels);
    gDPSetTile(POLY_OPA_DISP++, G_IM_FMT_RGBA, G_IM_SIZ_32b, 0, 0, G_TX_LOADTILE, 0, G_TX_CLAMP, G_TX_NOMASK,
               G_TX_NOLOD, G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD);
    gDPLoadSync(POLY_OPA_DISP++);
    // Two display commands. The wide load is what lets a 768 texture through;
    // the ordinary load block tops out at 4095 texels.
    gDPLoadBlockWide(POLY_OPA_DISP, G_TX_LOADTILE, 0, 0, kTex * kTex - 1, 0);
    POLY_OPA_DISP += 2;
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetTile(POLY_OPA_DISP++, G_IM_FMT_RGBA, G_IM_SIZ_32b, (kTex * 4) / 8, 0, G_TX_RENDERTILE, 0, G_TX_CLAMP,
               G_TX_NOMASK, G_TX_NOLOD, G_TX_CLAMP, G_TX_NOMASK, G_TX_NOLOD);
    gDPSetTileSize(POLY_OPA_DISP++, G_TX_RENDERTILE, 0, 0, (kTex - 1) << G_TEXTURE_IMAGE_FRAC,
                   (kTex - 1) << G_TEXTURE_IMAGE_FRAC);

    for (int stack = 0; stack < kStacks; stack++) {
        gSPVertex(POLY_OPA_DISP++, (uintptr_t)&sVerts[stack * kRow], kRow * 2, 0);
        for (int slice = 0; slice < kSlices; slice++) {
            int topL = slice;
            int topR = slice + 1;
            int botL = kRow + slice;
            int botR = kRow + slice + 1;
            // Counter-clockwise when viewed from outside the sphere.
            gSP2Triangles(POLY_OPA_DISP++, topL, botL, botR, 0, topL, botR, topR, 0);
        }
    }

    gSPSetGeometryMode(POLY_OPA_DISP++, G_LIGHTING | G_CULL_BACK);

    CLOSE_DISPS(play->state.gfxCtx);
}
