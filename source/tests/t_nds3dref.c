// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>

#include "../check.h"
#include "../nds3dref.h"
#include "../ndscaptureref.h"
#include "../report.h"
#include "tests.h"

// The DS 3D rendering suite's model against dots worked out by hand from GBATEK, over the suite's
// own scenes, and the screens of machines that have a rule wrong. Colours in the comments are red,
// green and blue, 5 bits each. The unique palette's entry n is (n * 0x1D35 + 0x0421) & 0x7FFF. The
// texel at s, t of a paletted texture is made from v = s + 3 t + 5 (s >> 3) + 11 (t >> 3): v & 3,
// v & 15 or (9 v) & 255. The scenes' colours: the rear plane 5,13,21; pink 29,1,9; green 13,25,1;
// base 9,29,1.

static const char *const SUITE = "reference";

#define REAR 0x55A5u
#define PINK 0x243Du
#define GREEN 0x072Du
#define BASE 0x07A9u
#define FOG 0x17ADu
#define SOLID 31u

/// Dots taken over the whole screen where every one would take a DS too long: each remainder by 8
/// across and by 6 down among them, so every part of a texel.
#define STEP_X 7u
#define STEP_Y 5u

typedef struct {
    Nds3dCaseId id;
    uint32_t scene;
    uint32_t x;
    uint32_t y;
    uint16_t colour;
    uint8_t alpha;
} Dot;

static const Nds3dScene *SceneOf(Nds3dCaseId id, uint32_t scene) {
    return &Nds3dCaseOf(id)->scenes[scene];
}

/// How many of @p dots the model leaves out, or gives another colour or alpha.
static uint32_t Wrong(const Dot *dots, uint32_t count) {
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const Nds3dDot got = Nds3dDotAt(SceneOf(dots[i].id, dots[i].scene), dots[i].x, dots[i].y,
                                        0u);
        const bool right = got.judged && got.alpha == dots[i].alpha &&
                           (got.alpha == 0u || got.colour == dots[i].colour);
        wrong += right ? 0u : 1u;
    }
    return wrong;
}

#define WRONG(dots) Wrong((dots), sizeof(dots) / sizeof((dots)[0]))

static bool Same(const Nds3dDot *a, const Nds3dDot *b) {
    if (!a->judged || !b->judged) {
        return a->judged == b->judged;
    }
    return a->alpha == b->alpha && (a->alpha == 0u || a->colour == b->colour);
}

/// Whether some dot of the screens of two scenes differs, both in the same arithmetic or not.
static bool Differ(const Nds3dScene *a, const Nds3dScene *b, uint32_t arithmetic) {
    for (uint32_t y = 0; y < NDSCAPTURE_HEIGHT; y += STEP_Y) {
        for (uint32_t x = 0; x < NDSCAPTURE_WIDTH; x += STEP_X) {
            const Nds3dDot one = Nds3dDotAt(a, x, y, 0u);
            const Nds3dDot other = Nds3dDotAt(b, x, y, arithmetic);
            if (!Same(&one, &other)) {
                return true;
            }
        }
    }
    return false;
}

/// The capture of what @p scene shows, the dots left out black.
static void Paint(const Nds3dScene *scene) {
    for (uint32_t i = 0; i < NDSCAPTURE_WIDTH * NDSCAPTURE_HEIGHT; ++i) {
        const Nds3dDot dot = Nds3dDotAt(scene, i % NDSCAPTURE_WIDTH, i / NDSCAPTURE_WIDTH, 0u);
        g_nds_bank[i] = (uint16_t)(!dot.judged ? 0x8000u
                                               : dot.colour | (dot.alpha != 0u ? 0x8000u : 0u));
    }
}

static bool Taken(const Nds3dScene *scene) {
    char said[200];
    return Nds3dJudge(g_nds_bank, scene, said, sizeof(said));
}

// ---- what is stored and written ----

static void CheckRegisters(void) {
    const Nds3dScene all = {
        .texturing = true, .highlight = true, .alpha_test = true, .blending = true, .edges = true,
        .fog_alpha_only = true, .fog = true, .fog_shift = 10u, .rear_bitmap = true,
        .w_buffer = true, .rear = REAR, .rear_alpha = 17u, .rear_id = 63u, .rear_fog = true
    };
    // Every bit but 4, the anti-aliasing, and the two of the errors
    const bool frame = Nds3dDisplayControl(&all) == 0x4AEFu &&
                       Nds3dClearColour(&all) == 0x3F11D5A5u && Nds3dSwap(&all) == 3u &&
                       Nds3dSwap(SceneOf(NDS3D_NEARER, 0u)) == 1u;
    const Nds3dQuad front = { .alpha = 31u, .mode = NDS3D_DECAL, .id = 23u, .fog = true };
    const Nds3dQuad mask = { .alpha = 15u, .mode = NDS3D_SHADOW, .back = true, .set_depth = true,
                             .equal = true };
    const bool polygon = Nds3dPolygonAttr(&front) == 0x171F80D0u &&
                         Nds3dPolygonAttr(&mask) == 0x000F4870u;
    // 4 KiB in, clamped in S, repeated and flipped in T, 1024 by 16 texels
    const Nds3dTexture four = { .format = NDS3D_COLOURS4, .size_across = 7u, .size_down = 1u,
                                .repeat_t = true, .flip_t = true, .clear_0 = true, .at = 0x1000u,
                                .palette = 24u };
    const Nds3dTexture sixteen = { .format = NDS3D_COLOURS16, .repeat_s = true, .flip_s = true,
                                   .palette = 0x2010u };
    const bool texture = Nds3dTexImage(&four) == 0x28FA0200u && Nds3dPaletteBase(&four) == 3u &&
                         Nds3dTexImage(&sixteen) == 0x0C050000u &&
                         Nds3dPaletteBase(&sixteen) == 0x201u;
    CHECK_TRUE(SUITE, "nds3d: the registers and commands hold each scene's bits", CHECK_NONE,
               frame && polygon && texture, "frame %d, polygon %d, texture %d", frame, polygon,
               texture);
}

