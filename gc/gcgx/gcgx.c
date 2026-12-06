// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gcgx.h"

#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "report.h"

static const char *const SUITE = "gcgx";

// Where the answers come from (docs/families/Graphics.md, "gcgx"): libogc's gx.h and gx.c, the
// SDK the program is built with, for what each call sets (the TEV's combiner, d + ((1 - c) a +
// c b) + bias, times its scale; the swap tables; the copies' sources, destinations, clear and box
// filter; the EFB's stride of 640 pixels; the texture formats' tile sizes, GX_GetTexBufferSize's);
// YAGCD's chapter 17 for the texels' bit fields and CMPR's sub-blocks; devkitPro's gxtexconv, the
// SDK's own encoder, for the bytes' order in a tile (a 4-bit texel's high nibble first, IA8's
// alpha in its high byte, RGBA8's alpha and red pairs then its green and blue pairs, CMPR's
// colours big-endian and its indices from the high bits); ITU-R BT.601 for the XFB's Y'CbCr. A
// channel of n bits stands for v / (2^n - 1) of full scale: a 4-bit or an 8-bit one has one 8-bit
// form, a 3-, 5- or 6-bit one is held within one of it. The CPU reads the EFB as libogc's
// GX_PeekARGB does, a word at 0xc8000000 + y * 4096 + x * 4.

#define GCGX_FIFO_SIZE (256u * 1024u)
// A texture of 16 by 16 texels: two to four tiles across and down, whatever the format
#define GCGX_TEXTURE_SIDE 16u
#define GCGX_TEXTURE_BYTES (GCGX_TEXTURE_SIDE * GCGX_TEXTURE_SIDE * 4u)
#define GCGX_TLUT_ENTRIES 1024u
// The largest copy: 32 by 32 RGBA8 texels
#define GCGX_COPY_BYTES 4096u
#define GCGX_WAIT_MS 50u

// Where each kind of case draws in the EFB (640 by 480 here, of its 528 lines)
#define AREA_X 96
#define AREA_Y 48
#define TEX_X 64
#define TEX_Y 256
#define TEXA_X 96
#define COPY_X 128
#define COPY_Y 320
#define XFB_X 256
#define XFB_Y 320

// Eye-space depths in front of the camera, with libogc's guOrtho from 0 to 10: the farther the
// greater in the Z buffer
#define Z_FAR (-9.0f)
#define Z_MID (-6.0f)
#define Z_NEAR (-2.0f)

typedef struct {
    alignas(32) uint8_t fifo[GCGX_FIFO_SIZE];
    alignas(32) uint8_t texture[GCGX_TEXTURE_BYTES];
    alignas(32) uint16_t tlut[GCGX_TLUT_ENTRIES];
    alignas(32) uint8_t copy[GCGX_COPY_BYTES];
    _Atomic uint32_t finished;
} GcGx;

static GcGx g_gcgx;

/// Each channel's least and greatest right answer: r, g, b, a
typedef struct {
    uint8_t lo[4];
    uint8_t hi[4];
} Want;

/// What a look at many pixels or texels found: how many were looked at, how many were wrong, and
/// the first wrong one
typedef struct {
    size_t checked;
    size_t differ;
    unsigned x;
    unsigned y;
    uint8_t got[4];
    Want want;
} Diff;

static const GXColor BACKGROUND = { 0x12, 0x34, 0x56, 0xff };

static void DrawDone(void) {
    atomic_store_explicit(&g_gcgx.finished, 1u, memory_order_release);
}

/// Sends a draw-done token after what was sent before and waits for the pixel engine's finish
/// interrupt to say it came, GCGX_WAIT_MS at most
static bool Finish(void) {
    atomic_store_explicit(&g_gcgx.finished, 0u, memory_order_relaxed);
    GX_SetDrawDone();
    const uint64_t start = gettime();
    while (atomic_load_explicit(&g_gcgx.finished, memory_order_acquire) == 0u) {
        if (gettime() - start > millisecs_to_ticks(GCGX_WAIT_MS)) {
            return false;
        }
    }
    return true;
}

/// Finish for a case: false, the case failed with the reason, when the token did not come
static bool Drawn(const char *name, CheckTier tier) {
    if (Finish()) {
        return true;
    }
    CHECK_TRUE(SUITE, name, tier, false,
               "the draw-done token did not come back within %u ms: nothing drawn can be read",
               GCGX_WAIT_MS);
    return false;
}

static void Setup(void) {
    // The FIFO's lines out of the data cache, so none written back later lands over a command
    DCFlushRange(g_gcgx.fifo, sizeof(g_gcgx.fifo));
    GX_Init(MEM_K0_TO_K1(g_gcgx.fifo), sizeof(g_gcgx.fifo));
    GX_SetDrawDoneCallback(DrawDone);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    GX_SetViewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
    GX_SetCullMode(GX_CULL_NONE);
    GX_SetDither(GX_FALSE);
    // Every sample point at the pixel's centre (libogc: "otherwise all sample points are
    // centered"); the default vertical filter (gx.c: 21, 22 and 21 sixty-fourths of three lines,
    // which a pattern for a copy is drawn to pass through, Ramp), and no clamp, so it reads the
    // real lines above and below the copy
    GX_SetCopyFilter(GX_FALSE, nullptr, GX_FALSE, nullptr);
    GX_SetCopyClamp(GX_CLAMP_NONE);
    GX_SetCopyClear(BACKGROUND, 0x00ffffffu);
    GX_PokeAlphaRead(GX_READ_FF);
    Mtx44 projection;
    guOrtho(projection, 0.0f, 480.0f, 0.0f, 640.0f, 0.0f, 10.0f);
    GX_LoadProjectionMtx(projection, GX_ORTHOGRAPHIC);
    Mtx identity;
    guMtxIdentity(identity);
    GX_LoadPosMtxImm(identity, GX_PNMTX0);
    GX_SetCurrentMtx(GX_PNMTX0);
    // One vertex for every draw: a position in EFB pixels, a colour and a texture coordinate
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    // The rasterised colour is the vertices' own: no lighting
    GX_SetNumChans(1);
    GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE,
                   GX_AF_NONE);
    GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_InvVtxCache();
    GX_InvalidateTexAll();
}

/// The state every case starts from: one stage passing the rasterised colour, no blending, no
/// depth test, the whole EFB writable
static void Reset(void) {
    GX_SetNumTevStages(1);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GX_SetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_COPY);
    GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetColorUpdate(GX_TRUE);
    GX_SetAlphaUpdate(GX_FALSE);
    GX_SetScissor(0, 0, 640, 480);
}

static void Vertex(float x, float y, float z, GXColor color, float s, float t) {
    GX_Position3f32(x, y, z);
    GX_Color4u8(color.r, color.g, color.b, color.a);
    GX_TexCoord2f32(s, t);
}

/// A rectangle from (x0, y0) to (x1, y1), its texture coordinates 0 to 1 across it
static void Quad(float x0, float y0, float x1, float y1, float z, GXColor color) {
    GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
    Vertex(x0, y0, z, color, 0.0f, 0.0f);
    Vertex(x1, y0, z, color, 1.0f, 0.0f);
    Vertex(x1, y1, z, color, 1.0f, 1.0f);
    Vertex(x0, y1, z, color, 0.0f, 1.0f);
    GX_End();
}

/// Paints a rectangle with a colour and the far depth, whatever was there: a case's clean slate
static void Fill(int x0, int y0, int x1, int y1, GXColor color) {
    GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE);
    Quad((float)x0, (float)y0, (float)x1, (float)y1, Z_FAR, color);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
}

static GXColor Peek(unsigned x, unsigned y) {
    GXColor color;
    GX_PeekARGB((u16)x, (u16)y, &color);
    return color;
}

static Want Exactly(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (Want){ .lo = { r, g, b, a }, .hi = { r, g, b, a } };
}

/// Channel @p channel of @p want: num / den, within @p tol, kept to 0 to 255
static void Around(Want *want, unsigned channel, int32_t num, int32_t den, int32_t tol) {
    int32_t lo = num - tol * den;
    int32_t hi = num + tol * den;
    lo = lo <= 0 ? 0 : (lo + den - 1) / den;
    hi = hi < 0 ? 0 : hi / den;
    want->lo[channel] = (uint8_t)(lo > 255 ? 255 : lo);
    want->hi[channel] = (uint8_t)(hi > 255 ? 255 : hi);
}

