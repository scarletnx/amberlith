// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_OUNCEINFOREF_H
#define AMBERLITH_OUNCEINFOREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for Switch 2 (ounce) AArch64 system counter frequency
// (31.25 MHz) and Horizon GetInfo 39-bit address space and application pool
// memory geometry.

#define OUNCE_CNTFRQ_HZ 31250000ull
#define OUNCE_ALIAS_ADDR 0x0000000100000000ull
#define OUNCE_ALIAS_SIZE 0x0000002000000000ull
#define OUNCE_HEAP_ADDR 0x0000002100000000ull
#define OUNCE_HEAP_SIZE 0x0000000300000000ull
#define OUNCE_STACK_ADDR 0x0000002400000000ull
#define OUNCE_STACK_SIZE 0x0000000080000000ull
#define OUNCE_APP_POOL_BYTES 0x000000023c000000ull
#define OUNCE_SYS_RESOURCE_BYTES 0x0000000001000000ull

/// Observed Switch 2 system counter and Horizon GetInfo memory layout values.
typedef struct {
    uint64_t cntfrq_el0;
    uint64_t cntvct_t0;
    uint64_t cntpct_t1;
    uint64_t alias_addr;
    uint64_t alias_size;
    uint64_t heap_addr;
    uint64_t heap_size;
    uint64_t stack_addr;
    uint64_t stack_size;
    uint64_t total_memory_size;
    uint64_t sys_resource_size;
    uint64_t total_non_sys_memory;
} OunceInfoObserved;

/// Judges a Switch 2 (ounce) counter and GetInfo layout observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool OunceJudgeInfo(const OunceInfoObserved *obs, char *out, size_t out_size);

#endif