static void CheckStored(void) {
    // Line 0 of each 8x8 texture. 2 bits: 0,1,2,3 twice. 4 bits: 0 to 7. A byte: 0, 9
    const Nds3dTexture four = { .format = NDS3D_COLOURS4 };
    const Nds3dTexture sixteen = { .format = NDS3D_COLOURS16 };
    const Nds3dTexture whole = { .format = NDS3D_COLOURS256 };
    const bool paletted = Nds3dTextureHalf(&four, 0u) == 0xE4E4u &&
                          Nds3dTextureHalves(&four) == 8u &&
                          Nds3dTextureHalf(&sixteen, 0u) == 0x3210u &&
                          Nds3dTextureHalf(&sixteen, 1u) == 0x7654u &&
                          Nds3dTextureHalf(&whole, 0u) == 0x0900u &&
                          Nds3dTextureHalves(&whole) == 32u;
    // A3I5: alpha 1 with colour 1 over 0. A5I3: alpha 7, colour 1 over 0. Direct: v 0
    // clear, 1 solid
    const Nds3dTexture a3 = { .format = NDS3D_A3I5 };
    const Nds3dTexture a5 = { .format = NDS3D_A5I3 };
    const Nds3dTexture direct = { .format = NDS3D_DIRECT };
    const bool alphas = Nds3dTextureHalf(&a3, 0u) == 0x2100u &&
                        Nds3dTextureHalf(&a5, 0u) == 0x3900u &&
                        Nds3dTextureHalf(&direct, 0u) == 0x0421u &&
                        Nds3dTextureHalf(&direct, 1u) == 0xA156u;
    // A block's rows are 0123, 1230, 2301 and 3012, the first texel lowest: E4h, 39h, 4Eh, 93h
    const Nds3dTexture blocks = { .format = NDS3D_BLOCKS };
    const bool packed = Nds3dTextureHalf(&blocks, 0u) == 0x39E4u &&
                        Nds3dTextureHalf(&blocks, 1u) == 0x934Eu && Nds3dBlocks(&blocks) == 4u &&
                        Nds3dBlocks(&direct) == 0u && Nds3dBlockHalf(0u) == 0x0001u &&
                        Nds3dBlockHalf(3u) == 0xC00Au;
    const bool palettes = Nds3dPaletteColour(NDS3D_PALETTE_UNIQUE, 9u) == 0x0AFEu &&
                          Nds3dPaletteColour(NDS3D_PALETTE_SECOND, 9u) == 0x60F0u &&
                          Nds3dPaletteColour(NDS3D_PALETTE_EIGHTHS, 3u) == 0x5394u &&
                          Nds3dToonColour(17u) == 0x65D1u && Nds3dEdgeColour(1u) == 0x30BCu;
    CHECK_TRUE(SUITE, "nds3d: texels, blocks and palettes are stored as GBATEK packs them",
               CHECK_NONE, paletted && alphas && packed && palettes,
               "paletted %d, alphas %d, blocks %d, palettes %d", paletted, alphas, packed,
               palettes);
}

// ---- dots ----

