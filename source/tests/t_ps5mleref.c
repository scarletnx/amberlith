// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ps5mleref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferencePs5Mle(void) {
    const Ps5MleObserved good = {
        .phys_page_size = PS5_PHYS_PAGE_SIZE,
        .phys_page_cf = 0u,
        .ppoll_bad_ts_rax = PS5_ERRNO_EINVAL,
        .ppoll_bad_ts_cf = 1u,
        .ppoll_ready_rax = 1u,
        .ppoll_ready_cf = 0u,
        .cap_fcntls_rax = 0u,
        .cap_fcntls_val = PS5_CAP_FCNTLS_ALL,
        .numa_get_rax = 0u,
        .numa_get_mask = 1u,
        .numa_set_zero_rax = PS5_ERRNO_EINVAL,
        .numa_set_zero_cf = 1u,
        .numa_set_one_rax = 0u,
        .numa_set_one_cf = 0u,
    };
    char said[160];
    const bool ok = Ps5JudgeMle(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "ps5mle: Prospero syscall judge accepts 16 KiB page, ppoll CF ABI and NUMA checks",
               CHECK_NONE, ok && StartsWith(said, "PS5 Prospero MLE ok:"),
               "good PS5 MLE gave ok=%d (%s)", (int)ok, said);

    Ps5MleObserved bad_page = good;
    bad_page.phys_page_size = 0x1000u;
    const bool page_ref = !Ps5JudgeMle(&bad_page, said, sizeof(said)) &&
                          StartsWith(said, "get_phys_page_size");

    Ps5MleObserved bad_cf = good;
    bad_cf.ppoll_bad_ts_cf = 0u;
    const bool cf_ref = !Ps5JudgeMle(&bad_cf, said, sizeof(said)) &&
                        StartsWith(said, "ppoll invalid");

    Ps5MleObserved bad_cap = good;
    bad_cap.cap_fcntls_val = 0u;
    const bool cap_ref = !Ps5JudgeMle(&bad_cap, said, sizeof(said)) &&
                         StartsWith(said, "cap_fcntls_get");

    Ps5MleObserved bad_numa = good;
    bad_numa.numa_set_zero_rax = 0u;
    bad_numa.numa_set_zero_cf = 0u;
    const bool numa_ref = !Ps5JudgeMle(&bad_numa, said, sizeof(said)) &&
                          StartsWith(said, "numa_setaffinity");

    CHECK_TRUE(SUITE, "ps5mle: Prospero syscall judge refuses 4 KiB page, missing CF, bad cap or zero NUMA",
               CHECK_NONE, page_ref && cf_ref && cap_ref && numa_ref,
               "refusals page=%d cf=%d cap=%d numa=%d",
               (int)page_ref, (int)cf_ref, (int)cap_ref, (int)numa_ref);
}
