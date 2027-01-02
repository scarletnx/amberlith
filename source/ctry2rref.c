// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ctry2rref.h"

#include <stdio.h>

static int32_t FloorShiftRight(int32_t x, int shift) {
    if (x >= 0) {
        return x >> shift;
    }
    const uint32_t mag = (uint32_t)(-(x + 1)) + 1u;
    const uint32_t q = (mag + ((1u << shift) - 1u)) >> shift;
    return -(int32_t)q;
}

static uint8_t ClampByte(int32_t x) {
    if (x < 0) {
        return 0u;
    }
    if (x > 255) {
        return 255u;
    }
    return (uint8_t)x;
}

uint32_t CtrY2rBt601Rgba8(uint8_t y, uint8_t u, uint8_t v, uint8_t alpha) {
    // 3DS Y2R ITU-R BT.601 coefficients (2.8 matrix entries, signed 11.5 offsets):
    // C0=0x100, C1=0x166, C2=0xB6, C3=0x58, C4=0x1C5, O5=-0x166F, O6=+0x10EE, O7=-0x1C5B.
    const int32_t cy = 0x100 * (int32_t)y;
    const int32_t r_raw = cy + 0x166 * (int32_t)v;
    const int32_t g_raw = cy - 0x0b6 * (int32_t)v - 0x058 * (int32_t)u;
    const int32_t b_raw = cy + 0x1c5 * (int32_t)u;

    const int32_t r = FloorShiftRight(FloorShiftRight(r_raw, 3) - 0x166f + 0x18, 5);
    const int32_t g = FloorShiftRight(FloorShiftRight(g_raw, 3) + 0x10ee + 0x18, 5);
    const int32_t b = FloorShiftRight(FloorShiftRight(b_raw, 3) - 0x1c5b + 0x18, 5);

    return ((uint32_t)ClampByte(r) << 24) | ((uint32_t)ClampByte(g) << 16) |
           ((uint32_t)ClampByte(b) << 8) | (uint32_t)alpha;
}

size_t CtrY2rMortonIndex(uint32_t x, uint32_t y, uint32_t width) {
    const uint32_t tile_x = x >> 3;
    const uint32_t tile_y = y >> 3;
    const uint32_t tiles_per_row = width >> 3;
    const uint32_t lx = x & 7u;
    const uint32_t ly = y & 7u;
    const uint32_t morton = (lx & 1u) | ((ly & 1u) << 1) | ((lx & 2u) << 1) |
                            ((ly & 2u) << 2) | ((lx & 4u) << 2) | ((ly & 4u) << 3);
    return (size_t)((tile_y * tiles_per_row + tile_x) * 64u + morton);
}

void CtrY2rConvert422Rgba8(const uint8_t *y_plane, const uint8_t *u_plane, const uint8_t *v_plane,
                           uint32_t width, uint32_t height, uint8_t alpha, bool tiled,
                           uint32_t *out_rgba) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const size_t y_idx = (size_t)(y * width + x);
            const size_t uv_idx = (size_t)(y * (width >> 1) + (x >> 1));
            const uint32_t px = CtrY2rBt601Rgba8(y_plane[y_idx], u_plane[uv_idx], v_plane[uv_idx], alpha);
            const size_t dst = tiled ? CtrY2rMortonIndex(x, y, width) : y_idx;
            out_rgba[dst] = px;
        }
    }
}

bool CtrY2rJudgeRgba8(const uint32_t *got, const uint32_t *expected, uint32_t width,
                      uint32_t height, char *out, size_t out_size) {
    if (got == NULL || expected == NULL) {
        snprintf(out, out_size, "null pixel buffer");
        return false;
    }
    const size_t total = (size_t)width * (size_t)height;
    for (size_t i = 0; i < total; ++i) {
        if (got[i] != expected[i]) {
            snprintf(out, out_size, "pixel %zu was 0x%08lx, expected 0x%08lx",
                     i, (unsigned long)got[i], (unsigned long)expected[i]);
            return false;
        }
    }
    snprintf(out, out_size, "all %zu RGBA8 pixels matched BT.601 Y2R reference", total);
    return true;
}
