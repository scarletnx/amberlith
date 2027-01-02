// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps4kernelref.h"

#include <stdio.h>

bool Ps4JudgeKernel(const Ps4KernelObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->fcntl_stdout_getfd < 0) {
        snprintf(out, out_size, "fcntl(1, F_GETFD) failed with %lld",
                 (long long)obs->fcntl_stdout_getfd);
        return false;
    }
    if (obs->fcntl_badfd_rc != -1 || obs->fcntl_badfd_errno != PS4_ORBIS_EBADF) {
        snprintf(out, out_size, "fcntl bad fd gave rc=%lld errno=%lu, expected -1/EBADF(%lu)",
                 (long long)obs->fcntl_badfd_rc, (unsigned long)obs->fcntl_badfd_errno,
                 (unsigned long)PS4_ORBIS_EBADF);
        return false;
    }
    if (obs->cpuset_ok_rc != 0 || obs->cpuset_mask_lo == 0u) {
        snprintf(out, out_size, "cpuset_getaffinity failed: rc=%lld mask_lo=0x%llx",
                 (long long)obs->cpuset_ok_rc, (unsigned long long)obs->cpuset_mask_lo);
        return false;
    }
    if (obs->cpuset_small_rc != -1 ||
        (obs->cpuset_small_errno != PS4_ORBIS_ERANGE &&
         obs->cpuset_small_errno != PS4_ORBIS_EINVAL)) {
        snprintf(out, out_size, "cpuset small size gave rc=%lld errno=%lu",
                 (long long)obs->cpuset_small_rc, (unsigned long)obs->cpuset_small_errno);
        return false;
    }
    if (obs->cpuset_badpid_rc != -1 || obs->cpuset_badpid_errno != PS4_ORBIS_ESRCH) {
        snprintf(out, out_size, "cpuset bad pid gave rc=%lld errno=%lu, expected -1/ESRCH(%lu)",
                 (long long)obs->cpuset_badpid_rc, (unsigned long)obs->cpuset_badpid_errno,
                 (unsigned long)PS4_ORBIS_ESRCH);
        return false;
    }
    if (obs->time_counter_freq == 0u || obs->time_counter_t1 <= obs->time_counter_t0) {
        snprintf(out, out_size, "process time counter invalid: freq=%llu t0=%llu t1=%llu",
                 (unsigned long long)obs->time_counter_freq,
                 (unsigned long long)obs->time_counter_t0,
                 (unsigned long long)obs->time_counter_t1);
        return false;
    }
    snprintf(out, out_size, "PS4 libkernel ok: EBADF=9 cpuset=0x%llx freq=%llu",
             (unsigned long long)obs->cpuset_mask_lo,
             (unsigned long long)obs->time_counter_freq);
    return true;
}
