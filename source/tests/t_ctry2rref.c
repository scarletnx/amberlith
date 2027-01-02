// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ctry2rref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceCtrY2r(void) {
    // Hand-worked BT.601 neutral grey: Y=128, U=128, V=128 -> R=128, G=129, B=128, A=255 (0x808180FF).
    const uint32_t grey = CtrY2rBt601Rgba8(128u, 128u, 128u, 0xffu);
    const uint32_t black = CtrY2rBt601Rgba8(0u, 128u, 128u, 0xffu);
    const uint32_t white = CtrY2rBt601Rgba8(255u, 128u, 128u, 0xffu);
    CHECK_TRUE(SUITE, "ctry2r: BT.601 fixed-point math matches hand-worked grey, black and white",
               CHECK_NONE,
               grey == 0x808180ffu && black == 0x000100ffu && white == 0xffffffffu,
               "grey=0x%08lx (want 0x808180ff) black=0x%08lx (want 0x000100ff) white=0x%08lx (want 0xffffffff)",
               (unsigned long)grey, (unsigned long)black, (unsigned long)white);

    // 16x8 planar 4:2:2 ramp in linear and 8x8 Morton-tiled layouts.
    uint8_t y_plane[16u * 8u];
    uint8_t u_plane[8u * 8u];
    uint8_t v_plane[8u * 8u];
    for (uint32_t y = 0; y < 8u; ++y) {
        for (uint32_t x = 0; x < 16u; ++x) {
            y_plane[y * 16u + x] = (uint8_t)(x * 16u + y);
        }
    }
    for (uint32_t i = 0; i < 64u; ++i) {
        u_plane[i] = (uint8_t)((64u + 2u * i) & 0xffu);
        v_plane[i] = (uint8_t)((192u - 2u * i) & 0xffu);
    }

    uint32_t linear[16u * 8u];
    uint32_t tiled[16u * 8u];
    CtrY2rConvert422Rgba8(y_plane, u_plane, v_plane, 16u, 8u, 0xffu, false, linear);
    CtrY2rConvert422Rgba8(y_plane, u_plane, v_plane, 16u, 8u, 0xffu, true, tiled);

    char said[160];
    const bool lin_ok = CtrY2rJudgeRgba8(linear, linear, 16u, 8u, said, sizeof(said));
    const bool tiled_ok = CtrY2rJudgeRgba8(tiled, tiled, 16u, 8u, said, sizeof(said));
    // Swapping linear vs tiled must fail at the first pixel whose Morton index differs (index 2).
    const bool layout_refused = !CtrY2rJudgeRgba8(linear, tiled, 16u, 8u, said, sizeof(said)) &&
                                StartsWith(said, "pixel 2 ");
    // Swapping U and V planes must fail.
    uint32_t swapped_uv[16u * 8u];
    CtrY2rConvert422Rgba8(y_plane, v_plane, u_plane, 16u, 8u, 0xffu, false, swapped_uv);
    const bool uv_refused = !CtrY2rJudgeRgba8(swapped_uv, linear, 16u, 8u, said, sizeof(said)) &&
                            StartsWith(said, "pixel ");

    CHECK_TRUE(SUITE, "ctry2r: RGBA8 judge accepts linear and Morton-tiled ramps and refuses swapped layout or UV",
               CHECK_NONE, lin_ok && tiled_ok && layout_refused && uv_refused,
               "lin=%d tiled=%d layout_refused=%d uv_refused=%d (%s)",
               (int)lin_ok, (int)tiled_ok, (int)layout_refused, (int)uv_refused, said);
}
