// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdio.h>
#include <string.h>

#include "vitagxmref.h"

static uint32_t ClampByte(int32_t v) {
    if (v < 0) {
        return 0u;
    }
    if (v > 255) {
        return 255u;
    }
    return (uint32_t)v;
}

uint32_t VitaGxmYuvToRgba(uint8_t y, uint8_t u, uint8_t v, bool bt709) {
    // Fixed-point 8-bit-fraction limited-range BT.601 and BT.709 matrices.
    static const int32_t MATRIX[2][4] = {
        { 409, 100, 208, 516 }, // BT.601: rv, gu, gv, bu
        { 459, 55, 136, 541 },  // BT.709: rv, gu, gv, bu
    };
    const int32_t *const k = MATRIX[bt709 ? 1 : 0];
    const int32_t c = 298 * ((int32_t)y - 16);
    const int32_t d = (int32_t)u - 128;
    const int32_t e = (int32_t)v - 128;
    const uint32_t r = ClampByte((c + k[0] * e + 128) >> 8);
    const uint32_t g = ClampByte((c - k[1] * d - k[2] * e + 128) >> 8);
    const uint32_t b = ClampByte((c + k[3] * d + 128) >> 8);
    return r | (g << 8) | (b << 16) | 0xFF000000u;
}

void VitaGxmDecodeYuv420(const uint8_t *src, uint32_t width, uint32_t height, uint32_t stride,
                         uint32_t y_offset, uint32_t c_offset, VitaGxmYuvLayout layout,
                         bool bt709, uint32_t *out_rgba) {
    const bool packed = layout == VITA_GXM_YUV420P2_UV || layout == VITA_GXM_YUV420P2_VU;
    const bool first_v = layout == VITA_GXM_YUV420P2_VU || layout == VITA_GXM_YUV420P3_VU;
    const uint32_t ch = height / 2u;
    const uint32_t cs = stride / 2u;
    const uint32_t plane = cs * ch;

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint8_t luma = src[y_offset + y * stride + x];
            uint8_t u = 128u;
            uint8_t v = 128u;
            if (packed) {
                const uint8_t *const pair = src + c_offset + (y / 2u) * stride + (x / 2u) * 2u;
                u = pair[first_v ? 1u : 0u];
                v = pair[first_v ? 0u : 1u];
            } else {
                const uint32_t at = c_offset + (y / 2u) * cs + (x / 2u);
                u = src[at + (first_v ? plane : 0u)];
                v = src[at + (first_v ? 0u : plane)];
            }
            out_rgba[y * width + x] = VitaGxmYuvToRgba(luma, u, v, bt709);
        }
    }
}

static uint32_t Log2Pow2(uint32_t n) {
    uint32_t bits = 0u;
    while (n > 1u) {
        n >>= 1u;
        ++bits;
    }
    return bits;
}

uint32_t VitaGxmSwizzleIndex(uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    const uint32_t min_dim = width < height ? width : height;
    const uint32_t k = Log2Pow2(min_dim);
    const uint32_t mask = min_dim - 1u;
    const uint32_t mx = x & mask;
    const uint32_t my = y & mask;
    uint32_t morton = 0u;
    for (uint32_t b = 0; b < k; ++b) {
        morton |= ((my >> b) & 1u) << (2u * b);
        morton |= ((mx >> b) & 1u) << (2u * b + 1u);
    }
    const uint32_t upper = (x >> k) | (y >> k);
    return (upper << (2u * k)) | morton;
}

uint32_t VitaGxmTileIndex(uint32_t x, uint32_t y, uint32_t width) {
    const uint32_t tiles_x = (width + 31u) >> 5u;
    const uint32_t tile = (x >> 5u) + tiles_x * (y >> 5u);
    const uint32_t in_tile = (x & 31u) | ((y & 31u) << 5u);
    return (tile << 10u) | in_tile;
}

void VitaGxmSwizzleEncode(const uint8_t *linear, uint8_t *swizzled, uint32_t width,
                          uint32_t height, uint32_t elem_bytes) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t idx = VitaGxmSwizzleIndex(x, y, width, height);
            memcpy(swizzled + (size_t)idx * elem_bytes,
                   linear + ((size_t)y * width + x) * elem_bytes, elem_bytes);
        }
    }
}

void VitaGxmSwizzleDecode(const uint8_t *swizzled, uint8_t *linear, uint32_t width,
                          uint32_t height, uint32_t elem_bytes) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t idx = VitaGxmSwizzleIndex(x, y, width, height);
            memcpy(linear + ((size_t)y * width + x) * elem_bytes,
                   swizzled + (size_t)idx * elem_bytes, elem_bytes);
        }
    }
}

void VitaGxmTileEncode(const uint8_t *linear, uint8_t *tiled, uint32_t width, uint32_t height,
                       uint32_t elem_bytes) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t idx = VitaGxmTileIndex(x, y, width);
            memcpy(tiled + (size_t)idx * elem_bytes,
                   linear + ((size_t)y * width + x) * elem_bytes, elem_bytes);
        }
    }
}

