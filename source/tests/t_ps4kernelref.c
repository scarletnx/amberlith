// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ps4kernelref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferencePs4Kernel(void) {
    const Ps4KernelObserved good = {
        .fcntl_stdout_getfd = 0,
        .fcntl_badfd_rc = -1,
        .fcntl_badfd_errno = PS4_ORBIS_EBADF,
        .cpuset_ok_rc = 0,
        .cpuset_mask_lo = 0x3fu,
        .cpuset_small_rc = -1,
        .cpuset_small_errno = PS4_ORBIS_ERANGE,
        .cpuset_badpid_rc = -1,
        .cpuset_badpid_errno = PS4_ORBIS_ESRCH,
        .time_counter_freq = 1600000000ull,
        .time_counter_t0 = 100000ull,
        .time_counter_t1 = 3200000ull,
    };
    char said[160];
    const bool ok = Ps4JudgeKernel(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "ps4kernel: Orbis libkernel judge accepts fcntl EBADF, cpuset and time counter",
               CHECK_NONE, ok && StartsWith(said, "PS4 libkernel ok:"),
               "good PS4 kernel gave ok=%d (%s)", (int)ok, said);

    Ps4KernelObserved bad_fd = good;
    bad_fd.fcntl_badfd_errno = PS4_ORBIS_EINVAL;
    const bool fd_ref = !Ps4JudgeKernel(&bad_fd, said, sizeof(said)) &&
                        StartsWith(said, "fcntl bad fd");

    Ps4KernelObserved bad_mask = good;
    bad_mask.cpuset_mask_lo = 0u;
    const bool mask_ref = !Ps4JudgeKernel(&bad_mask, said, sizeof(said)) &&
                          StartsWith(said, "cpuset_getaffinity");

    Ps4KernelObserved bad_pid = good;
    bad_pid.cpuset_badpid_rc = 0;
    const bool pid_ref = !Ps4JudgeKernel(&bad_pid, said, sizeof(said)) &&
                         StartsWith(said, "cpuset bad pid");

    Ps4KernelObserved bad_clk = good;
    bad_clk.time_counter_t1 = bad_clk.time_counter_t0;
    const bool clk_ref = !Ps4JudgeKernel(&bad_clk, said, sizeof(said)) &&
                         StartsWith(said, "process time counter");

    CHECK_TRUE(SUITE, "ps4kernel: Orbis libkernel judge refuses bad errno, empty cpuset or flat clock",
               CHECK_NONE, fd_ref && mask_ref && pid_ref && clk_ref,
               "refusals fd=%d mask=%d pid=%d clk=%d",
               (int)fd_ref, (int)mask_ref, (int)pid_ref, (int)clk_ref);
}
