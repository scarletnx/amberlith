// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_PS4KERNELREF_H
#define AMBERLITH_PS4KERNELREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for PS4 Orbis libkernel POSIX/BSD HLE semantics:
// fcntl/ioctl EBADF errno ABI, cpuset_getaffinity mask and size/level checks,
// and process time counter / frequency monotonicity.

#define PS4_ORBIS_EBADF 9u
#define PS4_ORBIS_ERANGE 34u
#define PS4_ORBIS_EINVAL 22u
#define PS4_ORBIS_ESRCH 3u

/// Observed PS4 libkernel HLE call results.
typedef struct {
    int64_t fcntl_stdout_getfd;
    int64_t fcntl_badfd_rc;
    uint32_t fcntl_badfd_errno;
    int64_t cpuset_ok_rc;
    uint64_t cpuset_mask_lo;
    int64_t cpuset_small_rc;
    uint32_t cpuset_small_errno;
    int64_t cpuset_badpid_rc;
    uint32_t cpuset_badpid_errno;
    uint64_t time_counter_freq;
    uint64_t time_counter_t0;
    uint64_t time_counter_t1;
} Ps4KernelObserved;

/// Judges a PS4 libkernel HLE observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool Ps4JudgeKernel(const Ps4KernelObserved *obs, char *out, size_t out_size);

#endif