/// Channel @p channel of @p want: an n-bit value @p v at full scale, within @p tol
static void Scaled(Want *want, unsigned channel, uint32_t v, unsigned bits, int32_t tol) {
    const int32_t max = (int32_t)((1u << bits) - 1u);
    Around(want, channel, (int32_t)v * 255, max, tol);
}

static void Any(Want *want, unsigned channel) {
    want->lo[channel] = 0;
    want->hi[channel] = 255;
}

/// Looks at one EFB pixel: its red, green and blue against @p want's, or, for @p alpha, each of
/// them against @p want's alpha (a draw whose colour was the texture's alpha)
static void Expect(Diff *diff, unsigned x, unsigned y, const Want *want, bool alpha) {
    const GXColor color = Peek(x, y);
    const uint8_t got[3] = { color.r, color.g, color.b };
    bool right = true;
    for (unsigned c = 0; c < 3u; ++c) {
        const unsigned w = alpha ? 3u : c;
        right = right && got[c] >= want->lo[w] && got[c] <= want->hi[w];
    }
    ++diff->checked;
    if (right) {
        return;
    }
    if (diff->differ++ == 0u) {
        diff->x = x;
        diff->y = y;
        memcpy(diff->got, got, sizeof(got));
        diff->got[3] = 0;
        diff->want = *want;
        if (alpha) {
            for (unsigned c = 0; c < 3u; ++c) {
                diff->want.lo[c] = want->lo[3];
                diff->want.hi[c] = want->hi[3];
            }
        }
    }
}

/// A case's verdict from what @p diff found
static void Verdict(const char *name, CheckTier tier, const Diff *diff, const char *what) {
    CHECK_TRUE(SUITE, name, tier, diff->checked > 0u && diff->differ == 0u,
               "%zu of %zu %s differ; the first, at (%u,%u), is %02x%02x%02x where %02x%02x%02x "
               "to %02x%02x%02x is right",
               diff->differ, diff->checked, what, diff->x, diff->y, diff->got[0], diff->got[1],
               diff->got[2], diff->want.lo[0], diff->want.lo[1], diff->want.lo[2], diff->want.hi[0],
               diff->want.hi[1], diff->want.hi[2]);
}

/// A well-mixed 32-bit number from a texel's place and a channel's key: a texture whose texels all
/// differ in some channel, so a texel read from the wrong place shows
static uint32_t Mix(uint32_t x, uint32_t y, uint32_t key) {
    uint32_t h = x * 0x9e3779b1u ^ y * 0x85ebca77u ^ key * 0xc2b2ae3du;
    h ^= h >> 15;
    h *= 0x27d4eb2fu;
    h ^= h >> 13;
    return h;
}

// --- Drawing -------------------------------------------------------------------------------

static void DrawDoneToken(void) {
    static const char *const NAME =
        "a draw-done token sent after a draw comes back as the pixel engine's finish interrupt";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    Fill(AREA_X, AREA_Y, AREA_X + 16, AREA_Y + 16, BACKGROUND);
    const bool done = Finish();
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, done, "no finish interrupt within %u ms of the token",
               GCGX_WAIT_MS);
}

// The triangle of the triangle cases: a right angle at (100, 60), legs of 120 pixels
#define TRI_X 100
#define TRI_Y 60
#define TRI_LEG 120

/// Where a pixel's centre lies against the triangle, in half pixels: 1 inside by more than a
/// pixel, -1 outside by more than a pixel, 0 near an edge (not judged)
static int TriangleSide(unsigned x, unsigned y) {
    const int u = (int)(2u * x + 1u) - 2 * TRI_X;
    const int v = (int)(2u * y + 1u) - 2 * TRI_Y;
    // The hypotenuse is u + v = 2 * TRI_LEG; 4 half pixels of u + v are 1.4 pixels from it
    if (u >= 4 && v >= 4 && u + v <= 2 * TRI_LEG - 4) {
        return 1;
    }
    if (u <= -2 || v <= -2 || u + v >= 2 * TRI_LEG + 4) {
        return -1;
    }
    return 0;
}

