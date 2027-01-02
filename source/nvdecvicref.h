// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Host reference judge for Host1x / NVDEC / VIC command stream framing and
// display controller multi-window pixel blending/scanout invariants.

/// Host1x channel opcodes (bits 31:28).
#define HOST1X_OP_SETCLASS 0x0u
#define HOST1X_OP_INCR     0x1u
#define HOST1X_OP_NONINCR  0x2u
#define HOST1X_OP_MASK     0x3u
#define HOST1X_OP_IMM      0x4u

/// Packs a Host1x SETCLASS word (class_id in bits 15:6, offset in 27:16, mask in 5:0).
uint32_t Host1xSetClass(uint16_t class_id, uint16_t offset, uint8_t mask);

/// Packs a Host1x INCR or NONINCR word (offset in bits 27:16, count in 15:0).
uint32_t Host1xOpcodeCount(uint8_t opcode, uint16_t offset, uint16_t count);

/// Packs a Host1x IMM word (offset in bits 27:16, imm12 in 11:0).
uint32_t Host1xImm(uint16_t offset, uint16_t imm12);

/// Returns true iff syncpoint @p current has reached @p threshold modulo 2^32.
bool Host1xSyncptReached(uint32_t current, uint32_t threshold);

/// Encodes an NVDEC/VIC 256-byte-aligned IOVA method argument (iova >> 8),
/// returning false if @p iova is not 256-byte aligned.
bool NvdecVicEncodeIova(uint64_t iova, uint32_t *out_arg);

/// Expands a B5G6R5 pixel to 0xFFBBGGRR RGBA8 matching display controller scanout.
uint32_t DcRgb565ToRgba(uint16_t h);

/// Display controller fixed-point (a * b + 128) / 255 rounding.
uint8_t DcMul255(uint8_t a, uint8_t b);

/// Display controller src-over blend (premultiplied or straight alpha).
uint32_t DcBlendOver(uint32_t src, uint32_t dst, bool premult);

/// Display controller constant-K1 blend (SRC=K1, DST=1-K1).
uint32_t DcBlendK1(uint32_t src, uint32_t dst, uint8_t k1);

/// FNV-1a 32-bit hash over an array of 0xAABBGGRR pixel words (little-endian bytes).
uint32_t DcHashRgbaWords(const uint32_t *pixels, size_t count);

#ifdef __cplusplus
}
#endif