static void CheckRear(void) {
    static const Dot DOTS[] = {
        { NDS3D_REAR, 2u, 255u, 191u, 0x7223u, SOLID },
        { NDS3D_REAR_CLEAR, 0u, 0u, 0u, 0u, 0u },
        // Halfword x + 256 y, times 0x6255 and 0x3619 more, clear where x + 3 y is a multiple of 7
        { NDS3D_REAR_BITMAP, 0u, 0u, 0u, 0u, 0u },
        { NDS3D_REAR_BITMAP, 0u, 1u, 0u, 0x186Eu, SOLID },
        { NDS3D_REAR_BITMAP, 0u, 0u, 1u, 0x0B19u, SOLID },
        // From 100,90: x 156 is column 0 and line 166 line 0
        { NDS3D_REAR_SCROLL, 0u, 0u, 0u, 0x014Du, SOLID },
        { NDS3D_REAR_SCROLL, 0u, 156u, 0u, 0x1819u, SOLID },
        { NDS3D_REAR_SCROLL, 0u, 156u, 166u, 0u, 0u },
        { NDS3D_REAR_SCROLL, 0u, 157u, 166u, 0x186Eu, SOLID },
        // The polygon on the far half alone
        { NDS3D_REAR_BITMAP_DEPTH, 0u, 127u, 96u, PINK, SOLID },
        { NDS3D_REAR_BITMAP_DEPTH, 0u, 150u, 96u, 0x33E7u, SOLID },
        // Lines 16 to 31 fogged whole, dot 1,16 with alpha 0 before it
        { NDS3D_REAR_BITMAP_FOG, 0u, 1u, 16u, FOG, SOLID },
        { NDS3D_REAR_BITMAP_FOG, 0u, 1u, 0u, 0x186Eu, SOLID },
        { NDS3D_REAR_DEPTH, 0u, 128u, 96u, REAR, SOLID },
        { NDS3D_REAR_DEPTH, 1u, 128u, 96u, PINK, SOLID },
    };
    const uint32_t wrong = WRONG(DOTS);
    CHECK_TRUE(SUITE, "nds3d: the rear plane's colours, bitmaps, scroll and depth are GBATEK's",
               CHECK_NONE, wrong == 0u, "%lu dots wrong", (unsigned long)wrong);
}

static void CheckDepth(void) {
    // Dot 128,96 is where the left and the right polygon overlap
    static const Dot DOTS[] = {
        { NDS3D_COLOURS, 0u, 40u, 48u, 0x001Fu, SOLID },
        { NDS3D_COLOURS, 0u, 216u, 144u, 0x1E41u, SOLID },
        { NDS3D_NEARER, 0u, 128u, 96u, PINK, SOLID },
        { NDS3D_NEARER, 1u, 128u, 96u, PINK, SOLID },
        { NDS3D_NEARER, 0u, 200u, 96u, GREEN, SOLID },
        // w 1 against 2, then z over w 0.5 against -0.5
        { NDS3D_BUFFERS, 0u, 128u, 96u, PINK, SOLID },
        { NDS3D_BUFFERS, 1u, 128u, 96u, PINK, SOLID },
        { NDS3D_BUFFERS, 2u, 128u, 96u, GREEN, SOLID },
        { NDS3D_BUFFERS, 3u, 128u, 96u, GREEN, SOLID },
        { NDS3D_LESS, 0u, 128u, 96u, PINK, SOLID },
        { NDS3D_EQUAL, 0u, 56u, 96u, GREEN, SOLID },
        { NDS3D_EQUAL, 0u, 128u, 96u, PINK, SOLID },
        { NDS3D_EQUAL, 0u, 200u, 96u, PINK, SOLID },
        { NDS3D_WIRE, 0u, 128u, 96u, REAR, SOLID },
    };
    const uint32_t wrong = WRONG(DOTS);
    CHECK_TRUE(SUITE, "nds3d: the nearer, the less and the equal depth tests are GBATEK's",
               CHECK_NONE, wrong == 0u, "%lu dots wrong", (unsigned long)wrong);
}

static void CheckMixed(void) {
    static const Dot DOTS[] = {
        // Pink by 8, 16 and 24 parts of 32 over the rear plane, then over the base
        { NDS3D_MIXED, 0u, 56u, 60u, 0x494Bu, SOLID },
        { NDS3D_MIXED, 0u, 128u, 60u, 0x3CF1u, SOLID },
        { NDS3D_MIXED, 0u, 200u, 60u, 0x3097u, SOLID },
        { NDS3D_MIXED, 0u, 56u, 130u, 0x0ECEu, SOLID },
        { NDS3D_MIXED, 0u, 128u, 130u, 0x15F3u, SOLID },
        { NDS3D_MIXED, 0u, 200u, 130u, 0x1D18u, SOLID },
        { NDS3D_SOLID_FIRST, 0u, 128u, 96u, 0x15F3u, SOLID },
        // Green over pink over the rear plane: 15,16,8
        { NDS3D_TWO_IDS, 0u, 128u, 96u, 0x220Fu, SOLID },
        { NDS3D_TWO_IDS, 0u, 200u, 96u, 0x2E69u, SOLID },
        { NDS3D_ONE_ID, 0u, 128u, 96u, 0x3CF1u, SOLID },
        { NDS3D_ONE_ID, 0u, 200u, 96u, 0x2E69u, SOLID },
        { NDS3D_DEPTH_KEPT, 0u, 128u, 96u, 0x3CF1u, SOLID },
        { NDS3D_DEPTH_KEPT, 1u, 128u, 96u, 0x220Fu, SOLID },
        { NDS3D_BLENDING_OFF, 0u, 128u, 96u, PINK, 15u },
        { NDS3D_OVER_NOTHING, 0u, 128u, 96u, PINK, 15u },
        { NDS3D_OVER_NOTHING, 0u, 8u, 8u, 0u, 0u },
        // Alphas 15, 23 and 31 against 14, 15 and 31, then 31 with the test off
        { NDS3D_ALPHA_TEST, 0u, 56u, 96u, 0x3CF1u, SOLID },
        { NDS3D_ALPHA_TEST, 1u, 56u, 96u, REAR, SOLID },
        { NDS3D_ALPHA_TEST, 1u, 128u, 96u, 0x1ACBu, SOLID },
        { NDS3D_ALPHA_TEST, 2u, 200u, 96u, REAR, SOLID },
        { NDS3D_ALPHA_TEST, 3u, 200u, 96u, BASE, SOLID },
        // Behind the volume, inside, before it, and inside with the shadow's ID
        { NDS3D_SHADOWS, 0u, 40u, 96u, PINK, SOLID },
        { NDS3D_SHADOWS, 0u, 96u, 96u, 0x09E7u, SOLID },
        { NDS3D_SHADOWS, 0u, 160u, 96u, BASE, SOLID },
        { NDS3D_SHADOWS, 0u, 216u, 96u, FOG, SOLID },
        { NDS3D_SHADOWS, 0u, 128u, 96u, REAR, SOLID },
        { NDS3D_SHADOWS, 0u, 96u, 36u, GREEN, SOLID },
    };
    const uint32_t wrong = WRONG(DOTS);
    CHECK_TRUE(SUITE, "nds3d: blending, IDs, the alpha test and shadows are GBATEK's", CHECK_NONE,
               wrong == 0u, "%lu dots wrong", (unsigned long)wrong);
}

