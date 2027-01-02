// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_PS5MLEREF_H
#define AMBERLITH_PS5MLEREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for PS5 Prospero raw SYSCALL (0F 05) FreeBSD carry-flag
// ABI: get_phys_page_size (705), ppoll (690), cap_fcntls_get (682), and
// numa_getaffinity/numa_setaffinity (693/694).

#define PS5_PHYS_PAGE_SIZE 0x4000u
#define PS5_ERRNO_EINVAL 22u
#define PS5_CAP_FCNTLS_ALL 0x7fffffffu

/// Observed PS5 Prospero raw SYSCALL ABI responses.
typedef struct {
    uint64_t phys_page_size;
    uint32_t phys_page_cf;
    uint64_t ppoll_bad_ts_rax;
    uint32_t ppoll_bad_ts_cf;
    uint64_t ppoll_ready_rax;
    uint32_t ppoll_ready_cf;
    uint64_t cap_fcntls_rax;
    uint32_t cap_fcntls_val;
    uint64_t numa_get_rax;
    uint64_t numa_get_mask;
    uint64_t numa_set_zero_rax;
    uint32_t numa_set_zero_cf;
    uint64_t numa_set_one_rax;
    uint32_t numa_set_one_cf;
} Ps5MleObserved;

/// Judges a PS5 Prospero raw SYSCALL observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool Ps5JudgeMle(const Ps5MleObserved *obs, char *out, size_t out_size);

#endif