void VitaGxmTileDecode(const uint8_t *tiled, uint8_t *linear, uint32_t width, uint32_t height,
                       uint32_t elem_bytes) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t idx = VitaGxmTileIndex(x, y, width);
            memcpy(linear + ((size_t)y * width + x) * elem_bytes,
                   tiled + (size_t)idx * elem_bytes, elem_bytes);
        }
    }
}

void VitaGxmUnpackRgb24(const uint8_t *src, uint32_t offset, uint32_t width, uint32_t height,
                        uint32_t byte_stride, bool bgr, uint32_t *out_rgba) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint8_t *const p = src + offset + (size_t)y * byte_stride + (size_t)x * 3u;
            const uint32_t r = bgr ? p[2] : p[0];
            const uint32_t g = p[1];
            const uint32_t b = bgr ? p[0] : p[2];
            out_rgba[y * width + x] = r | (g << 8) | (b << 16) | 0xFF000000u;
        }
    }
}

void VitaGxmPackRgb24(const uint32_t *rgba, uint8_t *dst, uint32_t offset, uint32_t width,
                      uint32_t height, uint32_t byte_stride, bool bgr) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t word = rgba[y * width + x];
            uint8_t *const p = dst + offset + (size_t)y * byte_stride + (size_t)x * 3u;
            p[0] = (uint8_t)(bgr ? (word >> 16) : word);
            p[1] = (uint8_t)(word >> 8);
            p[2] = (uint8_t)(bgr ? word : (word >> 16));
        }
    }
}

void VitaGxmLayoutPicture(const uint8_t *y_plane, const uint8_t *u_plane, const uint8_t *v_plane,
                          uint32_t width, uint32_t height, uint32_t pitch,
                          VitaGxmYuvLayout layout, uint8_t *dst) {
    const uint32_t total = pitch * height * 3u / 2u;
    memset(dst, 0, total);
    for (uint32_t y = 0; y < height; ++y) {
        memcpy(dst + (size_t)y * pitch, y_plane + (size_t)y * width, width);
    }
    const uint32_t half_w = width / 2u;
    const uint32_t half_h = height / 2u;
    const uint32_t half_pitch = pitch / 2u;
    uint8_t *const chroma = dst + (size_t)pitch * height;
    const bool packed = layout == VITA_GXM_YUV420P2_UV || layout == VITA_GXM_YUV420P2_VU;
    const bool first_v = layout == VITA_GXM_YUV420P2_VU || layout == VITA_GXM_YUV420P3_VU;

    for (uint32_t y = 0; y < half_h; ++y) {
        for (uint32_t x = 0; x < half_w; ++x) {
            const uint8_t u = u_plane[(size_t)y * half_w + x];
            const uint8_t v = v_plane[(size_t)y * half_w + x];
            if (packed) {
                chroma[(size_t)y * pitch + (size_t)x * 2u] = first_v ? v : u;
                chroma[(size_t)y * pitch + (size_t)x * 2u + 1u] = first_v ? u : v;
            } else {
                const uint8_t *const first = first_v ? v_plane : u_plane;
                const uint8_t *const second = first_v ? u_plane : v_plane;
                chroma[(size_t)y * half_pitch + x] = first[(size_t)y * half_w + x];
                chroma[(size_t)half_pitch * half_h + (size_t)y * half_pitch + x] =
                    second[(size_t)y * half_w + x];
            }
        }
    }
}

bool VitaGxmJudgeRgba(const uint32_t *got, uint32_t stride, const uint32_t *want, uint32_t width,
                      uint32_t height, uint32_t max_channel_diff, char *out, size_t out_size) {
    uint32_t wrong = 0;
    uint32_t first_x = 0;
    uint32_t first_y = 0;
    uint32_t first_got = 0;
    uint32_t first_want = 0;
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t g = got[y * stride + x];
            const uint32_t w = want[y * width + x];
            bool match = true;
            if (max_channel_diff == 0u) {
                match = g == w;
            } else {
                for (uint32_t c = 0; c < 4u; ++c) {
                    const int32_t gc = (int32_t)((g >> (c * 8u)) & 0xFFu);
                    const int32_t wc = (int32_t)((w >> (c * 8u)) & 0xFFu);
                    const int32_t d = gc > wc ? gc - wc : wc - gc;
                    if ((uint32_t)d > max_channel_diff) {
                        match = false;
                        break;
                    }
                }
            }
            if (!match) {
                if (wrong == 0u) {
                    first_x = x;
                    first_y = y;
                    first_got = g;
                    first_want = w;
                }
                ++wrong;
            }
        }
    }
    if (wrong == 0u) {
        if (out != NULL && out_size > 0u) {
            snprintf(out, out_size, "%ux%u pixels matched within %u", (unsigned)width,
                     (unsigned)height, (unsigned)max_channel_diff);
        }
        return true;
    }
    if (out != NULL && out_size > 0u) {
        snprintf(out, out_size,
                 "%u of %u pixels wrong; first (%u,%u) is 0x%08x, expected 0x%08x",
                 (unsigned)wrong, (unsigned)(width * height), (unsigned)first_x,
                 (unsigned)first_y, (unsigned)first_got, (unsigned)first_want);
    }
    return false;
}
