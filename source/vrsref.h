// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Shading rate image (VRS) conversion and judgement rules, worked out on the processor from the
/// Vulkan VK_NV_shading_rate_image and VK_KHR_fragment_shading_rate specifications.
///
/// Touches no graphics library, so the reference suite pins every rule here with no device.

/// Encodes an NV shading rate palette entry (0..15) into the VK_KHR_fragment_shading_rate
/// attachment byte: (log2(width) << 2) | log2(height). Out-of-range entries encode 1x1 (0).
uint8_t VrsKhrRate(uint32_t palette_entry);

/// Packs up to 16 four-bit palette entries into the 64-bit hardware palette word, entry i in
/// bits 4i..4i+3. Missing entries default to 5 (1x1 full rate).
uint64_t VrsPackPalette(const uint32_t *entries, uint32_t count);

/// Resamples a source shading rate image of @p src_w by @p src_h texels (each @p src_texel by
/// @p src_texel pixels, holding 4-bit indices into @p palette) into a destination image of
/// @p dst_w by @p dst_h texels (each @p dst_texel_w by @p dst_texel_h pixels).
///
/// When @p use_khr is true, each output byte is the KHR attachment encoding; otherwise it is the
/// 4-bit palette index. When a destination texel covers multiple source texels, the finest
/// covered rate wins (smallest fragment area, breaking ties by smaller max dimension). Pixels
/// outside the source image clamp to full rate (1x1).
void VrsConvertImage(const uint8_t *src, uint32_t src_w, uint32_t src_h, uint32_t src_texel,
                     uint64_t palette, uint32_t dst_texel_w, uint32_t dst_texel_h, bool use_khr,
                     uint8_t *dst, uint32_t dst_w, uint32_t dst_h);

/// Compares a produced shading rate image @p got against @p want (@p width by @p height bytes).
/// Returns true when every texel matches, else writes the first mismatch into @p out.
bool VrsJudgeImage(const uint8_t *got, const uint8_t *want, uint32_t width, uint32_t height,
                   char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
