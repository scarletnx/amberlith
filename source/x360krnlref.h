// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_X360KRNLREF_H
#define AMBERLITH_X360KRNLREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for Xbox 360 Xenon 6-thread KPCR layout, 512 MiB
// physical address translation, kernel version/hardware info exports, and
// XEX2 header encryption/LZX refusal.

#define X360_KPCR_BASE 0x80000000u
#define X360_KPCR_STRIDE 0x1000u
#define X360_PHYS_MASK 0x1fffffffu
#define X360_NUM_HW_THREADS 6u
#define X360_XEX2_MAGIC 0x58455832u

/// Observed Xbox 360 Xenon/kernel/XEX2 invariants.
typedef struct {
    uint32_t thr0_kpcr;
    uint32_t thr5_kpcr;
    uint32_t thr5_tid;
    uint32_t xlate_uncached_in;
    uint32_t xlate_uncached_out;
    uint32_t xlate_cached_in;
    uint32_t xlate_cached_out;
    uint16_t krnl_ver_major;
    uint8_t hw_num_cpus;
    uint32_t xex2_magic;
    bool xex2_refused_encrypted;
    bool xex2_refused_lzx;
} X360KrnlObserved;

/// Judges an Xbox 360 Xenon kernel and XEX2 observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool X360JudgeKrnl(const X360KrnlObserved *obs, char *out, size_t out_size);

#endif