static void CheckTexels(void) {
    // An 8x8 texture's texel s, t is about dot 72 + 16 s, 54 + 12 t
    static const Dot DOTS[] = {
        { NDS3D_TEXTURE_4, 0u, 88u, 54u, 0x2156u, SOLID },
        { NDS3D_TEXTURE_4, 0u, 72u, 66u, 0x5BC0u, SOLID },
        // v 9, entry 9; v 28, entry 252
        { NDS3D_TEXTURE_16, 0u, 120u, 78u, 0x0AFEu, SOLID },
        { NDS3D_TEXTURE_256, 0u, 184u, 138u, 0x444Du, SOLID },
        { NDS3D_TEXTURE_DIRECT, 0u, 72u, 54u, REAR, SOLID },
        { NDS3D_TEXTURE_DIRECT, 0u, 88u, 54u, 0x2156u, SOLID },
        // Alpha 1 of 7 is 4: drawn above 3, not above 4
        { NDS3D_TEXTURE_A3I5, 0u, 72u, 54u, REAR, SOLID },
        { NDS3D_TEXTURE_A3I5, 0u, 88u, 54u, 0x2156u, 4u },
        { NDS3D_TEXTURE_A3I5, 1u, 88u, 54u, 0x2156u, 4u },
        { NDS3D_TEXTURE_A3I5, 2u, 88u, 54u, REAR, SOLID },
        // Over 4,20,12: colour 1, 4,12,12, by 8 parts; colour 3, 20,28,20, by 16; colour 7 whole
        { NDS3D_TEXTURE_A5I3, 0u, 72u, 54u, 0x3284u, SOLID },
        { NDS3D_TEXTURE_A5I3, 0u, 88u, 54u, 0x3244u, SOLID },
        { NDS3D_TEXTURE_A5I3, 0u, 120u, 54u, 0x430Cu, SOLID },
        { NDS3D_TEXTURE_A5I3, 0u, 184u, 54u, 0x5094u, SOLID },
        // Blocks from entry 32, 6 entries apart: 34; clear; 40; half of 28,28,4 and 4,28,12;
        // 46 and 49; 5 and 3 eighths of 28,20,20 and 4,20,28, then 3 and 5
        { NDS3D_TEXTURE_BLOCKS, 0u, 72u, 54u, 0x108Cu, SOLID },
        { NDS3D_TEXTURE_BLOCKS, 0u, 120u, 54u, REAR, SOLID },
        { NDS3D_TEXTURE_BLOCKS, 0u, 136u, 54u, 0x139Cu, SOLID },
        { NDS3D_TEXTURE_BLOCKS, 0u, 168u, 54u, 0x2390u, SOLID },
        { NDS3D_TEXTURE_BLOCKS, 0u, 184u, 54u, REAR, SOLID },
        { NDS3D_TEXTURE_BLOCKS, 0u, 72u, 102u, 0x338Cu, SOLID },
        { NDS3D_TEXTURE_BLOCKS, 0u, 120u, 102u, 0x1184u, SOLID },
        { NDS3D_TEXTURE_BLOCKS, 0u, 168u, 102u, 0x5E93u, SOLID },
        { NDS3D_TEXTURE_BLOCKS, 0u, 184u, 102u, 0x668Du, SOLID },
        { NDS3D_CLEAR_0, 0u, 72u, 54u, REAR, SOLID },
        { NDS3D_TEXTURE_4, 0u, 72u, 54u, 0x0421u, SOLID },
        { NDS3D_CLEAR_0, 2u, 88u, 54u, 0x0AFEu, SOLID },
        // Bases of 24 and 0x2010 bytes: entries 12 and 0x1008
        { NDS3D_PALETTE_STEPS, 1u, 72u, 54u, 0x629Du, SOLID },
        { NDS3D_PALETTE_STEPS, 3u, 72u, 54u, 0x3DC9u, SOLID },
        // The texture written again has v 6 more; the palette's second colours start at 0x5A13
        { NDS3D_TEXTURE_AFTER, 1u, 120u, 54u, 0x0AFEu, SOLID },
        { NDS3D_PALETTE_AFTER, 1u, 72u, 54u, 0x5A13u, SOLID },
    };
    const uint32_t wrong = WRONG(DOTS);
    CHECK_TRUE(SUITE, "nds3d: the seven texture formats' texels are GBATEK's", CHECK_NONE,
               wrong == 0u, "%lu dots wrong", (unsigned long)wrong);
}

