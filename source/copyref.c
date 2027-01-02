// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <string.h>

#include "copyref.h"

uint32_t CopyTexel(uint32_t x, uint32_t y, uint32_t layer) {
    // Red is x, green y, blue the layer with a high bit set, so no texel is nought in any
    // channel but red and green at the origin, and alpha a fixed value that no channel takes.
    return (x & 0xFFu) | (y & 0xFFu) << 8 | ((0x40u | layer) & 0xFFu) << 16 | 0xA5u << 24;
}

uint32_t CopyFullTexel(uint32_t x, uint32_t y) {
    const uint32_t r = (x & 1u) != 0u ? 0xFFu : 0u;
    const uint32_t g = (x & 2u) != 0u ? 0xFFu : 0u;
    const uint32_t b = (y & 1u) != 0u ? 0xFFu : 0u;
    const uint32_t a = (y & 2u) != 0u ? 0xFFu : 0u;
    return r | g << 8 | b << 16 | a << 24;
}

uint32_t CopyFormatBytes(CopyFormat format) {
    switch (format) {
    case COPY_RGB565:
    case COPY_BGR5A1:
        return 2u;
    case COPY_RGBA16F:
    case COPY_RGBA16:
        return 8u;
    default:
        return 4u;
    }
}

static bool Full(uint32_t texel, uint32_t shift) {
    return ((texel >> shift) & 0xFFu) != 0u;
}

uint32_t CopyUnormConvert(uint32_t value, uint32_t in_bits, uint32_t out_bits) {
    const uint32_t in_max = (1u << in_bits) - 1u;
    const uint32_t out_max = (1u << out_bits) - 1u;
    const uint32_t clamped = value > in_max ? in_max : value;
    return (uint32_t)(((uint64_t)clamped * out_max + in_max / 2u) / in_max);
}

uint32_t CopyFloatToUnorm(uint32_t float_bits, uint32_t out_max) {
    float f = 0.0f;
    memcpy(&f, &float_bits, sizeof(f));
    const double scaled = (double)f * (double)out_max;
    if (!(scaled > 0.0)) {
        return 0u;
    }
    if (scaled >= (double)out_max) {
        return out_max;
    }
    const uint32_t low = (uint32_t)scaled;
    const double fraction = scaled - (double)low;
    return low + (fraction > 0.5 || (fraction == 0.5 && (low & 1u) != 0u) ? 1u : 0u);
}

uint32_t CopyBgr5a1ToRgba8(uint16_t word) {
    const uint32_t b = CopyUnormConvert((uint32_t)(word & 0x1Fu), 5u, 8u);
    const uint32_t g = CopyUnormConvert((uint32_t)((word >> 5) & 0x1Fu), 5u, 8u);
    const uint32_t r = CopyUnormConvert((uint32_t)((word >> 10) & 0x1Fu), 5u, 8u);
    const uint32_t a = (word & 0x8000u) != 0u ? 0xFFu : 0u;
    return r | (g << 8) | (b << 16) | (a << 24);
}

uint32_t CopyMidTexel(uint32_t x, uint32_t y) {
    static const uint32_t THIRDS[4] = { 0x00u, 0x55u, 0xAAu, 0xFFu };
    const uint32_t r = THIRDS[x & 3u];
    const uint32_t g = THIRDS[y & 3u];
    const uint32_t b = THIRDS[(x + y) & 3u];
    const uint32_t a = THIRDS[(x ^ y) & 3u];
    return r | (g << 8) | (b << 16) | (a << 24);
}

void CopyConvertMid(uint32_t texel, CopyFormat format, uint8_t *out) {
    const uint32_t r = texel & 0xFFu;
    const uint32_t g = (texel >> 8) & 0xFFu;
    const uint32_t b = (texel >> 16) & 0xFFu;
    const uint32_t a = (texel >> 24) & 0xFFu;
    switch (format) {
    case COPY_RGBA8:
        out[0] = (uint8_t)r;
        out[1] = (uint8_t)g;
        out[2] = (uint8_t)b;
        out[3] = (uint8_t)a;
        break;
    case COPY_BGRA8:
        out[0] = (uint8_t)b;
        out[1] = (uint8_t)g;
        out[2] = (uint8_t)r;
        out[3] = (uint8_t)a;
        break;
    case COPY_RGB565: {
        const uint32_t word = (CopyUnormConvert(r, 8u, 5u) << 11) |
                              (CopyUnormConvert(g, 8u, 6u) << 5) | CopyUnormConvert(b, 8u, 5u);
        out[0] = (uint8_t)word;
        out[1] = (uint8_t)(word >> 8);
        break;
    }
    case COPY_BGR5A1: {
        const uint32_t word = CopyUnormConvert(b, 8u, 5u) | (CopyUnormConvert(g, 8u, 5u) << 5) |
                              (CopyUnormConvert(r, 8u, 5u) << 10) |
                              (CopyUnormConvert(a, 8u, 1u) << 15);
        out[0] = (uint8_t)word;
        out[1] = (uint8_t)(word >> 8);
        break;
    }
    case COPY_RGB10A2: {
        const uint32_t word = CopyUnormConvert(r, 8u, 10u) | (CopyUnormConvert(g, 8u, 10u) << 10) |
                              (CopyUnormConvert(b, 8u, 10u) << 20) |
                              (CopyUnormConvert(a, 8u, 2u) << 30);
        out[0] = (uint8_t)word;
        out[1] = (uint8_t)(word >> 8);
        out[2] = (uint8_t)(word >> 16);
        out[3] = (uint8_t)(word >> 24);
        break;
    }
    case COPY_RGBA16: {
        const uint32_t ch[4] = { r, g, b, a };
        for (uint32_t i = 0; i < 4u; ++i) {
            const uint32_t v = CopyUnormConvert(ch[i], 8u, 16u);
            out[i * 2u] = (uint8_t)v;
            out[i * 2u + 1u] = (uint8_t)(v >> 8);
        }
        break;
    }
    case COPY_RGBA16F:
        CopyConvert(texel, format, out);
        break;
    }
}

