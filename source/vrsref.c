// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdio.h>

#include "vrsref.h"

// VK_NV_shading_rate_image palette entry (0..15) to VK_KHR_fragment_shading_rate attachment byte
// ((log2(width) << 2) | log2(height)):
//   0: no invocations -> coarsest 4x4 (10)
//   1..5: 16/8/4/2/1 invocations per pixel -> 1x1 (0)
//   6: 2x1 (4), 7: 1x2 (1), 8: 2x2 (5), 9: 4x2 (9), 10: 2x4 (6), 11: 4x4 (10)
//   12..15: reserved -> 1x1 (0)
static const uint8_t KHR_TABLE[16] = {
    10u, 0u, 0u, 0u, 0u, 0u, 4u, 1u, 5u, 9u, 6u, 10u, 0u, 0u, 0u, 0u,
};

uint8_t VrsKhrRate(uint32_t palette_entry) {
    return palette_entry < 16u ? KHR_TABLE[palette_entry] : 0u;
}

uint64_t VrsPackPalette(const uint32_t *entries, uint32_t count) {
    uint64_t packed = 0x5555555555555555ull;
    if (entries == NULL) {
        return packed;
    }
    const uint32_t n = count < 16u ? count : 16u;
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t shift = (uint64_t)i * 4u;
        packed = (packed & ~(0xFull << shift)) | ((uint64_t)(entries[i] & 0xFu) << shift);
    }
    return packed;
}

/// Ranking key for comparing shading rate fineness: smaller area first, then smaller max axis,
/// then smaller width. Lower score is finer (1x1 = 0x010101, 4x4 = 0x100404).
static uint32_t RateFineness(uint8_t khr_rate) {
    const uint32_t w = 1u << ((khr_rate >> 2) & 3u);
    const uint32_t h = 1u << (khr_rate & 3u);
    const uint32_t max_dim = w > h ? w : h;
    return (w * h << 16) | (max_dim << 8) | w;
}

void VrsConvertImage(const uint8_t *src, uint32_t src_w, uint32_t src_h, uint32_t src_texel,
                     uint64_t palette, uint32_t dst_texel_w, uint32_t dst_texel_h, bool use_khr,
                     uint8_t *dst, uint32_t dst_w, uint32_t dst_h) {
    if (dst == NULL || dst_w == 0u || dst_h == 0u || src_texel == 0u || dst_texel_w == 0u ||
        dst_texel_h == 0u) {
        return;
    }
    for (uint32_t dy = 0; dy < dst_h; ++dy) {
        const uint32_t py0 = dy * dst_texel_h;
        const uint32_t py1 = py0 + dst_texel_h - 1u;
        const uint32_t sy0 = py0 / src_texel;
        const uint32_t sy1 = py1 / src_texel;
        for (uint32_t dx = 0; dx < dst_w; ++dx) {
            const uint32_t px0 = dx * dst_texel_w;
            const uint32_t px1 = px0 + dst_texel_w - 1u;
            const uint32_t sx0 = px0 / src_texel;
            const uint32_t sx1 = px1 / src_texel;

            uint8_t best_val = use_khr ? 10u : 0u;
            uint32_t best_score = 0xFFFFFFFFu;
            bool any_outside = false;

            for (uint32_t sy = sy0; sy <= sy1; ++sy) {
                for (uint32_t sx = sx0; sx <= sx1; ++sx) {
                    if (src == NULL || sx >= src_w || sy >= src_h) {
                        any_outside = true;
                        continue;
                    }
                    const uint32_t idx = (uint32_t)src[sy * src_w + sx] & 0xFu;
                    const uint32_t entry = (uint32_t)((palette >> (idx * 4u)) & 0xFu);
                    const uint8_t khr = VrsKhrRate(entry);
                    const uint32_t score = RateFineness(khr);
                    if (score < best_score) {
                        best_score = score;
                        best_val = use_khr ? khr : (uint8_t)idx;
                    }
                }
            }
            if (any_outside) {
                const uint32_t full_score = RateFineness(0u);
                if (full_score < best_score) {
                    best_val = use_khr ? 0u : 5u;
                }
            }
            dst[dy * dst_w + dx] = best_val;
        }
    }
}

bool VrsJudgeImage(const uint8_t *got, const uint8_t *want, uint32_t width, uint32_t height,
                   char *out, size_t out_size) {
    uint32_t wrong = 0;
    uint32_t first_x = 0;
    uint32_t first_y = 0;
    uint8_t first_got = 0;
    uint8_t first_want = 0;
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t i = y * width + x;
            if (got[i] != want[i]) {
                if (wrong == 0u) {
                    first_x = x;
                    first_y = y;
                    first_got = got[i];
                    first_want = want[i];
                }
                ++wrong;
            }
        }
    }
    if (wrong == 0u) {
        if (out != NULL && out_size > 0u) {
            snprintf(out, out_size, "%ux%u shading rate texels matched", (unsigned)width,
                     (unsigned)height);
        }
        return true;
    }
    if (out != NULL && out_size > 0u) {
        snprintf(out, out_size, "%u of %u texels wrong; first (%u,%u) is 0x%02x, expected 0x%02x",
                 (unsigned)wrong, (unsigned)(width * height), (unsigned)first_x,
                 (unsigned)first_y, (unsigned)first_got, (unsigned)first_want);
    }
    return false;
}