static void CheckPlaces(void) {
    static const Dot DOTS[] = {
        // S size 8: texel 4,0, entry 36. S size 1024: texel 1020,0, v 1655, entry 47; 1020,1,
        // v 1658, entry 74; and past its end texel 0,0
        { NDS3D_SIZES_S, 0u, 36u, 15u, 0x1F95u, SOLID },
        { NDS3D_SIZES_S, 0u, 164u, 159u, 0x60DCu, SOLID },
        { NDS3D_SIZES_S, 0u, 164u, 165u, 0x7573u, SOLID },
        { NDS3D_SIZES_S, 0u, 196u, 159u, 0x0421u, SOLID },
        // T size 1024: texel 0,1020, v 4457, entry 177, and past its end texel 0,0
        { NDS3D_SIZES_T, 0u, 212u, 123u, 0x35C6u, SOLID },
        { NDS3D_SIZES_T, 0u, 212u, 147u, 0x0421u, SOLID },
        // Dot 36 + 8 c, 27 + 6 r is texel c - 8, r - 8. Texel 12,2: clamped 7,2, v 13; again 4,2,
        // v 10; mirrored 3,2, v 9
        { NDS3D_CLAMP, 0u, 36u, 27u, 0x0421u, SOLID },
        { NDS3D_CLAMP, 0u, 196u, 87u, 0x5D5Au, SOLID },
        { NDS3D_REPEAT, 0u, 196u, 87u, 0x48C3u, SOLID },
        { NDS3D_FLIP, 0u, 196u, 87u, 0x41E6u, SOLID },
        // Texel -1,0: again 7,0, v 7; mirrored 0,0
        { NDS3D_REPEAT, 0u, 92u, 75u, 0x342Cu, SOLID },
        { NDS3D_FLIP, 0u, 92u, 75u, 0x0421u, SOLID },
        // Repeated in S alone: -1,-8 is 7,0 and 0,15 is 0,7, v 21; in T alone: -1,-1 is 0,7
        { NDS3D_ONE_WAY, 0u, 92u, 27u, 0x342Cu, SOLID },
        { NDS3D_ONE_WAY, 0u, 100u, 165u, 0x1442u, SOLID },
        { NDS3D_ONE_WAY, 1u, 92u, 69u, 0x1442u, SOLID },
        // Flipped in S alone: -1,0 is 0,0 and 0,-1 is 0,7; in T alone the other way about
        { NDS3D_ONE_WAY, 2u, 92u, 75u, 0x0421u, SOLID },
        { NDS3D_ONE_WAY, 2u, 100u, 69u, 0x1442u, SOLID },
        { NDS3D_ONE_WAY, 3u, 92u, 75u, 0x342Cu, SOLID },
        { NDS3D_ONE_WAY, 3u, 100u, 69u, 0x0421u, SOLID },
    };
    const uint32_t wrong = WRONG(DOTS);
    CHECK_TRUE(SUITE, "nds3d: texture sizes, clamp, repeat and flip are GBATEK's", CHECK_NONE,
               wrong == 0u, "%lu dots wrong", (unsigned long)wrong);
}

