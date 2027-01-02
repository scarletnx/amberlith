// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps5mleref.h"

#include <stdio.h>

bool Ps5JudgeMle(const Ps5MleObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->phys_page_size != PS5_PHYS_PAGE_SIZE || obs->phys_page_cf != 0u) {
        snprintf(out, out_size, "get_phys_page_size gave 0x%llx cf=%lu, expected 0x%lx/0",
                 (unsigned long long)obs->phys_page_size, (unsigned long)obs->phys_page_cf,
                 (unsigned long)PS5_PHYS_PAGE_SIZE);
        return false;
    }
    if (obs->ppoll_bad_ts_rax != PS5_ERRNO_EINVAL || obs->ppoll_bad_ts_cf != 1u) {
        snprintf(out, out_size, "ppoll invalid tv_nsec gave rax=%llu cf=%lu, expected EINVAL/1",
                 (unsigned long long)obs->ppoll_bad_ts_rax, (unsigned long)obs->ppoll_bad_ts_cf);
        return false;
    }
    if (obs->ppoll_ready_rax != 1u || obs->ppoll_ready_cf != 0u) {
        snprintf(out, out_size, "ppoll ready stdout gave rax=%llu cf=%lu, expected 1/0",
                 (unsigned long long)obs->ppoll_ready_rax, (unsigned long)obs->ppoll_ready_cf);
        return false;
    }
    if (obs->cap_fcntls_rax != 0u || obs->cap_fcntls_val != PS5_CAP_FCNTLS_ALL) {
        snprintf(out, out_size, "cap_fcntls_get gave rax=%llu val=0x%08lx",
                 (unsigned long long)obs->cap_fcntls_rax, (unsigned long)obs->cap_fcntls_val);
        return false;
    }
    if (obs->numa_get_rax != 0u || obs->numa_get_mask != 1u) {
        snprintf(out, out_size, "numa_getaffinity gave rax=%llu mask=0x%llx",
                 (unsigned long long)obs->numa_get_rax,
                 (unsigned long long)obs->numa_get_mask);
        return false;
    }
    if (obs->numa_set_zero_rax != PS5_ERRNO_EINVAL || obs->numa_set_zero_cf != 1u ||
        obs->numa_set_one_rax != 0u || obs->numa_set_one_cf != 0u) {
        snprintf(out, out_size, "numa_setaffinity wrong: zero=(%llu,cf=%lu) one=(%llu,cf=%lu)",
                 (unsigned long long)obs->numa_set_zero_rax,
                 (unsigned long)obs->numa_set_zero_cf,
                 (unsigned long long)obs->numa_set_one_rax,
                 (unsigned long)obs->numa_set_one_cf);
        return false;
    }
    snprintf(out, out_size, "PS5 Prospero MLE ok: page=0x%lx ppoll=1 numa=1",
             (unsigned long)obs->phys_page_size);
    return true;
}
