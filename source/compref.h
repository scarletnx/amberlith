// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_COMPREF_H
#define AMBERLITH_COMPREF_H

#include <stddef.h>
#include <stdint.h>

enum {
    COMP_OK = 0,
    COMP_E_FORMAT = -1,
    COMP_E_SPACE = -2,
    COMP_E_CHECK = -3,
    COMP_E_DICT = -4,
};

/// RFC 1950 Adler-32 checksum (pass @p init = 1u for a new stream).
uint32_t CompAdler32(uint32_t init, const uint8_t *data, size_t len);

/// Compress @p src into a RFC 1950 zlib stream (stored/fixed DEFLATE + Adler-32).
/// Returns compressed length (> 0), or 0 if @p dst_cap is too small.
size_t CompZlibDeflate(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

/// Decompress a RFC 1950 zlib stream (stored, fixed and dynamic DEFLATE + Adler-32).
/// Returns unpacked byte count (>= 0) or negative COMP_E_* code; never writes past @p dst_cap.
int32_t CompZlibInflate(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

/// Decompress a raw LZ4 block into @p dst. Returns unpacked length or negative COMP_E_*.
int32_t CompLz4Decompress(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

/// Decompress a Yaz0 container ("Yaz0" + 4-byte BE size + 8-byte reserved + stream).
/// Returns unpacked length or negative COMP_E_*.
int32_t CompYaz0Decompress(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

/// Decompress one RFC 8878 Zstandard frame (or skippable frame).
/// Writes consumed input bytes to @p used if non-NULL. Returns unpacked length or negative COMP_E_*.
int32_t CompZstdFrame(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                      size_t *used);

/// Decompress a standalone .lzma (13-byte header + LZMA1 range stream).
int32_t CompLzmaDecodeAlone(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

/// Decompress a raw headerless LZMA1 stream with explicit (lc, lp, pb).
int32_t CompLzmaDecodeRaw(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                          uint8_t lc, uint8_t lp, uint8_t pb);

#endif