static void CheckModesAndFog(void) {
    static const Dot DOTS[] = {
        // 12,20,28 by 19,27,19; 16,8,13 by 26,18,27; 21,10,5 by 21,20,23
        { NDS3D_MODULATION, 0u, 56u, 96u, 0x4A48u, SOLID },
        { NDS3D_MODULATION, 0u, 128u, 96u, 0x30AEu, SOLID },
        { NDS3D_MODULATION, 0u, 200u, 96u, 0x10EFu, SOLID },
        // Alpha 11 by 11 is 4
        { NDS3D_MODULATED_ALPHA, 0u, 128u, 96u, 0x5BC0u, 4u },
        { NDS3D_MODULATED_ALPHA, 1u, 128u, 96u, REAR, SOLID },
        // 4,12,12 over 24,28,2 by alpha 0, 15 and 31; the middle 14,20,7: in 6 bits, by 31 of 63,
        // (9 * 31 + 49 * 32) / 64 = 28, (25 * 31 + 57 * 32) / 64 = 40, (25 * 31 + 5 * 32) / 64 = 14
        { NDS3D_DECALS, 0u, 56u, 96u, 0x0B98u, SOLID },
        { NDS3D_DECALS, 0u, 128u, 96u, 0x1E8Eu, SOLID },
        { NDS3D_DECALS, 0u, 200u, 96u, 0x3184u, SOLID },
        // The table's 3,28,11, 17,14,25 and 13,18,21
        { NDS3D_TOON, 0u, 56u, 96u, 0x2F83u, SOLID },
        { NDS3D_TOON, 0u, 128u, 96u, 0x65D1u, SOLID },
        { NDS3D_TOON, 0u, 200u, 96u, 0x3D87u, SOLID },
        // Red 3, 10 and 21 by the table's 13, and 13 more: in 6 bits 3, 9 and 19, and 27
        { NDS3D_HIGHLIGHT, 0u, 56u, 96u, 0x7FEFu, SOLID },
        { NDS3D_HIGHLIGHT, 0u, 128u, 96u, 0x7FF2u, SOLID },
        { NDS3D_HIGHLIGHT, 0u, 200u, 96u, 0x7FF7u, SOLID },
        // Densities 0, 32, 64 and 127
        { NDS3D_FOG_MIX, 0u, 128u, 96u, REAR, SOLID },
        { NDS3D_FOG_MIX, 1u, 128u, 96u, 0x4627u, SOLID },
        { NDS3D_FOG_MIX, 2u, 128u, 96u, 0x36A9u, SOLID },
        { NDS3D_FOG_MIX, 3u, 128u, 96u, FOG, SOLID },
        { NDS3D_FOG_FLAGS, 0u, 56u, 96u, FOG, SOLID },
        { NDS3D_FOG_FLAGS, 0u, 200u, 96u, GREEN, SOLID },
        { NDS3D_FOG_FLAGS, 1u, 56u, 96u, FOG, SOLID },
        { NDS3D_FOG_FLAGS, 1u, 128u, 96u, REAR, SOLID },
        { NDS3D_FOG_TRANSLUCENT, 0u, 56u, 96u, FOG, SOLID },
        { NDS3D_FOG_TRANSLUCENT, 0u, 200u, 96u, 0x2E69u, SOLID },
        { NDS3D_FOG_TRANSLUCENT, 1u, 56u, 96u, 0x3CF1u, SOLID },
        { NDS3D_FOG_STEPS, 0u, 128u, 96u, REAR, SOLID },
        { NDS3D_FOG_STEPS, 1u, 128u, 96u, FOG, SOLID },
        { NDS3D_FOG_STEPS, 2u, 128u, 96u, REAR, SOLID },
        { NDS3D_FOG_STEPS, 3u, 128u, 96u, FOG, SOLID },
        { NDS3D_FOG_STEPS, 4u, 128u, 96u, REAR, SOLID },
        { NDS3D_FOG_STEPS, 5u, 128u, 96u, FOG, SOLID },
        // Densities 48 and 64
        { NDS3D_FOG_BETWEEN, 0u, 128u, 96u, 0x3E68u, SOLID },
        { NDS3D_FOG_BETWEEN, 1u, 128u, 96u, 0x36A9u, SOLID },
        { NDS3D_FOG_ALPHA, 0u, 128u, 96u, REAR, SOLID },
        { NDS3D_FOG_ALPHA, 1u, 128u, 96u, 0u, 0u },
    };
    const uint32_t wrong = WRONG(DOTS);
    CHECK_TRUE(SUITE, "nds3d: the texture blending modes and the fog are GBATEK's", CHECK_NONE,
               wrong == 0u, "%lu dots wrong", (unsigned long)wrong);
}

// ---- the scenes themselves ----

