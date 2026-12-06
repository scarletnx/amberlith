// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Wimsy's texels (wimsyref.h, WimsyTexel), apart from the rest of its reference: whole-number work
// that the PS3's SPUs compile too (ps3/spu/amberlith_spu.c, ps3.mk), so the texels six SPUs work
// out are held to the ones the PPU does with the same code. C that GCC 9's SPU compiler and every
// frontend's compiler take alike.

#include <string.h>

#include "wimsyref.h"

void WimsyTexel(WimsyTexture texture, uint32_t level, uint32_t x, uint32_t y, uint8_t out[4]) {
    // The lane's levels, each far from its neighbours in some channel.
    static const uint8_t LANE[11][3] = {
        { 230, 40, 40 },  { 40, 200, 60 },  { 50, 80, 230 },   { 230, 210, 40 },
        { 220, 60, 210 }, { 40, 210, 220 }, { 240, 240, 240 }, { 240, 130, 30 },
        { 110, 50, 180 }, { 30, 110, 60 },  { 90, 90, 90 },
    };
    static const uint8_t STONE[4][3] = {
        { 96, 96, 104 }, { 124, 118, 110 }, { 84, 92, 100 }, { 136, 132, 126 }
    };
    out[3] = 255u;
    if (texture == WIMSY_TEXTURE_LANE) {
        memcpy(out, LANE[level < 11u ? level : 10u], 3u);
        return;
    }
    if (level >= 5u) {
        // The greys' mean, which smaller levels of a picture come to.
        out[0] = out[1] = out[2] = 110u;
        return;
    }
    // A stone is 128 texels of level nought. Each level is a fifth nearer the mean, as a level
    // made by averaging the one before loses its contrast.
    uint32_t stone = (x >> (7u - level)) * 73856093u ^ (y >> (7u - level)) * 19349663u;
    stone ^= stone >> 13;
    stone *= 0x5BD1E995u;
    stone ^= stone >> 15;
    for (uint32_t k = 0; k < 3u; ++k) {
        out[k] = (uint8_t)((STONE[stone & 3u][k] * (5u - level) + 110u * level + 2u) / 5u);
    }
}
