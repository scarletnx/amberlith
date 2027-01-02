// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../vrsref.h"
#include "tests.h"

// The shading rate image (VRS) reference rules held to hand-worked values from the Vulkan
// VK_NV_shading_rate_image and VK_KHR_fragment_shading_rate specifications.

static const char *const SUITE = "reference";

static void CheckPaletteAndRates(void) {
    static const uint8_t WANT_KHR[16] = {
        10u, 0u, 0u, 0u, 0u, 0u, 4u, 1u, 5u, 9u, 6u, 10u, 0u, 0u, 0u, 0u,
    };
    uint32_t bad_rate = 0;
    for (uint32_t i = 0; i < 16u; ++i) {
        if (VrsKhrRate(i) != WANT_KHR[i]) {
            ++bad_rate;
        }
    }
    if (VrsKhrRate(16u) != 0u || VrsKhrRate(255u) != 0u) {
        ++bad_rate;
    }

    static const uint32_t ENTRIES[20] = {
        8, 8, 0x1B, 6, 7, 9, 10, 11, 0, 1, 2, 3, 4, 5, 8, 11, 8, 8, 8, 8,
    };
    const bool packed_ok =
        VrsPackPalette(NULL, 16u) == 0x5555555555555555ull &&
        VrsPackPalette(ENTRIES, 0u) == 0x5555555555555555ull &&
        VrsPackPalette(ENTRIES, 1u) == 0x5555555555555558ull &&
        VrsPackPalette(ENTRIES, 3u) == 0x5555555555555b88ull &&
        VrsPackPalette(ENTRIES, 16u) == 0xb8543210ba976b88ull &&
        VrsPackPalette(ENTRIES, 20u) == VrsPackPalette(ENTRIES, 16u);

    CHECK_TRUE(SUITE, "vrs: every palette entry encodes its KHR rate and packs into four bits",
               CHECK_NONE, bad_rate == 0u && packed_ok, "bad rates %u, packed %d",
               (unsigned)bad_rate, packed_ok);
}

static void CheckResampling(void) {
    // Palette: index 0 -> 1x1 (5), index 1 -> 2x1 (6), index 2 -> 2x2 (8), index 3 -> 4x4 (11).
    static const uint32_t PAL[4] = { 5u, 6u, 8u, 11u };
    const uint64_t palette = VrsPackPalette(PAL, 4u);

    // 3x2 source at 16x16 texels:
    //   row 0: [3 (4x4), 2 (2x2), 3 (4x4)]
    //   row 1: [3 (4x4), 1 (2x1), 0 (1x1)]
    static const uint8_t SRC[6] = { 3u, 2u, 3u, 3u, 1u, 0u };

    // 1:1 at 16x16 (KHR): exact mapping of each index.
    uint8_t out_16[6];
    VrsConvertImage(SRC, 3u, 2u, 16u, palette, 16u, 16u, true, out_16, 3u, 2u);
    static const uint8_t WANT_16[6] = { 10u, 5u, 10u, 10u, 4u, 0u };
    const bool ok_16 = memcmp(out_16, WANT_16, sizeof(WANT_16)) == 0;

    // Upsample 16x16 -> 8x8 (6x4 output): each source texel repeats over a 2x2 block.
    uint8_t out_8[24];
    VrsConvertImage(SRC, 3u, 2u, 16u, palette, 8u, 8u, true, out_8, 6u, 4u);
    bool ok_8 = true;
    for (uint32_t y = 0; y < 4u; ++y) {
        for (uint32_t x = 0; x < 6u; ++x) {
            if (out_8[y * 6u + x] != WANT_16[(y / 2u) * 3u + (x / 2u)]) {
                ok_8 = false;
            }
        }
    }

    // Downsample 16x16 -> 32x32 (2x1 output):
    //   (0,0) covers {4x4, 2x2, 4x4, 2x1} -> finest is 2x1 (KHR 4).
    //   (1,0) covers {4x4, 1x1} and out-of-bounds right half -> finest is 1x1 (KHR 0).
    uint8_t out_32[2];
    VrsConvertImage(SRC, 3u, 2u, 16u, palette, 32u, 32u, true, out_32, 2u, 1u);
    const bool ok_32 = out_32[0] == 4u && out_32[1] == 0u;

    // Grown destination (4x2 at 16x16): column 3 is out of bounds -> clamped to 1x1 (KHR 0).
    uint8_t out_pad[8];
    VrsConvertImage(SRC, 3u, 2u, 16u, palette, 16u, 16u, true, out_pad, 4u, 2u);
    const bool ok_pad = out_pad[3] == 0u && out_pad[7] == 0u && out_pad[0] == 10u;

    CHECK_TRUE(SUITE,
               "vrs: shading rate resampling picks the finest covered rate at 8x8, 16x16 and "
               "32x32 texels",
               CHECK_NONE, ok_16 && ok_8 && ok_32 && ok_pad,
               "16x16 %d, 8x8 %d, 32x32 %d, padded %d", ok_16, ok_8, ok_32, ok_pad);
}

static void CheckJudge(void) {
    static const uint8_t WANT[4] = { 10u, 5u, 4u, 0u };
    uint8_t got[4];
    char said[160];

    memcpy(got, WANT, sizeof(got));
    const bool pass_exact = VrsJudgeImage(got, WANT, 2u, 2u, said, sizeof(said));

    // Coarse rate where 2x1 was required.
    got[2] = 5u;
    const bool reject_coarse = !VrsJudgeImage(got, WANT, 2u, 2u, said, sizeof(said)) &&
                               strstr(said, "(0,1)") != NULL;

    // Stale out-of-bounds texel left coarse instead of 1x1.
    memcpy(got, WANT, sizeof(got));
    got[3] = 10u;
    const bool reject_stale = !VrsJudgeImage(got, WANT, 2u, 2u, said, sizeof(said)) &&
                              strstr(said, "(1,1)") != NULL;

    CHECK_TRUE(SUITE,
               "vrs: the judge passes an exact rate image and refuses a coarse or stale texel",
               CHECK_NONE, pass_exact && reject_coarse && reject_stale,
               "exact %d, reject coarse %d, reject stale %d", pass_exact, reject_coarse,
               reject_stale);
}

void RunReferenceVrs(void) {
    CheckPaletteAndRates();
    CheckResampling();
    CheckJudge();
}