static void CheckScenes(void) {
    // No judged dot may depend on what GBATEK leaves open, a remainder or the blends' width
    uint32_t open = 0;
    for (uint32_t id = 0; id < NDS3D_CASES; ++id) {
        const Nds3dCase *const asked = Nds3dCaseOf((Nds3dCaseId)id);
        for (uint32_t i = 0; i < asked->count; ++i) {
            const Nds3dScene *const scene = &asked->scenes[i];
            const bool depends =
                Differ(scene, scene, NDS3D_ROUND_UP) || Differ(scene, scene, NDS3D_BLEND_5);
            open += depends ? 1u : 0u;
        }
    }
    // Judged of 49152: all without a polygon; 8 (w + h) fewer for one alone, w and h its sides; and
    // of an 8x8 texture's 128x96 dots the 12x8 of each texel's 16x12
    static const struct {
        Nds3dCaseId id;
        uint32_t judged;
    } LEFT[] = {
        { NDS3D_REAR, 49152u },
        { NDS3D_BLENDING_OFF, 47360u },
        { NDS3D_TEXTURE_16, 42096u },
        { NDS3D_REPEAT, 24752u },
    };
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < sizeof(LEFT) / sizeof(LEFT[0]); ++i) {
        uint32_t judged = 0;
        for (uint32_t at = 0; at < NDSCAPTURE_WIDTH * NDSCAPTURE_HEIGHT; ++at) {
            judged += Nds3dDotAt(SceneOf(LEFT[i].id, 0u), at % NDSCAPTURE_WIDTH,
                                 at / NDSCAPTURE_WIDTH, 0u)
                              .judged
                          ? 1u
                          : 0u;
        }
        wrong += judged != LEFT[i].judged ? 1u : 0u;
    }
    CHECK_TRUE(SUITE,
               "nds3d: no judged dot depends on a rounding GBATEK leaves open, and the dots left "
               "out are those near edges",
               CHECK_NONE, open == 0u && wrong == 0u,
               "%lu scenes depend on it, %lu counts of judged dots wrong", (unsigned long)open,
               (unsigned long)wrong);
}

// ---- machines with a rule wrong ----

static bool RefusedDepth(void) {
    // The list's order for depth, z for w, equal for less, less for equal
    Nds3dScene order = *SceneOf(NDS3D_NEARER, 0u);
    order.quads[1].z = -2048;
    Nds3dScene no_w = *SceneOf(NDS3D_BUFFERS, 0u);
    no_w.w_buffer = false;
    Nds3dScene covers = *SceneOf(NDS3D_LESS, 0u);
    covers.quads[1].equal = true;
    Nds3dScene less = *SceneOf(NDS3D_EQUAL, 0u);
    for (uint32_t i = 1u; i < less.quad_count; ++i) {
        less.quads[i].equal = false;
    }
    return Differ(SceneOf(NDS3D_NEARER, 0u), &order, 0u) &&
           Differ(SceneOf(NDS3D_BUFFERS, 0u), &no_w, 0u) &&
           Differ(SceneOf(NDS3D_LESS, 0u), &covers, 0u) &&
           Differ(SceneOf(NDS3D_EQUAL, 0u), &less, 0u);
}

static bool RefusedMixed(void) {
    // The solid polygon over the translucent one; IDs not looked at; bit 11 ignored; an alpha test
    // that takes its own reference; no mask for the shadow, and its ID not looked at
    Nds3dScene in_order = *SceneOf(NDS3D_SOLID_FIRST, 0u);
    in_order.quads[1].z = -2048;
    Nds3dScene no_id = *SceneOf(NDS3D_ONE_ID, 0u);
    no_id.quads[1].id = 2u;
    Nds3dScene kept = *SceneOf(NDS3D_DEPTH_KEPT, 0u);
    kept.quads[0].set_depth = false;
    Nds3dScene at_least = *SceneOf(NDS3D_ALPHA_TEST, 1u);
    at_least.alpha_ref = 14u;
    Nds3dScene no_mask = *SceneOf(NDS3D_SHADOWS, 0u);
    no_mask.quads[4].alpha = 0u;
    Nds3dScene same_id = *SceneOf(NDS3D_SHADOWS, 0u);
    same_id.quads[3].id = 2u;
    return Differ(SceneOf(NDS3D_SOLID_FIRST, 0u), &in_order, 0u) &&
           Differ(SceneOf(NDS3D_ONE_ID, 0u), &no_id, 0u) &&
           Differ(SceneOf(NDS3D_DEPTH_KEPT, 0u), &kept, 0u) &&
           Differ(SceneOf(NDS3D_ALPHA_TEST, 1u), &at_least, 0u) &&
           Differ(SceneOf(NDS3D_SHADOWS, 0u), &no_mask, 0u) &&
           Differ(SceneOf(NDS3D_SHADOWS, 0u), &same_id, 0u);
}

static bool RefusedTextures(void) {
    // Colour 0 shown; 16 bytes a palette step for 4 colours; 512 texels for 1024; no flip; repeat
    // for clamp; a decal modulated; toon for highlight; fog steps of 400h whatever the shift
    Nds3dScene shown = *SceneOf(NDS3D_CLEAR_0, 0u);
    shown.textures[0].clear_0 = false;
    Nds3dScene steps = *SceneOf(NDS3D_PALETTE_STEPS, 0u);
    steps.textures[0].palette = 16u;
    Nds3dScene narrow = *SceneOf(NDS3D_SIZES_S, 0u);
    narrow.textures[7].size_across = 6u;
    Nds3dScene unflipped = *SceneOf(NDS3D_FLIP, 0u);
    unflipped.textures[0].flip_s = false;
    Nds3dScene repeated = *SceneOf(NDS3D_CLAMP, 0u);
    repeated.textures[0].repeat_s = true;
    Nds3dScene modulated = *SceneOf(NDS3D_DECALS, 0u);
    modulated.quads[2].mode = NDS3D_MODULATE;
    Nds3dScene toon = *SceneOf(NDS3D_HIGHLIGHT, 0u);
    toon.highlight = false;
    Nds3dScene unshifted = *SceneOf(NDS3D_FOG_STEPS, 3u);
    unshifted.fog_shift = 0u;
    return Differ(SceneOf(NDS3D_CLEAR_0, 0u), &shown, 0u) &&
           Differ(SceneOf(NDS3D_PALETTE_STEPS, 0u), &steps, 0u) &&
           Differ(SceneOf(NDS3D_SIZES_S, 0u), &narrow, 0u) &&
           Differ(SceneOf(NDS3D_FLIP, 0u), &unflipped, 0u) &&
           Differ(SceneOf(NDS3D_CLAMP, 0u), &repeated, 0u) &&
           Differ(SceneOf(NDS3D_DECALS, 0u), &modulated, 0u) &&
           Differ(SceneOf(NDS3D_HIGHLIGHT, 0u), &toon, 0u) &&
           Differ(SceneOf(NDS3D_FOG_STEPS, 3u), &unshifted, 0u);
}

