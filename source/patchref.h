// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_PATCHREF_H
#define AMBERLITH_PATCHREF_H

#include <stddef.h>
#include <stdint.h>

/// Apply an IPS (PATCH..EOF) or IPS32 (IPS32..EEOF) patch to @p target[0..target_len) with
/// @p header_skip subtracted from record offsets. Atomic: validates all records before writing.
/// Returns 0 on success or -1 on format/bounds error.
int32_t PatchIpsApply(const uint8_t *patch, size_t patch_len, uint8_t *target, size_t target_len,
                      size_t header_skip);

/// Extract `@nsobid-<hex>` build ID from a PCHTXT document into @p out_id (zero-padded to 32B).
/// Returns 1 if found, 0 if absent, -1 on malformed hex.
int32_t PatchPchtxtBuildId(const uint8_t *text, size_t text_len, uint8_t out_id[32]);

/// Apply a PCHTXT patch to @p target[0..target_len) with @p header_skip. Atomic: validates all
/// enabled records before writing. Returns 0 on success or -1 on format/bounds error.
int32_t PatchPchtxtApply(const uint8_t *text, size_t text_len, uint8_t *target, size_t target_len,
                         size_t header_skip);

#endif