static void TriangleFlat(void) {
    static const char *const NAME =
        "a triangle of one colour covers every pixel whose centre is inside it and none whose "
        "centre is outside";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    Fill(TRI_X - 16, TRI_Y - 16, TRI_X + TRI_LEG + 16, TRI_Y + TRI_LEG + 16, BACKGROUND);
    const GXColor color = { 0xc8, 0x64, 0x32, 0xff };
    GX_Begin(GX_TRIANGLES, GX_VTXFMT0, 3);
    Vertex(TRI_X, TRI_Y, Z_NEAR, color, 0.0f, 0.0f);
    Vertex(TRI_X + TRI_LEG, TRI_Y, Z_NEAR, color, 0.0f, 0.0f);
    Vertex(TRI_X, TRI_Y + TRI_LEG, Z_NEAR, color, 0.0f, 0.0f);
    GX_End();
    if (!Drawn(NAME, CHECK_EXACT)) {
        return;
    }
    const Want inside = Exactly(color.r, color.g, color.b, 0xff);
    const Want outside = Exactly(BACKGROUND.r, BACKGROUND.g, BACKGROUND.b, 0xff);
    Diff diff = {};
    for (unsigned y = TRI_Y - 8; y < TRI_Y + TRI_LEG + 8; ++y) {
        for (unsigned x = TRI_X - 8; x < TRI_X + TRI_LEG + 8; ++x) {
            const int side = TriangleSide(x, y);
            if (side != 0) {
                Expect(&diff, x, y, side > 0 ? &inside : &outside, false);
            }
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "pixels");
}

static void RectangleCoverage(void) {
    static const char *const NAME =
        "a rectangle whose edges lie on pixel boundaries covers exactly the pixels between them";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    const int x0 = AREA_X + 8;
    const int y0 = AREA_Y + 8;
    const int x1 = x0 + 64;
    const int y1 = y0 + 40;
    Fill(x0 - 8, y0 - 8, x1 + 8, y1 + 8, BACKGROUND);
    const GXColor color = { 0x3c, 0xb4, 0x78, 0xff };
    Quad((float)x0, (float)y0, (float)x1, (float)y1, Z_NEAR, color);
    if (!Drawn(NAME, CHECK_EXACT)) {
        return;
    }
    const Want inside = Exactly(color.r, color.g, color.b, 0xff);
    const Want outside = Exactly(BACKGROUND.r, BACKGROUND.g, BACKGROUND.b, 0xff);
    Diff diff = {};
    for (int y = y0 - 8; y < y1 + 8; ++y) {
        for (int x = x0 - 8; x < x1 + 8; ++x) {
            const bool in = x >= x0 && x < x1 && y >= y0 && y < y1;
            Expect(&diff, (unsigned)x, (unsigned)y, in ? &inside : &outside, false);
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "pixels");
}

static void TriangleGouraud(void) {
    static const char *const NAME =
        "a triangle of red, green and blue corners gives each pixel inside it the corners' colours "
        "weighted by its centre's place, within 3";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    Fill(TRI_X - 16, TRI_Y - 16, TRI_X + TRI_LEG + 16, TRI_Y + TRI_LEG + 16, BACKGROUND);
    GX_Begin(GX_TRIANGLES, GX_VTXFMT0, 3);
    Vertex(TRI_X, TRI_Y, Z_NEAR, (GXColor){ 0xff, 0, 0, 0xff }, 0.0f, 0.0f);
    Vertex(TRI_X + TRI_LEG, TRI_Y, Z_NEAR, (GXColor){ 0, 0xff, 0, 0xff }, 0.0f, 0.0f);
    Vertex(TRI_X, TRI_Y + TRI_LEG, Z_NEAR, (GXColor){ 0, 0, 0xff, 0xff }, 0.0f, 0.0f);
    GX_End();
    if (!Drawn(NAME, CHECK_BOUND)) {
        return;
    }
    // The weights in 240ths: green's the centre's distance right of the right angle over the leg,
    // blue's below it, red's the rest
    Diff diff = {};
    for (unsigned y = TRI_Y; y < TRI_Y + TRI_LEG; ++y) {
        for (unsigned x = TRI_X; x < TRI_X + TRI_LEG; ++x) {
            if (TriangleSide(x, y) <= 0) {
                continue;
            }
            const int32_t green = (int32_t)(2u * x + 1u) - 2 * TRI_X;
            const int32_t blue = (int32_t)(2u * y + 1u) - 2 * TRI_Y;
            const int32_t red = 2 * TRI_LEG - green - blue;
            Want want = Exactly(0, 0, 0, 0xff);
            Around(&want, 0, red * 255, 2 * TRI_LEG, 3);
            Around(&want, 1, green * 255, 2 * TRI_LEG, 3);
            Around(&want, 2, blue * 255, 2 * TRI_LEG, 3);
            Expect(&diff, x, y, &want, false);
        }
    }
    Verdict(NAME, CHECK_BOUND, &diff, "pixels");
}

static void DepthTest(void) {
    static const char *const NAME =
        "with the depth test LEQUAL the nearer of two rectangles shows where they overlap, "
        "whichever came first; with ALWAYS the later one does";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    Fill(AREA_X, AREA_Y, AREA_X + 192, AREA_Y + 64, BACKGROUND);
    const GXColor red = { 0xff, 0, 0, 0xff };
    const GXColor blue = { 0, 0, 0xff, 0xff };
    // Three pairs side by side, each 64 pixels: near then far, far then near, both with LEQUAL;
    // near then far with ALWAYS. Each pair's rectangles overlap in its middle 16 columns.
    for (int pair = 0; pair < 3; ++pair) {
        const float x = (float)(AREA_X + 64 * pair);
        const float y = (float)AREA_Y;
        GX_SetZMode(GX_TRUE, pair == 2 ? GX_ALWAYS : GX_LEQUAL, GX_TRUE);
        if (pair == 1) {
            Quad(x + 24.0f, y, x + 64.0f, y + 64.0f, Z_MID, blue);
            Quad(x, y, x + 40.0f, y + 64.0f, Z_NEAR, red);
        } else {
            Quad(x, y, x + 40.0f, y + 64.0f, Z_NEAR, red);
            Quad(x + 24.0f, y, x + 64.0f, y + 64.0f, Z_MID, blue);
        }
    }
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    if (!Drawn(NAME, CHECK_EXACT)) {
        return;
    }
    const Want want_red = Exactly(0xff, 0, 0, 0xff);
    const Want want_blue = Exactly(0, 0, 0xff, 0xff);
    Diff diff = {};
    for (unsigned pair = 0; pair < 3u; ++pair) {
        for (unsigned y = AREA_Y; y < AREA_Y + 64u; y += 4u) {
            for (unsigned dx = 0; dx < 64u; ++dx) {
                const unsigned x = AREA_X + 64u * pair + dx;
                const bool overlap = dx >= 24u && dx < 40u;
                const bool red_shows = dx < 24u || (overlap && pair != 2u);
                Expect(&diff, x, y, red_shows ? &want_red : &want_blue, false);
            }
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "pixels");
}

static void Scissor(void) {
    static const char *const NAME =
        "a draw changes only the pixels inside the scissor rectangle";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    Fill(AREA_X, AREA_Y, AREA_X + 64, AREA_Y + 48, BACKGROUND);
    GX_SetScissor(AREA_X + 14, AREA_Y + 10, 20, 12);
    const GXColor color = { 0x9a, 0xbc, 0xde, 0xff };
    Quad((float)AREA_X, (float)AREA_Y, (float)(AREA_X + 64), (float)(AREA_Y + 48), Z_NEAR, color);
    GX_SetScissor(0, 0, 640, 480);
    if (!Drawn(NAME, CHECK_EXACT)) {
        return;
    }
    const Want inside = Exactly(color.r, color.g, color.b, 0xff);
    const Want outside = Exactly(BACKGROUND.r, BACKGROUND.g, BACKGROUND.b, 0xff);
    Diff diff = {};
    for (unsigned y = AREA_Y; y < AREA_Y + 48u; ++y) {
        for (unsigned x = AREA_X; x < AREA_X + 64u; ++x) {
            const bool in =
                x >= AREA_X + 14u && x < AREA_X + 34u && y >= AREA_Y + 10u && y < AREA_Y + 22u;
            Expect(&diff, x, y, in ? &inside : &outside, false);
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "pixels");
}

static void LogicXor(void) {
    static const char *const NAME =
        "the blender's logic operation XOR leaves each pixel's colour XOR the fragment's";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    Fill(AREA_X, AREA_Y, AREA_X + 32, AREA_Y + 32, BACKGROUND);
    GX_SetBlendMode(GX_BM_LOGIC, GX_BL_ONE, GX_BL_ZERO, GX_LO_XOR);
    const GXColor color = { 0xf0, 0x0f, 0xaa, 0xff };
    Quad((float)(AREA_X + 8), (float)(AREA_Y + 8), (float)(AREA_X + 24), (float)(AREA_Y + 24),
         Z_NEAR, color);
    if (!Drawn(NAME, CHECK_EXACT)) {
        return;
    }
    const Want want = Exactly(BACKGROUND.r ^ color.r, BACKGROUND.g ^ color.g,
                              BACKGROUND.b ^ color.b, 0xff);
    Diff diff = {};
    for (unsigned y = AREA_Y + 8u; y < AREA_Y + 24u; ++y) {
        for (unsigned x = AREA_X + 8u; x < AREA_X + 24u; ++x) {
            Expect(&diff, x, y, &want, false);
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "pixels");
}

static void BlendAlpha(void) {
    static const char *const NAME =
        "blending by the source's alpha and its inverse keeps the fragment where its alpha is "
        "255 and the pixel where it is 0";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    Fill(AREA_X, AREA_Y, AREA_X + 48, AREA_Y + 32, BACKGROUND);
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    const GXColor opaque = { 0x80, 0x40, 0x20, 0xff };
    const GXColor clear = { 0x20, 0x40, 0x80, 0x00 };
    Quad((float)AREA_X, (float)AREA_Y, (float)(AREA_X + 16), (float)(AREA_Y + 32), Z_NEAR, opaque);
    Quad((float)(AREA_X + 32), (float)AREA_Y, (float)(AREA_X + 48), (float)(AREA_Y + 32), Z_NEAR,
         clear);
    if (!Drawn(NAME, CHECK_EXACT)) {
        return;
    }
    const Want source = Exactly(opaque.r, opaque.g, opaque.b, 0xff);
    const Want pixel = Exactly(BACKGROUND.r, BACKGROUND.g, BACKGROUND.b, 0xff);
    Diff diff = {};
    for (unsigned y = AREA_Y; y < AREA_Y + 32u; ++y) {
        for (unsigned x = AREA_X; x < AREA_X + 48u; ++x) {
            Expect(&diff, x, y, x < AREA_X + 16u ? &source : &pixel, false);
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "pixels");
}

static void AlphaTest(void) {
    static const char *const NAME =
        "the alpha test GREATER 128 writes a fragment of alpha 200 and drops one of alpha 100";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    Fill(AREA_X, AREA_Y, AREA_X + 48, AREA_Y + 16, BACKGROUND);
    GX_SetAlphaCompare(GX_GREATER, 128, GX_AOP_AND, GX_ALWAYS, 0);
    const GXColor kept = { 0x11, 0xee, 0x77, 200 };
    const GXColor dropped = { 0xee, 0x11, 0x77, 100 };
    Quad((float)AREA_X, (float)AREA_Y, (float)(AREA_X + 16), (float)(AREA_Y + 16), Z_NEAR, kept);
    Quad((float)(AREA_X + 32), (float)AREA_Y, (float)(AREA_X + 48), (float)(AREA_Y + 16), Z_NEAR,
         dropped);
    if (!Drawn(NAME, CHECK_EXACT)) {
        return;
    }
    const Want written = Exactly(kept.r, kept.g, kept.b, 0xff);
    const Want pixel = Exactly(BACKGROUND.r, BACKGROUND.g, BACKGROUND.b, 0xff);
    Diff diff = {};
    for (unsigned y = AREA_Y; y < AREA_Y + 16u; ++y) {
        for (unsigned x = AREA_X; x < AREA_X + 48u; ++x) {
            Expect(&diff, x, y, x < AREA_X + 16u ? &written : &pixel, false);
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "pixels");
}

// --- The texture environment ----------------------------------------------------------------

typedef struct {
    const char *name;
    void (*setup)(void);
    GXColor vertex;
    Want want;
    CheckTier tier;
} TevCase;

static void Registers(GXColor c0, GXColor c1) {
    GX_SetTevColor(GX_TEVREG0, c0);
    GX_SetTevColor(GX_TEVREG1, c1);
}

/// Stage @p stage's colour: d + ((1 - c) a + c b), then @p bias, @p scale and the clamp, into PREV
static void ColorStage(uint8_t stage, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t op,
                       uint8_t bias, uint8_t scale) {
    GX_SetTevColorIn(stage, a, b, c, d);
    GX_SetTevColorOp(stage, op, bias, scale, GX_TRUE, GX_TEVPREV);
}

static void TevRegister(void) {
    Registers((GXColor){ 0x31, 0x62, 0x93, 0xff }, (GXColor){ 0, 0, 0, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_1);
}

static void TevAdd(void) {
    Registers((GXColor){ 0x40, 0x50, 0x60, 0xff }, (GXColor){ 0x11, 0x22, 0x33, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_C1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_1);
}

static void TevPickB(void) {
    Registers((GXColor){ 10, 20, 30, 0xff }, (GXColor){ 200, 150, 100, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_C0, GX_CC_C1, GX_CC_ONE, GX_CC_ZERO, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_1);
}

static void TevPickA(void) {
    Registers((GXColor){ 10, 20, 30, 0xff }, (GXColor){ 200, 150, 100, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_C0, GX_CC_C1, GX_CC_ZERO, GX_CC_ZERO, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_1);
}

static void TevSub(void) {
    Registers((GXColor){ 100, 50, 200, 0xff }, (GXColor){ 30, 80, 200, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_C1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0, GX_TEV_SUB, GX_TB_ZERO,
               GX_CS_SCALE_1);
}

static void TevScale2(void) {
    Registers((GXColor){ 100, 200, 30, 0xff }, (GXColor){ 0, 0, 0, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_2);
}

static void TevScale4(void) {
    Registers((GXColor){ 40, 70, 10, 0xff }, (GXColor){ 0, 0, 0, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_4);
}

static void TevDivide2(void) {
    Registers((GXColor){ 100, 50, 10, 0xff }, (GXColor){ 0, 0, 0, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_DIVIDE_2);
}

static void TevAddHalf(void) {
    Registers((GXColor){ 10, 100, 200, 0xff }, (GXColor){ 0, 0, 0, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0, GX_TEV_ADD,
               GX_TB_ADDHALF, GX_CS_SCALE_1);
}

static void TevSubHalf(void) {
    Registers((GXColor){ 200, 100, 10, 0xff }, (GXColor){ 0, 0, 0, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0, GX_TEV_ADD,
               GX_TB_SUBHALF, GX_CS_SCALE_1);
}

static void TevHalf(void) {
    Registers((GXColor){ 0, 100, 200, 0xff }, (GXColor){ 100, 200, 250, 0xff });
    ColorStage(GX_TEVSTAGE0, GX_CC_C0, GX_CC_C1, GX_CC_HALF, GX_CC_ZERO, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_1);
}

/// A stage after the first, reading the rasterised colour, its alpha passed on
static void LaterStage(uint8_t stage) {
    GX_SetTevOrder(stage, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GX_SetTevSwapMode(stage, GX_TEV_SWAP0, GX_TEV_SWAP0);
    GX_SetTevAlphaIn(stage, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
    GX_SetTevAlphaOp(stage, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
}

static void TevTwoStages(void) {
    Registers((GXColor){ 0x10, 0x20, 0x30, 0xff }, (GXColor){ 0x01, 0x02, 0x03, 0xff });
    GX_SetNumTevStages(2);
    GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_C1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0);
    GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVREG2);
    LaterStage(GX_TEVSTAGE1);
    ColorStage(GX_TEVSTAGE1, GX_CC_RASC, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C2, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_1);
}

static void TevSixteen(void) {
    GX_SetTevKColor(GX_KCOLOR0, (GXColor){ 1, 2, 3, 0xff });
    GX_SetTevKColor(GX_KCOLOR1, (GXColor){ 4, 5, 6, 0xff });
    GX_SetTevKColor(GX_KCOLOR2, (GXColor){ 7, 8, 9, 0xff });
    GX_SetTevKColor(GX_KCOLOR3, (GXColor){ 10, 11, 12, 0xff });
    GX_SetNumTevStages(16);
    for (uint8_t stage = GX_TEVSTAGE0; stage <= GX_TEVSTAGE15; ++stage) {
        if (stage != GX_TEVSTAGE0) {
            LaterStage(stage);
        }
        GX_SetTevKColorSel(stage, (uint8_t)(GX_TEV_KCSEL_K0 + (stage & 3u)));
        ColorStage(stage, GX_CC_KONST, GX_CC_ZERO, GX_CC_ZERO,
                   stage == GX_TEVSTAGE0 ? GX_CC_ZERO : GX_CC_CPREV, GX_TEV_ADD, GX_TB_ZERO,
                   GX_CS_SCALE_1);
    }
}

static void TevAlphaAsColor(void) {
    Registers((GXColor){ 0, 0, 0, 0x5a }, (GXColor){ 0, 0, 0, 0xff });
    GX_SetNumTevStages(2);
    GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
    GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    LaterStage(GX_TEVSTAGE1);
    ColorStage(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_APREV, GX_TEV_ADD,
               GX_TB_ZERO, GX_CS_SCALE_1);
}

static void TevSwap(void) {
    GX_SetTevSwapModeTable(GX_TEV_SWAP1, GX_CH_BLUE, GX_CH_RED, GX_CH_GREEN, GX_CH_ALPHA);
    GX_SetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP1, GX_TEV_SWAP0);
    ColorStage(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC, GX_TEV_ADD, GX_TB_ZERO,
               GX_CS_SCALE_1);
}

#define WANT(r, g, b) { .lo = { r, g, b, 0 }, .hi = { r, g, b, 255 } }
#define WANT_RANGE(rl, rh, gl, gh, bl, bh) { .lo = { rl, gl, bl, 0 }, .hi = { rh, gh, bh, 255 } }

static const TevCase TEV_CASES[] = {
    { "a TEV stage whose d is register 0 and whose a, b and c are zero gives register 0",
      TevRegister, { 0xff, 0xff, 0xff, 0xff }, WANT(0x31, 0x62, 0x93), CHECK_EXACT },
    { "a TEV stage adds d and a when c is zero", TevAdd, { 0, 0, 0, 0xff }, WANT(0x51, 0x72, 0x93),
      CHECK_EXACT },
    { "a TEV stage whose c is one gives b", TevPickB, { 0, 0, 0, 0xff }, WANT(200, 150, 100),
      CHECK_EXACT },
    { "a TEV stage whose c is zero gives a", TevPickA, { 0, 0, 0, 0xff }, WANT(10, 20, 30),
      CHECK_EXACT },
    { "a TEV stage that subtracts clamps a negative channel to 0", TevSub, { 0, 0, 0, 0xff },
      WANT(70, 0, 0), CHECK_EXACT },
    { "a TEV stage that scales by 2 clamps a channel past 255 to 255", TevScale2, { 0, 0, 0, 0xff },
      WANT(200, 255, 60), CHECK_EXACT },
    { "a TEV stage that scales by 4 clamps a channel past 255 to 255", TevScale4, { 0, 0, 0, 0xff },
      WANT(160, 255, 40), CHECK_EXACT },
    { "a TEV stage that divides by 2 halves an even channel", TevDivide2, { 0, 0, 0, 0xff },
      WANT(50, 25, 5), CHECK_EXACT },
    { "a TEV stage's bias of +0.5 adds 127.5 or 128 and clamps at 255", TevAddHalf,
      { 0, 0, 0, 0xff }, WANT_RANGE(137, 138, 227, 228, 255, 255), CHECK_BOUND },
    { "a TEV stage's bias of -0.5 takes 127.5 or 128 away and clamps at 0", TevSubHalf,
      { 0, 0, 0, 0xff }, WANT_RANGE(72, 73, 0, 0, 0, 0), CHECK_BOUND },
    { "a TEV stage whose c is one half gives the mean of a and b, within 1", TevHalf,
      { 0, 0, 0, 0xff }, WANT_RANGE(49, 51, 149, 151, 224, 226), CHECK_BOUND },
    { "a TEV stage's result written to register 2 is read by the next stage", TevTwoStages,
      { 0x40, 0x40, 0x40, 0xff }, WANT(0x51, 0x62, 0x73), CHECK_EXACT },
    { "sixteen TEV stages each add their constant colour, K0 to K3 in turn", TevSixteen,
      { 0, 0, 0, 0xff }, WANT(88, 104, 120), CHECK_EXACT },
    { "a TEV stage's alpha is read as a colour by the next stage through APREV", TevAlphaAsColor,
      { 0, 0, 0, 0xff }, WANT(0x5a, 0x5a, 0x5a), CHECK_EXACT },
    { "a TEV swap table entry of blue, red, green reorders the rasterised colour", TevSwap,
      { 0x11, 0x22, 0x33, 0xff }, WANT(0x33, 0x11, 0x22), CHECK_EXACT },
};

static void RunTevCase(const TevCase *tev) {
    if (!ReportStart(SUITE, tev->name)) {
        return;
    }
    Reset();
    Fill(AREA_X, AREA_Y, AREA_X + 16, AREA_Y + 16, BACKGROUND);
    tev->setup();
    Quad((float)AREA_X, (float)AREA_Y, (float)(AREA_X + 16), (float)(AREA_Y + 16), Z_NEAR,
         tev->vertex);
    if (!Drawn(tev->name, tev->tier)) {
        return;
    }
    Diff diff = {};
    for (unsigned y = AREA_Y; y < AREA_Y + 16u; ++y) {
        for (unsigned x = AREA_X; x < AREA_X + 16u; ++x) {
            Expect(&diff, x, y, &tev->want, false);
        }
    }
    Verdict(tev->name, tev->tier, &diff, "pixels");
}

// --- Textures --------------------------------------------------------------------------------

/// The byte where texel (x, y)'s tile starts, in a texture GCGX_TEXTURE_SIDE wide whose tiles are
/// @p tw by @p th texels of @p bytes
static size_t TileStart(unsigned x, unsigned y, unsigned tw, unsigned th, unsigned bytes) {
    return ((size_t)(y / th) * (GCGX_TEXTURE_SIDE / tw) + x / tw) * bytes;
}

static void Put16(size_t offset, uint16_t value) {
    g_gcgx.texture[offset] = (uint8_t)(value >> 8);
    g_gcgx.texture[offset + 1u] = (uint8_t)value;
}

/// The texture lookup table's entry @p e: an IA8 halfword, its alpha in the high byte
static uint16_t TlutEntry(uint32_t e) {
    return (uint16_t)((Mix(e, 0, 8) & 0xffu) << 8 | (Mix(e, 0, 7) & 0xffu));
}

static Want TlutWant(uint32_t e) {
    const uint16_t entry = TlutEntry(e);
    const uint8_t i = (uint8_t)entry;
    return Exactly(i, i, i, (uint8_t)(entry >> 8));
}

typedef enum {
    FORMAT_I4,
    FORMAT_I8,
    FORMAT_IA4,
    FORMAT_IA8,
    FORMAT_RGB565,
    FORMAT_RGB5A3,
    FORMAT_RGBA8,
    FORMAT_CI4,
    FORMAT_CI8,
    FORMAT_CI14,
    FORMAT_CMPR,
} Format;

/// Writes texel (x, y) of @p format into the texture and says what it must read as
static Want Encode(Format format, unsigned x, unsigned y) {
    Want want = Exactly(0, 0, 0, 0xff);
    const uint32_t m1 = Mix(x, y, 1);
    const uint32_t m2 = Mix(x, y, 2);
    const uint32_t m3 = Mix(x, y, 3);
    const uint32_t m4 = Mix(x, y, 4);
    switch (format) {
    case FORMAT_I4:
    case FORMAT_CI4: {
        const uint32_t v = m1 & 15u;
        const size_t at = TileStart(x, y, 8, 8, 32) + (y % 8u) * 4u + (x % 8u) / 2u;
        g_gcgx.texture[at] = (uint8_t)((x % 2u) == 0u ? (g_gcgx.texture[at] & 0x0fu) | v << 4
                                                      : (g_gcgx.texture[at] & 0xf0u) | v);
        if (format == FORMAT_CI4) {
            return TlutWant(v);
        }
        Scaled(&want, 0, v, 4, 0);
        Scaled(&want, 1, v, 4, 0);
        Scaled(&want, 2, v, 4, 0);
        // No document says what an intensity texture's alpha is
        Any(&want, 3);
        return want;
    }
    case FORMAT_I8:
    case FORMAT_CI8: {
        const uint32_t v = m1 & 0xffu;
        g_gcgx.texture[TileStart(x, y, 8, 4, 32) + (y % 4u) * 8u + x % 8u] = (uint8_t)v;
        if (format == FORMAT_CI8) {
            return TlutWant(v);
        }
        want = Exactly((uint8_t)v, (uint8_t)v, (uint8_t)v, 0);
        Any(&want, 3);
        return want;
    }
    case FORMAT_IA4: {
        const uint32_t i = m1 & 15u;
        const uint32_t a = m2 & 15u;
        g_gcgx.texture[TileStart(x, y, 8, 4, 32) + (y % 4u) * 8u + x % 8u] = (uint8_t)(a << 4 | i);
        for (unsigned c = 0; c < 3u; ++c) {
            Scaled(&want, c, i, 4, 0);
        }
        Scaled(&want, 3, a, 4, 0);
        return want;
    }
    case FORMAT_IA8: {
        const uint8_t i = (uint8_t)m1;
        const uint8_t a = (uint8_t)m2;
        Put16(TileStart(x, y, 4, 4, 32) + ((y % 4u) * 4u + x % 4u) * 2u, (uint16_t)(a << 8 | i));
        return Exactly(i, i, i, a);
    }
    case FORMAT_RGB565: {
        const uint32_t r = m1 & 31u;
        const uint32_t g = m2 & 63u;
        const uint32_t b = m3 & 31u;
        Put16(TileStart(x, y, 4, 4, 32) + ((y % 4u) * 4u + x % 4u) * 2u,
              (uint16_t)(r << 11 | g << 5 | b));
        Scaled(&want, 0, r, 5, 1);
        Scaled(&want, 1, g, 6, 1);
        Scaled(&want, 2, b, 5, 1);
        want.lo[3] = want.hi[3] = 0xff;
        return want;
    }
    case FORMAT_RGB5A3: {
        const size_t at = TileStart(x, y, 4, 4, 32) + ((y % 4u) * 4u + x % 4u) * 2u;
        if ((m4 & 1u) != 0u) {
            // The top bit set: five bits each of red, green and blue, opaque
            const uint32_t r = m1 & 31u;
            const uint32_t g = m2 & 31u;
            const uint32_t b = m3 & 31u;
            Put16(at, (uint16_t)(0x8000u | r << 10 | g << 5 | b));
            Scaled(&want, 0, r, 5, 1);
            Scaled(&want, 1, g, 5, 1);
            Scaled(&want, 2, b, 5, 1);
            want.lo[3] = want.hi[3] = 0xff;
        } else {
            // The top bit clear: three bits of alpha, four each of red, green and blue
            const uint32_t a = (m4 >> 1) & 7u;
            const uint32_t r = m1 & 15u;
            const uint32_t g = m2 & 15u;
            const uint32_t b = m3 & 15u;
            Put16(at, (uint16_t)(a << 12 | r << 8 | g << 4 | b));
            Scaled(&want, 0, r, 4, 0);
            Scaled(&want, 1, g, 4, 0);
            Scaled(&want, 2, b, 4, 0);
            Scaled(&want, 3, a, 3, 1);
        }
        return want;
    }
    case FORMAT_RGBA8: {
        const uint8_t r = (uint8_t)m1;
        const uint8_t g = (uint8_t)m2;
        const uint8_t b = (uint8_t)m3;
        const uint8_t a = (uint8_t)m4;
        const size_t at = TileStart(x, y, 4, 4, 64) + ((y % 4u) * 4u + x % 4u) * 2u;
        g_gcgx.texture[at] = a;
        g_gcgx.texture[at + 1u] = r;
        g_gcgx.texture[at + 32u] = g;
        g_gcgx.texture[at + 33u] = b;
        return Exactly(r, g, b, a);
    }
    case FORMAT_CI14: {
        // The index's low ten bits name an entry of the 1024 the table holds; the halfword's top
        // two bits are not the index's
        const uint32_t index = m1 & 1023u;
        Put16(TileStart(x, y, 4, 4, 32) + ((y % 4u) * 4u + x % 4u) * 2u,
              (uint16_t)((m2 & 3u) << 14 | index));
        return TlutWant(index);
    }
    case FORMAT_CMPR:
        break;
    }
    return want;
}

// CMPR's colours: one channel or more full, the others empty, so the two stored colours read
// the same whatever a 5- or 6-bit channel's 8-bit form is
static const uint16_t CMPR_COLORS[7] = { 0xf800u, 0x07e0u, 0x001fu, 0xffffu,
                                         0xf81fu, 0x07ffu, 0xffe0u };

/// Writes the CMPR block @p block (16 in the texture: four tiles of four) and says what each
/// texel of it must read as. An even block keeps four colours (its first colour greater than its
/// second, black), an odd one three and transparency (black first).
static void EncodeCmprBlock(unsigned block, Want wants[GCGX_TEXTURE_SIDE][GCGX_TEXTURE_SIDE]) {
    const unsigned tile = block / 4u;
    const unsigned sub = block % 4u;
    const unsigned x0 = (tile % 2u) * 8u + (sub % 2u) * 4u;
    const unsigned y0 = (tile / 2u) * 8u + (sub / 2u) * 4u;
    const uint16_t color = CMPR_COLORS[block % 7u];
    const bool four = (block % 2u) == 0u;
    const size_t at = (size_t)tile * 32u + sub * 8u;
    const uint16_t c0 = four ? color : 0u;
    const uint16_t c1 = four ? 0u : color;
    Put16(at, c0);
    Put16(at + 2u, c1);
    // Which of red, green and blue the colour has
    const bool has[3] = { (color & 0xf800u) != 0u, (color & 0x07e0u) != 0u,
                          (color & 0x001fu) != 0u };
    for (unsigned row = 0; row < 4u; ++row) {
        uint8_t indices = 0;
        for (unsigned col = 0; col < 4u; ++col) {
            const unsigned index = (col * 3u + row * 5u + block) & 3u;
            indices = (uint8_t)(indices | index << (6u - 2u * col));
            Want want = Exactly(0, 0, 0, 0xff);
            for (unsigned c = 0; c < 3u; ++c) {
                if (!has[c]) {
                    continue;
                }
                // The colour's full channel against black: the stored colours exactly; in four
                // colours the third nearer the first and the fourth nearer the second (YAGCD: a
                // third of the way), in three the third their mean within 2
                const uint8_t full_lo[4] = { four ? 255 : 0, four ? 0 : 255, four ? 128 : 126,
                                             four ? 1 : 0 };
                const uint8_t full_hi[4] = { four ? 255 : 0, four ? 0 : 255, four ? 254 : 129,
                                             four ? 127 : 255 };
                want.lo[c] = full_lo[index];
                want.hi[c] = full_hi[index];
            }
            if (!four && index == 3u) {
                // Three colours: the fourth is transparent
                want = Exactly(0, 0, 0, 0);
                Any(&want, 0);
                Any(&want, 1);
                Any(&want, 2);
            }
            wants[y0 + row][x0 + col] = want;
        }
        g_gcgx.texture[at + 4u + row] = indices;
    }
}

typedef struct {
    const char *name;
    Format format;
    uint8_t gx;
    CheckTier tier;
} TextureCase;

static const TextureCase TEXTURE_CASES[] = {
    { "an I4 texture's texels, 8 by 8 to a tile, the even column in the high nibble, read as "
      "their intensity times 17",
      FORMAT_I4, GX_TF_I4, CHECK_EXACT },
    { "an I8 texture's texels, 8 by 4 to a tile, read as their intensity", FORMAT_I8, GX_TF_I8,
      CHECK_EXACT },
    { "an IA4 texture's texels, alpha in the high nibble, read as intensity and alpha times 17",
      FORMAT_IA4, GX_TF_IA4, CHECK_EXACT },
    { "an IA8 texture's texels, 4 by 4 to a tile, alpha in the high byte, read as their intensity "
      "and alpha",
      FORMAT_IA8, GX_TF_IA8, CHECK_EXACT },
    { "an RGB565 texture's texels read as their channels at full scale, within 1, and opaque",
      FORMAT_RGB565, GX_TF_RGB565, CHECK_BOUND },
    { "an RGB5A3 texture's texels read as RGB555 and opaque with the top bit set, as alpha 3 and "
      "RGB444 without it, within 1",
      FORMAT_RGB5A3, GX_TF_RGB5A3, CHECK_BOUND },
    { "an RGBA8 texture's texels, alpha and red in a tile's first 32 bytes and green and blue in "
      "its second, read as their channels",
      FORMAT_RGBA8, GX_TF_RGBA8, CHECK_EXACT },
    { "a CI4 texture's indices, 8 by 8 to a tile, read as their IA8 table entries", FORMAT_CI4,
      GX_TF_CI4, CHECK_EXACT },
    { "a CI8 texture's indices, 8 by 4 to a tile, read as their IA8 table entries", FORMAT_CI8,
      GX_TF_CI8, CHECK_EXACT },
    { "a CI14X2 texture's indices, the halfword's low 14 bits, read as their IA8 table entries",
      FORMAT_CI14, GX_TF_CI14, CHECK_EXACT },
    { "a CMPR texture's four 4 by 4 blocks to a tile, in reading order, read as their colours, "
      "the third and fourth between the first two, transparent in a block of three",
      FORMAT_CMPR, GX_TF_CMPR, CHECK_BOUND },
};

static void RunTextureCase(const TextureCase *tex) {
    if (!ReportStart(SUITE, tex->name)) {
        return;
    }
    Want wants[GCGX_TEXTURE_SIDE][GCGX_TEXTURE_SIDE];
    memset(g_gcgx.texture, 0, sizeof(g_gcgx.texture));
    if (tex->format == FORMAT_CMPR) {
        for (unsigned block = 0; block < 16u; ++block) {
            EncodeCmprBlock(block, wants);
        }
    } else {
        for (unsigned y = 0; y < GCGX_TEXTURE_SIDE; ++y) {
            for (unsigned x = 0; x < GCGX_TEXTURE_SIDE; ++x) {
                wants[y][x] = Encode(tex->format, x, y);
            }
        }
    }
    DCFlushRange(g_gcgx.texture, sizeof(g_gcgx.texture));
    GXTexObj object;
    const bool indexed =
        tex->format == FORMAT_CI4 || tex->format == FORMAT_CI8 || tex->format == FORMAT_CI14;
    if (indexed) {
        for (uint32_t e = 0; e < GCGX_TLUT_ENTRIES; ++e) {
            g_gcgx.tlut[e] = TlutEntry(e);
        }
        DCFlushRange(g_gcgx.tlut, sizeof(g_gcgx.tlut));
        // libogc's default regions: GX_TLUT0 holds 256 entries, GX_BIGTLUT0 1024
        const bool big = tex->format == FORMAT_CI14;
        const uint32_t name = big ? GX_BIGTLUT0 : GX_TLUT0;
        GXTlutObj tlut;
        GX_InitTlutObj(&tlut, g_gcgx.tlut, GX_TL_IA8, (u16)(big ? GCGX_TLUT_ENTRIES : 256u));
        GX_LoadTlut(&tlut, name);
        GX_InitTexObjCI(&object, g_gcgx.texture, GCGX_TEXTURE_SIDE, GCGX_TEXTURE_SIDE, tex->gx,
                        GX_CLAMP, GX_CLAMP, GX_FALSE, name);
    } else {
        GX_InitTexObj(&object, g_gcgx.texture, GCGX_TEXTURE_SIDE, GCGX_TEXTURE_SIDE, tex->gx,
                      GX_CLAMP, GX_CLAMP, GX_FALSE);
    }
    GX_InitTexObjFilterMode(&object, GX_NEAR, GX_NEAR);
    GX_LoadTexObj(&object, GX_TEXMAP0);
    GX_InvalidateTexAll();
    Reset();
    Fill(TEX_X, TEX_Y, TEXA_X + 16, TEX_Y + 16, BACKGROUND);
    // Drawn twice at one texel a pixel: the texture's colour, then its alpha as a grey
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
    Quad((float)TEX_X, (float)TEX_Y, (float)(TEX_X + 16), (float)(TEX_Y + 16), Z_NEAR,
         (GXColor){ 0, 0, 0, 0xff });
    GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXA);
    Quad((float)TEXA_X, (float)TEX_Y, (float)(TEXA_X + 16), (float)(TEX_Y + 16), Z_NEAR,
         (GXColor){ 0, 0, 0, 0xff });
    if (!Drawn(tex->name, tex->tier)) {
        return;
    }
    Diff diff = {};
    for (unsigned y = 0; y < GCGX_TEXTURE_SIDE; ++y) {
        for (unsigned x = 0; x < GCGX_TEXTURE_SIDE; ++x) {
            Expect(&diff, TEX_X + x, TEX_Y + y, &wants[y][x], false);
            Expect(&diff, TEXA_X + x, TEX_Y + y, &wants[y][x], true);
        }
    }
    Verdict(tex->name, tex->tier, &diff, "texels (colour, then alpha 32 pixels right)");
}

// --- Copies ----------------------------------------------------------------------------------

/// The ramp a texture copy's cases draw: each channel linear down a column, so a vertical filter
/// whose taps sum to 64 gives each line back, and every 2 by 2 mean a whole number
static GXColor Ramp(int x, int y) {
    return (GXColor){ (uint8_t)(16 * x), (uint8_t)(8 * y + 40), (uint8_t)(250 - 12 * x - 4 * y),
                      0xff };
}

/// Draws the ramp over 16 columns from COPY_X, and from a line above COPY_Y to a line below its
/// sixteenth, one pixel a rectangle
static void DrawRamp(void) {
    for (int y = -1; y <= 16; ++y) {
        GX_Begin(GX_QUADS, GX_VTXFMT0, 64);
        for (int x = 0; x < 16; ++x) {
            const GXColor color = Ramp(x, y);
            const float x0 = (float)(COPY_X + x);
            const float y0 = (float)(COPY_Y + y);
            Vertex(x0, y0, Z_NEAR, color, 0.0f, 0.0f);
            Vertex(x0 + 1.0f, y0, Z_NEAR, color, 0.0f, 0.0f);
            Vertex(x0 + 1.0f, y0 + 1.0f, Z_NEAR, color, 0.0f, 0.0f);
            Vertex(x0, y0 + 1.0f, Z_NEAR, color, 0.0f, 0.0f);
        }
        GX_End();
    }
}

/// The copy's destination filled with 0xa5 and out of the data cache before the copy
static void ClearCopy(void) {
    memset(g_gcgx.copy, 0xa5, sizeof(g_gcgx.copy));
    DCFlushRange(g_gcgx.copy, sizeof(g_gcgx.copy));
}

/// A texture copy of the EFB from (x, y), @p w by @p h pixels, in @p format, halved by the box
/// filter for @p mipmap, into the copy buffer; false when the draw-done token did not come
static bool CopyTexture(const char *name, unsigned x, unsigned y, unsigned w, unsigned h,
                        uint32_t format, bool mipmap, bool clear) {
    ClearCopy();
    GX_SetTexCopySrc((u16)x, (u16)y, (u16)w, (u16)h);
    GX_SetTexCopyDst((u16)(mipmap ? w / 2u : w), (u16)(mipmap ? h / 2u : h), format,
                     mipmap ? GX_TRUE : GX_FALSE);
    GX_CopyTex(g_gcgx.copy, clear ? GX_TRUE : GX_FALSE);
    GX_PixModeSync();
    if (!Drawn(name, CHECK_EXACT)) {
        return false;
    }
    DCInvalidateRange(g_gcgx.copy, sizeof(g_gcgx.copy));
    return true;
}

/// Looks at one copied texel's red, green and blue
static void ExpectTexel(Diff *diff, unsigned x, unsigned y, const uint8_t got[3],
                        const Want *want) {
    bool right = true;
    for (unsigned c = 0; c < 3u; ++c) {
        right = right && got[c] >= want->lo[c] && got[c] <= want->hi[c];
    }
    ++diff->checked;
    if (!right && diff->differ++ == 0u) {
        diff->x = x;
        diff->y = y;
        memcpy(diff->got, got, 3);
        diff->want = *want;
    }
}

/// Copied texel (x, y) of an RGBA8 copy @p w texels wide: red, green, blue
static void Rgba8Texel(unsigned x, unsigned y, unsigned w, uint8_t out[3]) {
    const size_t at = ((size_t)(y / 4u) * (w / 4u) + x / 4u) * 64u + ((y % 4u) * 4u + x % 4u) * 2u;
    out[0] = g_gcgx.copy[at + 1u];
    out[1] = g_gcgx.copy[at + 32u];
    out[2] = g_gcgx.copy[at + 33u];
}

static void CopyClear(void) {
    static const char *const NAME =
        "a texture copy that clears copies the pixels first, then leaves the copy-clear colour "
        "in exactly the rectangle it copied";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    const GXColor before = { 0x55, 0x66, 0x77, 0xff };
    const GXColor cleared = { 0x0f, 0x1e, 0x2d, 0xff };
    Fill(COPY_X - 8, COPY_Y - 8, COPY_X + 40, COPY_Y + 40, before);
    GX_SetCopyClear(cleared, 0x00ffffffu);
    const bool copied = CopyTexture(NAME, COPY_X, COPY_Y, 32, 32, GX_TF_RGBA8, false, true);
    GX_SetCopyClear(BACKGROUND, 0x00ffffffu);
    if (!copied) {
        return;
    }
    const Want old = Exactly(before.r, before.g, before.b, 0xff);
    const Want clear = Exactly(cleared.r, cleared.g, cleared.b, 0xff);
    Diff diff = {};
    for (unsigned y = 0; y < 32u; ++y) {
        for (unsigned x = 0; x < 32u; ++x) {
            uint8_t got[3];
            Rgba8Texel(x, y, 32, got);
            ExpectTexel(&diff, x, y, got, &old);
        }
    }
    for (unsigned y = COPY_Y - 8u; y < COPY_Y + 40u; ++y) {
        for (unsigned x = COPY_X - 8u; x < COPY_X + 40u; ++x) {
            const bool in = x >= COPY_X && x < COPY_X + 32u && y >= COPY_Y && y < COPY_Y + 32u;
            Expect(&diff, x, y, in ? &clear : &old, false);
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "texels of the copy, then pixels of the EFB,");
}

static void CopyRgba8(void) {
    static const char *const NAME =
        "an RGBA8 texture copy holds each pixel's red in its tile's first 32 bytes after the "
        "alpha, and its green and blue in the second";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    DrawRamp();
    if (!CopyTexture(NAME, COPY_X, COPY_Y, 16, 16, GX_TF_RGBA8, false, false)) {
        return;
    }
    Diff diff = {};
    for (unsigned y = 0; y < 16u; ++y) {
        for (unsigned x = 0; x < 16u; ++x) {
            const GXColor ramp = Ramp((int)x, (int)y);
            const Want want = Exactly(ramp.r, ramp.g, ramp.b, 0xff);
            uint8_t got[3];
            Rgba8Texel(x, y, 16, got);
            ExpectTexel(&diff, x, y, got, &want);
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "texels");
}

static void CopyRgb565(void) {
    static const char *const NAME =
        "an RGB565 texture copy keeps a colour that RGB565 holds exactly as its 5, 6 and 5 bits";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    // A column a colour, each channel's 8 bits its 5 or 6 bits repeated: the high bits of it and
    // any rounding of it to 5 or 6 bits give the same
    uint16_t columns[16];
    for (unsigned x = 0; x < 16u; ++x) {
        const uint32_t r = Mix(x, 0, 11) & 31u;
        const uint32_t g = Mix(x, 0, 12) & 63u;
        const uint32_t b = Mix(x, 0, 13) & 31u;
        columns[x] = (uint16_t)(r << 11 | g << 5 | b);
        const GXColor color = { (uint8_t)(r << 3 | r >> 2), (uint8_t)(g << 2 | g >> 4),
                                (uint8_t)(b << 3 | b >> 2), 0xff };
        Quad((float)(COPY_X + (int)x), (float)(COPY_Y - 4), (float)(COPY_X + (int)x + 1),
             (float)(COPY_Y + 20), Z_NEAR, color);
    }
    if (!CopyTexture(NAME, COPY_X, COPY_Y, 16, 16, GX_TF_RGB565, false, false)) {
        return;
    }
    size_t differ = 0;
    size_t first = 0;
    uint16_t got_first = 0;
    for (unsigned y = 0; y < 16u; ++y) {
        for (unsigned x = 0; x < 16u; ++x) {
            const size_t at = TileStart(x, y, 4, 4, 32) + ((y % 4u) * 4u + x % 4u) * 2u;
            const uint16_t got = (uint16_t)(g_gcgx.copy[at] << 8 | g_gcgx.copy[at + 1u]);
            if (got != columns[x] && differ++ == 0u) {
                first = y * 16u + x;
                got_first = got;
            }
        }
    }
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, differ == 0u,
               "%zu of 256 texels differ; the first, (%zu,%zu), is %04x where %04x is right",
               differ, first % 16u, first / 16u, got_first, columns[first % 16u]);
}

static void CopyChannels(void) {
    static const char *const NAME =
        "R8, G8 and B8 texture copies each hold one channel of every pixel, 8 by 4 to a tile";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    DrawRamp();
    static const uint32_t FORMATS[3] = { GX_CTF_R8, GX_CTF_G8, GX_CTF_B8 };
    Diff diff = {};
    for (unsigned c = 0; c < 3u; ++c) {
        if (!CopyTexture(NAME, COPY_X, COPY_Y, 16, 16, FORMATS[c], false, false)) {
            return;
        }
        for (unsigned y = 0; y < 16u; ++y) {
            for (unsigned x = 0; x < 16u; ++x) {
                const GXColor ramp = Ramp((int)x, (int)y);
                const uint8_t channel[3] = { ramp.r, ramp.g, ramp.b };
                // The texel's byte in all three places, against the channel in its own
                const size_t at = TileStart(x, y, 8, 4, 32) + (y % 4u) * 8u + x % 8u;
                const uint8_t byte = g_gcgx.copy[at];
                Want want = Exactly(0, 0, 0, 0xff);
                Any(&want, 0);
                Any(&want, 1);
                Any(&want, 2);
                want.lo[c] = want.hi[c] = channel[c];
                const uint8_t got[3] = { byte, byte, byte };
                ExpectTexel(&diff, x + 16u * c, y, got, &want);
            }
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "texels (R8's at x 0-15, G8's 16-31, B8's 32-47)");
}

static void CopyBoxFilter(void) {
    static const char *const NAME =
        "a texture copy with the box filter halves the picture, each texel the mean of its 2 by "
        "2 pixels";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    DrawRamp();
    if (!CopyTexture(NAME, COPY_X, COPY_Y, 16, 16, GX_TF_RGBA8, true, false)) {
        return;
    }
    Diff diff = {};
    for (unsigned y = 0; y < 8u; ++y) {
        for (unsigned x = 0; x < 8u; ++x) {
            // The ramp's 2 by 2 mean: its value at the block's centre
            const Want want = Exactly((uint8_t)(32u * x + 8u), (uint8_t)(16u * y + 44u),
                                      (uint8_t)(242u - 24u * x - 8u * y), 0xff);
            uint8_t got[3];
            Rgba8Texel(x, y, 8, got);
            ExpectTexel(&diff, x, y, got, &want);
        }
    }
    Verdict(NAME, CHECK_EXACT, &diff, "texels");
}

/// The swing of BT.601's Y' an XFB copy used: 16 to 235, or 0 to 255
typedef enum {
    SWING_STUDIO,
    SWING_FULL,
    SWING_NEITHER,
} Swing;

static void CopyXfb(void) {
    static const char *const NAME =
        "a display copy writes Y'CbCr 4:2:2 pairs, Y0 Cb Y1 Cr, one line of the EFB a line: "
        "black, grey and white at one BT.601 swing with no colour, red with Cr high and Cb low";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Reset();
    // Four stripes of 16 columns, flat down each so the copy's vertical filter keeps them
    static const GXColor STRIPES[4] = {
        { 0, 0, 0, 0xff },
        { 0xff, 0xff, 0xff, 0xff },
        { 0x80, 0x80, 0x80, 0xff },
        { 0xff, 0, 0, 0xff },
    };
    for (int s = 0; s < 4; ++s) {
        Quad((float)(XFB_X + 16 * s), (float)(XFB_Y - 4), (float)(XFB_X + 16 * s + 16),
             (float)(XFB_Y + 20), Z_NEAR, STRIPES[s]);
    }
    ClearCopy();
    GX_SetDispCopySrc(XFB_X, XFB_Y, 64, 16);
    GX_SetDispCopyDst(64, 16);
    GX_SetDispCopyYScale(1.0f);
    GX_SetDispCopyGamma(GX_GM_1_0);
    GX_CopyDisp(g_gcgx.copy, GX_FALSE);
    GX_PixModeSync();
    if (!Drawn(NAME, CHECK_BOUND)) {
        return;
    }
    DCInvalidateRange(g_gcgx.copy, sizeof(g_gcgx.copy));
    // Black's Y' says the swing; each stripe judged by the pairs a pair or more from its edges
    const uint8_t black = g_gcgx.copy[4];
    const Swing swing = black <= 1u ? SWING_FULL : (black >= 15u && black <= 17u ? SWING_STUDIO
                                                                                 : SWING_NEITHER);
    static const uint8_t Y_LO[2][3] = { { 15, 234, 125 }, { 0, 254, 127 } };
    static const uint8_t Y_HI[2][3] = { { 17, 236, 127 }, { 1, 255, 129 } };
    size_t differ = 0;
    size_t checked = 0;
    char first[96] = "";
    for (unsigned line = 0; line < 16u; ++line) {
        for (unsigned pair = 0; pair < 32u; ++pair) {
            const unsigned stripe = pair / 8u;
            if (pair % 8u == 0u || pair % 8u == 7u) {
                continue;
            }
            const uint8_t *const p = &g_gcgx.copy[line * 128u + pair * 4u];
            bool right;
            if (stripe < 3u) {
                const unsigned s = swing == SWING_FULL ? 1u : 0u;
                right = swing != SWING_NEITHER && p[0] >= Y_LO[s][stripe] &&
                        p[0] <= Y_HI[s][stripe] && p[2] >= Y_LO[s][stripe] &&
                        p[2] <= Y_HI[s][stripe] && p[1] >= 127u && p[1] <= 129u && p[3] >= 127u &&
                        p[3] <= 129u;
            } else {
                // Red: Y' 76 (full) to 82 (studio), Cb 85 to 91, Cr 240 to 255, held loosely
                right = p[0] >= 74u && p[0] <= 84u && p[2] >= 74u && p[2] <= 84u && p[1] <= 100u &&
                        p[3] >= 230u;
            }
            ++checked;
            if (!right && differ++ == 0u) {
                snprintf(first, sizeof(first), "line %u, pixels %u and %u: %02x %02x %02x %02x",
                         line, pair * 2u, pair * 2u + 1u, p[0], p[1], p[2], p[3]);
            }
        }
    }
    // Nothing past the sixteenth line
    size_t past = 0;
    for (size_t i = 16u * 128u; i < 18u * 128u; ++i) {
        past += g_gcgx.copy[i] != 0xa5u ? 1u : 0u;
    }
    CHECK_TRUE(SUITE, NAME, CHECK_BOUND, differ == 0u && past == 0u,
               "black's Y' %u (%s); %zu of %zu pairs differ%s%s; %zu bytes written past line 16",
               black, swing == SWING_FULL ? "full swing" : swing == SWING_STUDIO ? "studio swing"
                                                                                 : "neither swing",
               differ, checked, differ != 0u ? ", the first at " : "", first, past);
}

void RunGcGx(void) {
    Setup();
    DrawDoneToken();
    TriangleFlat();
    RectangleCoverage();
    TriangleGouraud();
    DepthTest();
    Scissor();
    LogicXor();
    BlendAlpha();
    AlphaTest();
    for (size_t i = 0; i < sizeof(TEV_CASES) / sizeof(TEV_CASES[0]); ++i) {
        RunTevCase(&TEV_CASES[i]);
    }
    for (size_t i = 0; i < sizeof(TEXTURE_CASES) / sizeof(TEXTURE_CASES[0]); ++i) {
        RunTextureCase(&TEXTURE_CASES[i]);
    }
    CopyClear();
    CopyRgba8();
    CopyRgb565();
    CopyChannels();
    CopyBoxFilter();
    CopyXfb();
}
