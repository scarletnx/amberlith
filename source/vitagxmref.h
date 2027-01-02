// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// The Vita GPU (SGX543 / sceGxm) texture layout and conversion rules, worked out on the
/// processor: YUV420 fixed-point BT.601 and BT.709 matrices, Morton Z-order swizzled and 32x32
/// tiled texture addressing, 24-bit RGB/BGR packing, and decoded picture plane layout.
///
/// Touches no console SDK, so the reference suite pins every rule here on the host build.

typedef enum {
    VITA_GXM_YUV420P2_UV, ///< 2-plane NV12: Y plane then interleaved U, V pairs
    VITA_GXM_YUV420P2_VU, ///< 2-plane NV21: Y plane then interleaved V, U pairs
    VITA_GXM_YUV420P3_UV, ///< 3-plane I420: Y plane, U plane, then V plane
    VITA_GXM_YUV420P3_VU, ///< 3-plane YV12: Y plane, V plane, then U plane
} VitaGxmYuvLayout;

/// Converts one limited-range Y, U, V triple to packed ABGR8 (red in low byte, alpha 0xFF)
/// using the SGX fixed-point BT.601 (bt709=false) or BT.709 (bt709=true) matrix.
uint32_t VitaGxmYuvToRgba(uint8_t y, uint8_t u, uint8_t v, bool bt709);

/// Decodes a @p width by @p height YUV420 surface (@p stride >= @p width, luma at @p y_offset,
/// chroma at @p c_offset) into @p out_rgba (@p width * @p height ABGR8 words).
void VitaGxmDecodeYuv420(const uint8_t *src, uint32_t width, uint32_t height, uint32_t stride,
                         uint32_t y_offset, uint32_t c_offset, VitaGxmYuvLayout layout,
                         bool bt709, uint32_t *out_rgba);

/// Element index in a PowerVR Morton Z-order swizzled texture of power-of-two @p width by
/// @p height for linear element (@p x, @p y).
uint32_t VitaGxmSwizzleIndex(uint32_t x, uint32_t y, uint32_t width, uint32_t height);

/// Element index in a 32x32 tiled texture of @p width elements across for linear element
/// (@p x, @p y).
uint32_t VitaGxmTileIndex(uint32_t x, uint32_t y, uint32_t width);

/// Encodes linear rows (@p width by @p height elements of @p elem_bytes) into Morton swizzled
/// order, and decodes back.
void VitaGxmSwizzleEncode(const uint8_t *linear, uint8_t *swizzled, uint32_t width,
                          uint32_t height, uint32_t elem_bytes);
void VitaGxmSwizzleDecode(const uint8_t *swizzled, uint8_t *linear, uint32_t width,
                          uint32_t height, uint32_t elem_bytes);

/// Encodes linear rows into 32x32 tiled order (spanning whole 32x32 tiles), and decodes back.
void VitaGxmTileEncode(const uint8_t *linear, uint8_t *tiled, uint32_t width, uint32_t height,
                       uint32_t elem_bytes);
void VitaGxmTileDecode(const uint8_t *tiled, uint8_t *linear, uint32_t width, uint32_t height,
                       uint32_t elem_bytes);

/// Unpacks a 24-bit surface at byte offset @p offset with row stride @p byte_stride into ABGR8
/// words (alpha 0xFF). When @p bgr is false, bytes in memory are R, G, B; when true, B, G, R.
void VitaGxmUnpackRgb24(const uint8_t *src, uint32_t offset, uint32_t width, uint32_t height,
                        uint32_t byte_stride, bool bgr, uint32_t *out_rgba);

/// Packs ABGR8 words into a 24-bit surface at byte offset @p offset with row stride
/// @p byte_stride, leaving bytes outside the active pixels untouched.
void VitaGxmPackRgb24(const uint32_t *rgba, uint8_t *dst, uint32_t offset, uint32_t width,
                      uint32_t height, uint32_t byte_stride, bool bgr);

/// Lays out tightly packed Y, U and V planes of a @p width by @p height (even) picture into a
/// @p pitch-aligned output buffer (@p pitch * @p height * 3 / 2 bytes), zeroing row padding.
void VitaGxmLayoutPicture(const uint8_t *y_plane, const uint8_t *u_plane, const uint8_t *v_plane,
                          uint32_t width, uint32_t height, uint32_t pitch,
                          VitaGxmYuvLayout layout, uint8_t *dst);

/// Compares @p got against @p want (@p width by @p height ABGR8 pixels, @p stride pixels per
/// row in @p got), allowing at most @p max_channel_diff per 8-bit channel (0 for exact).
bool VitaGxmJudgeRgba(const uint32_t *got, uint32_t stride, const uint32_t *want, uint32_t width,
                      uint32_t height, uint32_t max_channel_diff, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
