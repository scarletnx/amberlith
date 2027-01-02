// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_CTRY2RREF_H
#define AMBERLITH_CTRY2RREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference model and judge for the 3DS Y2R hardware color-space conversion engine:
// ITU-R BT.601 fixed-point YUV->RGB conversion and 8x8 Morton tile layout.

/// Converts one Y, U, V sample with ITU-R BT.601 3DS Y2R hardware coefficients to packed
/// RGBA8 (R in bits 24..31, G in bits 16..23, B in bits 8..15, A in bits 0..7).
uint32_t CtrY2rBt601Rgba8(uint8_t y, uint8_t u, uint8_t v, uint8_t alpha);

/// Returns the pixel index in 8x8 Morton-tiled output for pixel (@p x, @p y) in an image of @p width.
size_t CtrY2rMortonIndex(uint32_t x, uint32_t y, uint32_t width);

/// Converts planar 4:2:2 YUV (@p width x @p height, width multiple of 8) into RGBA8 pixels,
/// either linearly (@p tiled == false) or in 8x8 Morton tiles (@p tiled == true).
void CtrY2rConvert422Rgba8(const uint8_t *y_plane, const uint8_t *u_plane, const uint8_t *v_plane,
                           uint32_t width, uint32_t height, uint8_t alpha, bool tiled,
                           uint32_t *out_rgba);

/// Judges @p got RGBA8 buffer against @p expected pixel-for-pixel.
/// Writes a concise diagnostic into @p out and returns true iff every pixel matches.
bool CtrY2rJudgeRgba8(const uint32_t *got, const uint32_t *expected, uint32_t width,
                      uint32_t height, char *out, size_t out_size);

#endif