static void CheckMachines(void) {
    const bool depth = RefusedDepth();
    const bool mixed = RefusedMixed();
    const bool textures = RefusedTextures();
    CHECK_TRUE(SUITE, "nds3d: machines with one rule wrong show another screen", CHECK_NONE,
               depth && mixed && textures, "depth %d, blending %d, textures and fog %d", depth,
               mixed, textures);
}

/// Colours the outermost dots of @p quad.
static void PaintRim(const Nds3dQuad *quad) {
    const NdsCaptureRect *const at = &quad->at;
    for (uint32_t y = at->top; y < at->bottom; ++y) {
        for (uint32_t x = at->left; x < at->right; ++x) {
            if (x == at->left || x == at->right - 1u || y == at->top || y == at->bottom - 1u) {
                g_nds_bank[y * NDSCAPTURE_WIDTH + x] = (uint16_t)(quad->rim_colour | 0x8000u);
            }
        }
    }
}

static void CheckJudge(void) {
    // A screen kept from before the texture or the palette was written again
    static const Nds3dCaseId AFTER[] = { NDS3D_TEXTURE_AFTER,
                                         NDS3D_PALETTE_AFTER };
    bool stale = true;
    for (uint32_t i = 0; i < sizeof(AFTER) / sizeof(AFTER[0]); ++i) {
        Paint(SceneOf(AFTER[i], 0u));
        stale = stale && Taken(SceneOf(AFTER[i], 0u)) && !Taken(SceneOf(AFTER[i], 1u));
    }
    // Bit 15 is not judged at alpha 15, is at 31, and a dot never written is right nowhere
    const Nds3dScene *const thin = SceneOf(NDS3D_OVER_NOTHING, 0u);
    const uint32_t middle = 96u * NDSCAPTURE_WIDTH + 128u;
    Paint(thin);
    g_nds_bank[middle] = PINK;
    bool bits = Taken(thin);
    g_nds_bank[0] = NDSCAPTURE_FILL;
    bits = bits && !Taken(thin);
    const Nds3dScene *const rear = SceneOf(NDS3D_REAR, 0u);
    Paint(rear);
    g_nds_bank[middle] &= 0x7FFFu;
    bits = bits && !Taken(rear);
    // Edges in their colours, then one polygon's left out
    const Nds3dScene *const edges = SceneOf(NDS3D_EDGES, 0u);
    Paint(edges);
    PaintRim(&edges->quads[0]);
    const bool half = !Taken(edges);
    PaintRim(&edges->quads[1]);
    const bool rims = half && Taken(edges);
    // The seam in the two colours, then with a column of an edge's
    const Nds3dScene *const seam = SceneOf(NDS3D_SEAM, 0u);
    Paint(seam);
    for (uint32_t y = 48u; y < 144u; ++y) {
        for (uint32_t x = 126u; x < 130u; ++x) {
            g_nds_bank[y * NDSCAPTURE_WIDTH + x] = (uint16_t)((x < 128u ? PINK : GREEN) | 0x8000u);
        }
    }
    bool seams = Taken(seam);
    for (uint32_t y = 48u; y < 144u; ++y) {
        g_nds_bank[y * NDSCAPTURE_WIDTH + 127u] = (uint16_t)(Nds3dEdgeColour(1u) | 0x8000u);
    }
    seams = seams && !Taken(seam);
    CHECK_TRUE(SUITE,
               "nds3d: the judge refuses a frame kept too long, a lost alpha bit and an edge "
               "missing or too many",
               CHECK_NONE, stale && bits && rims && seams,
               "kept frame %d, bit 15 %d, edges %d, seam %d", stale, bits, rims, seams);
}

void RunReferenceNds3d(void) {
    CheckRegisters();
    CheckStored();
    CheckRear();
    CheckDepth();
    CheckMixed();
    CheckTexels();
    CheckPlaces();
    CheckModesAndFog();
    CheckScenes();
    CheckMachines();
    CheckJudge();
}
