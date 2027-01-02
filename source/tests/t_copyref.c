// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../check.h"
#include "../copyref.h"
#include "../report.h"
#include "tests.h"

// The copy suite's rules, against answers worked out by hand: that every texel of its pictures
// says where it came from, the bytes a texel of nought and full channels becomes in each format,
// and where a flipped, layered, scaled or padded copy puts a texel.

static const char *const SUITE = "reference";

static void Pictures(void) {
    // Every texel of every layer differs from every other: a copy that moved one is told apart.
    uint32_t repeated = 0;
    for (uint32_t a = 0; a < COPY_SIDE * COPY_SIDE * COPY_LAYERS; ++a) {
        const uint32_t ta =
            CopyTexel(a % COPY_SIDE, a / COPY_SIDE % COPY_SIDE, a / (COPY_SIDE * COPY_SIDE));
        for (uint32_t b = a + 1u; b < COPY_SIDE * COPY_SIDE * COPY_LAYERS; ++b) {
            repeated += ta == CopyTexel(b % COPY_SIDE, b / COPY_SIDE % COPY_SIDE,
                                        b / (COPY_SIDE * COPY_SIDE));
        }
    }
    // Every 4 by 4 square of the full texel picture holds all sixteen combinations of nought and
    // full in its four channels.
    uint32_t squares_short = 0;
    for (uint32_t sy = 0; sy < COPY_SIDE; sy += 4u) {
        for (uint32_t sx = 0; sx < COPY_SIDE; sx += 4u) {
            uint32_t seen = 0;
            for (uint32_t i = 0; i < 16u; ++i) {
                const uint32_t t = CopyFullTexel(sx + i % 4u, sy + i / 4u);
                const uint32_t combination =
                    (t & 1u) | (t >> 7 & 2u) | (t >> 14 & 4u) | (t >> 21 & 8u);
                seen |= 1u << combination;
            }
            squares_short += seen != 0xFFFFu;
        }
    }
    const bool hand = CopyTexel(0, 0, 0) == 0xA5400000u && CopyTexel(15, 3, 2) == 0xA542030Fu &&
                      CopyFullTexel(1, 2) == 0xFF0000FFu && CopyFullTexel(2, 1) == 0x00FFFF00u;
    CHECK_TRUE(SUITE,
               "the copy suite's pictures give every texel a value of its own, and the full "
               "texels every combination of nought and full",
               CHECK_NONE, repeated == 0u && squares_short == 0u && hand,
               "%u texels repeat another, %u squares lack a combination, hand-worked texels %d",
               (unsigned)repeated, (unsigned)squares_short, hand);
}

static bool Bytes(uint32_t texel, CopyFormat format, const uint8_t *want) {
    uint8_t got[8];
    CopyConvert(texel, format, got);
    return memcmp(got, want, CopyFormatBytes(format)) == 0;
}

static void Conversions(void) {
    // Red and alpha full: BGRA8 puts red third; RGB565 is 0xf800; RGBA16F one and one.
    static const uint8_t BGRA_RED[4] = { 0x00, 0x00, 0xFF, 0xFF };
    static const uint8_t RGB565_RED[2] = { 0x00, 0xF8 };
    static const uint8_t RGB565_GREEN[2] = { 0xE0, 0x07 };
    static const uint8_t RGB565_BLUE[2] = { 0x1F, 0x00 };
    static const uint8_t HALF_RED[8] = { 0x00, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3C };
    static const uint8_t RGBA_BLUE[4] = { 0x00, 0x00, 0xFF, 0x00 };
    const bool ok =
        Bytes(0xFF0000FFu, COPY_BGRA8, BGRA_RED) && Bytes(0xFF0000FFu, COPY_RGB565, RGB565_RED) &&
        Bytes(0x0000FF00u, COPY_RGB565, RGB565_GREEN) &&
        Bytes(0x00FF0000u, COPY_RGB565, RGB565_BLUE) &&
        Bytes(0xFF0000FFu, COPY_RGBA16F, HALF_RED) && Bytes(0x00FF0000u, COPY_RGBA8, RGBA_BLUE) &&
        CopyFormatBytes(COPY_RGB565) == 2u && CopyFormatBytes(COPY_RGBA16F) == 8u &&
        CopyFormatBytes(COPY_BGRA8) == 4u;
    CHECK_TRUE(SUITE,
               "the copy suite's channels of nought and full become the bytes each format holds "
               "them in",
               CHECK_NONE, ok, "a conversion disagrees with the bytes worked out by hand");
}

static void Places(void) {
    uint32_t fx, fy, gx, gy, hx, hy;
    CopyFlipped(0, 0, COPY_SIDE, true, true, &fx, &fy);
    CopyFlipped(3, 5, COPY_SIDE, true, false, &gx, &gy);
    CopyFlipped(3, 5, COPY_SIDE, false, true, &hx, &hy);
    const bool flips = fx == 15u && fy == 15u && gx == 12u && gy == 5u && hx == 3u && hy == 10u;
    const bool layers = CopyFlippedLayer(0, COPY_LAYERS) == 3u &&
                        CopyFlippedLayer(3, COPY_LAYERS) == 0u &&
                        CopyFlippedLayer(1, COPY_LAYERS) == 2u;
    const bool scaled = CopyScaledColumn(0, 2) == 0u && CopyScaledColumn(1, 2) == 0u &&
                        CopyScaledColumn(2, 2) == 1u && CopyScaledColumn(31, 2) == 15u;
    const bool padded =
        CopyBufferOffset(1, 2, 96, 4) == 196u && CopyBufferOffset(15, 15, 96, 4) == 1500u;
    CHECK_TRUE(SUITE,
               "a flipped, layered, scaled or padded copy puts each texel where worked out by hand",
               CHECK_NONE, flips && layers && scaled && padded,
               "flips %d, layers %d, scaled %d, padded %d", flips, layers, scaled, padded);
}

