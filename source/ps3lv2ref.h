// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_PS3LV2REF_H
#define AMBERLITH_PS3LV2REF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for PS3 LV2 user memory allocation, alignment/flag error codes,
// double-free refusal, budget accounting, and Cell timebase frequency (PS3 LV2 specification).

#define PS3_LV2_OK 0u
#define PS3_LV2_EINVAL 0x80010002u
#define PS3_LV2_EALIGN 0x80010016u
#define PS3_LV2_ALLOC_1M 0x00100000u
#define PS3_LV2_ALLOC_64K 0x00010000u
#define PS3_LV2_TIMEBASE_HZ 79800000ull

/// Observed LV2 memory syscall results, user memory budget deltas, and timebase frequency.
typedef struct {
    uint32_t alloc_1m_res;
    uint32_t alloc_64k_res;
    uint32_t alloc_misaligned_res;
    uint32_t alloc_bad_flags_res;
    uint32_t avail_before;
    uint32_t avail_after_alloc;
    uint32_t free_1m_res;
    uint32_t double_free_res;
    uint32_t free_64k_res;
    uint32_t avail_after_free;
    uint64_t timebase_hz;
} Ps3Lv2MemObserved;

/// Judges an LV2 memory/timebase observation against the PS3 LV2 specification.
bool Ps3JudgeLv2Mem(const Ps3Lv2MemObserved *obs, char *out, size_t out_size);

#endif