void CopyConvert(uint32_t texel, CopyFormat format, uint8_t *out) {
    const bool r = Full(texel, 0), g = Full(texel, 8), b = Full(texel, 16), a = Full(texel, 24);
    switch (format) {
    case COPY_RGBA8:
        out[0] = r ? 0xFFu : 0u, out[1] = g ? 0xFFu : 0u, out[2] = b ? 0xFFu : 0u;
        out[3] = a ? 0xFFu : 0u;
        break;
    case COPY_BGRA8:
        // Blue in the first byte, red in the third: the same channels in another order.
        out[0] = b ? 0xFFu : 0u, out[1] = g ? 0xFFu : 0u, out[2] = r ? 0xFFu : 0u;
        out[3] = a ? 0xFFu : 0u;
        break;
    case COPY_RGB565: {
        // Red in the top five bits of a 16-bit word, green the six below, blue the low five; no
        // alpha. Full is every bit of the field, whatever a converter rounds to.
        const uint32_t word = (r ? 0x1Fu << 11 : 0u) | (g ? 0x3Fu << 5 : 0u) | (b ? 0x1Fu : 0u);
        out[0] = (uint8_t)word;
        out[1] = (uint8_t)(word >> 8);
        break;
    }
    case COPY_BGR5A1: {
        const uint32_t word = (b ? 0x1Fu : 0u) | (g ? 0x1Fu << 5 : 0u) | (r ? 0x1Fu << 10 : 0u) |
                              (a ? 1u << 15 : 0u);
        out[0] = (uint8_t)word;
        out[1] = (uint8_t)(word >> 8);
        break;
    }
    case COPY_RGB10A2: {
        const uint32_t word = (r ? 0x3FFu : 0u) | (g ? 0x3FFu << 10 : 0u) |
                              (b ? 0x3FFu << 20 : 0u) | (a ? 3u << 30 : 0u);
        out[0] = (uint8_t)word;
        out[1] = (uint8_t)(word >> 8);
        out[2] = (uint8_t)(word >> 16);
        out[3] = (uint8_t)(word >> 24);
        break;
    }
    case COPY_RGBA16: {
        const bool channels[4] = { r, g, b, a };
        for (uint32_t i = 0; i < 4u; ++i) {
            out[i * 2u] = channels[i] ? 0xFFu : 0u;
            out[i * 2u + 1u] = channels[i] ? 0xFFu : 0u;
        }
        break;
    }
    case COPY_RGBA16F: {
        // One is 0x3c00 as a half, nought is nought.
        const bool channels[4] = { r, g, b, a };
        for (uint32_t i = 0; i < 4u; ++i) {
            out[i * 2u] = 0u;
            out[i * 2u + 1u] = channels[i] ? 0x3Cu : 0u;
        }
        break;
    }
    }
}

void CopyFlipped(uint32_t x, uint32_t y, uint32_t side, bool flip_x, bool flip_y, uint32_t *from_x,
                 uint32_t *from_y) {
    *from_x = flip_x ? side - 1u - x : x;
    *from_y = flip_y ? side - 1u - y : y;
}

uint32_t CopyFlippedLayer(uint32_t layer, uint32_t depth) {
    return depth - 1u - layer;
}

uint32_t CopyScaledColumn(uint32_t x, uint32_t scale) {
    // The centre of destination pixel x is (x + 0.5) / scale in the source, whose texel is the
    // whole part: x / scale, since the half never carries a whole scale over.
    return x / scale;
}

uint32_t CopyBufferOffset(uint32_t x, uint32_t y, uint32_t row_length, uint32_t bytes_per_texel) {
    return y * row_length + x * bytes_per_texel;
}
