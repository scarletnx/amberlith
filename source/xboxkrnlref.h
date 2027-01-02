// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_XBOXKRNLREF_H
#define AMBERLITH_XBOXKRNLREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for original Xbox XBE header magic, thread TLS layout
// below stack base, critical section LockCount balance, kernel contiguous
// allocation address range, and NV2A DMA pusher advance.

#define XBOX_XBE_MAGIC 0x48454258u
#define XBOX_KERNEL_BASE 0x80000000u

/// Observed original Xbox kernel and NV2A DMA invariants.
typedef struct {
    uint32_t xbe_magic;
    uint32_t stack_base;
    uint32_t tls_size;
    uint32_t tls_data_addr;
    int32_t critsec_lock_count;
    uint32_t contig_alloc_addr;
    uint32_t nv2a_dma_put;
    uint32_t nv2a_dma_get;
} XboxKrnlObserved;

/// Judges an original Xbox kernel and NV2A DMA observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool XboxJudgeKrnl(const XboxKrnlObserved *obs, char *out, size_t out_size);

#endif
