// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ounceinforef.h"

#include <stdio.h>

bool OunceJudgeInfo(const OunceInfoObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->cntfrq_el0 != OUNCE_CNTFRQ_HZ) {
        snprintf(out, out_size, "CNTFRQ_EL0 was %llu Hz, expected %llu Hz",
                 (unsigned long long)obs->cntfrq_el0, (unsigned long long)OUNCE_CNTFRQ_HZ);
        return false;
    }
    if (obs->cntpct_t1 <= obs->cntvct_t0) {
        snprintf(out, out_size, "system counter did not advance: vct=%llu pct=%llu",
                 (unsigned long long)obs->cntvct_t0, (unsigned long long)obs->cntpct_t1);
        return false;
    }
    if (obs->alias_addr != OUNCE_ALIAS_ADDR || obs->alias_size != OUNCE_ALIAS_SIZE) {
        snprintf(out, out_size, "alias region wrong: addr=0x%llx size=0x%llx",
                 (unsigned long long)obs->alias_addr, (unsigned long long)obs->alias_size);
        return false;
    }
    if (obs->heap_addr != OUNCE_HEAP_ADDR || obs->heap_size != OUNCE_HEAP_SIZE) {
        snprintf(out, out_size, "heap region wrong: addr=0x%llx size=0x%llx",
                 (unsigned long long)obs->heap_addr, (unsigned long long)obs->heap_size);
        return false;
    }
    if (obs->stack_addr != OUNCE_STACK_ADDR || obs->stack_size != OUNCE_STACK_SIZE) {
        snprintf(out, out_size, "stack region wrong: addr=0x%llx size=0x%llx",
                 (unsigned long long)obs->stack_addr, (unsigned long long)obs->stack_size);
        return false;
    }
    const uint64_t want_non_sys = obs->total_memory_size - obs->sys_resource_size;
    if (obs->total_memory_size != OUNCE_APP_POOL_BYTES ||
        obs->sys_resource_size != OUNCE_SYS_RESOURCE_BYTES ||
        obs->total_non_sys_memory != want_non_sys) {
        snprintf(out, out_size, "pool accounting wrong: total=0x%llx sys=0x%llx non_sys=0x%llx",
                 (unsigned long long)obs->total_memory_size,
                 (unsigned long long)obs->sys_resource_size,
                 (unsigned long long)obs->total_non_sys_memory);
        return false;
    }
    snprintf(out, out_size, "Switch 2 info ok: freq=31.25MHz alias=128GiB heap=12GiB pool=9152MiB");
    return true;
}