static void NormalizedConversions(void) {
    // Packed formats on nought and full channels.
    static const uint8_t BGR5A1_RED[2] = { 0x00, 0xFC };
    static const uint8_t BGR5A1_BLUE[2] = { 0x1F, 0x00 };
    static const uint8_t RGB10A2_RED[4] = { 0xFF, 0x03, 0x00, 0xC0 };
    static const uint8_t RGBA16_RED[8] = { 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF };
    const bool packed_full =
        Bytes(0xFF0000FFu, COPY_BGR5A1, BGR5A1_RED) &&
        Bytes(0x00FF0000u, COPY_BGR5A1, BGR5A1_BLUE) &&
        Bytes(0xFF0000FFu, COPY_RGB10A2, RGB10A2_RED) &&
        Bytes(0xFF0000FFu, COPY_RGBA16, RGBA16_RED) &&
        CopyFormatBytes(COPY_BGR5A1) == 2u && CopyFormatBytes(COPY_RGB10A2) == 4u &&
        CopyFormatBytes(COPY_RGBA16) == 8u;

    // Exact rational thirds (0x00, 0x55, 0xAA, 0xFF) -> 10-bit (0, 341, 682, 1023) and 2-bit
    // (0, 1, 2, 3), and 8-bit -> 16-bit byte replication (v * 257).
    bool unorm_ok =
        CopyUnormConvert(0x00u, 8u, 10u) == 0u && CopyUnormConvert(0x55u, 8u, 10u) == 341u &&
        CopyUnormConvert(0xAAu, 8u, 10u) == 682u && CopyUnormConvert(0xFFu, 8u, 10u) == 1023u &&
        CopyUnormConvert(0x55u, 8u, 2u) == 1u && CopyUnormConvert(0xAAu, 8u, 2u) == 2u;
    for (uint32_t v = 0; v < 256u; ++v) {
        if (CopyUnormConvert(v, 8u, 16u) != ((v << 8) | v)) {
            unorm_ok = false;
        }
    }
    // BGR5A1 unpack: 0x0000 -> 0, 0x801F -> blue+alpha, 0xFC00 -> red+alpha, 0xFFFF -> white,
    // 0x4210 (r=16,g=16,b=16,a=0) -> 0x00848484 (16*255+15)/31 = 132 = 0x84.
    const bool bgr5a1_ok =
        CopyBgr5a1ToRgba8(0x0000u) == 0x00000000u && CopyBgr5a1ToRgba8(0x801Fu) == 0xFFFF0000u &&
        CopyBgr5a1ToRgba8(0xFC00u) == 0xFF0000FFu && CopyBgr5a1ToRgba8(0xFFFFu) == 0xFFFFFFFFu &&
        CopyBgr5a1ToRgba8(0x4210u) == 0x00848484u;

    // CopyConvertMid on (0x55, 0xAA, 0x00, 0xAA): RGB10A2 = 341 | 682<<10 | 0<<20 | 2<<30.
    uint8_t mid_10[4];
    CopyConvertMid(0xAA00AA55u, COPY_RGB10A2, mid_10);
    const uint32_t got_10 = (uint32_t)mid_10[0] | ((uint32_t)mid_10[1] << 8) |
                            ((uint32_t)mid_10[2] << 16) | ((uint32_t)mid_10[3] << 24);
    const bool mid_ok = got_10 == (341u | (682u << 10) | (2u << 30)) &&
                        CopyMidTexel(1u, 2u) == 0xFFFFAA55u;

    // Float-to-unorm: clamp NaN, negative, >1, and round half to even.
    // 0.5f = 0x3F000000 -> max=1 gives 0 (tie to even), max=31 gives 16 (15.5 -> 16 even).
    const bool float_ok =
        CopyFloatToUnorm(0x00000000u, 255u) == 0u &&
        CopyFloatToUnorm(0x80000000u, 255u) == 0u &&
        CopyFloatToUnorm(0xBF000000u, 255u) == 0u &&
        CopyFloatToUnorm(0x3F800000u, 255u) == 255u &&
        CopyFloatToUnorm(0x40000000u, 255u) == 255u &&
        CopyFloatToUnorm(0x7FC00000u, 255u) == 0u &&
        CopyFloatToUnorm(0x7F800000u, 255u) == 255u &&
        CopyFloatToUnorm(0x3F000000u, 1u) == 0u &&
        CopyFloatToUnorm(0x3F000000u, 31u) == 16u;

    CHECK_TRUE(SUITE,
               "the copy suite's normalized conversions round rationals and floats to nearest "
               "even and pack RGB10A2, BGR5A1 and RGBA16",
               CHECK_NONE, packed_full && unorm_ok && bgr5a1_ok && mid_ok && float_ok,
               "packed %d, unorm %d, bgr5a1 %d, mid %d, float %d", packed_full, unorm_ok,
               bgr5a1_ok, mid_ok, float_ok);
}

void RunReferenceCopy(void) {
    Pictures();
    Conversions();
    NormalizedConversions();
    Places();
}
