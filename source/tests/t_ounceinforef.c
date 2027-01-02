// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ounceinforef.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceOunceInfo(void) {
    const OunceInfoObserved good = {
        .cntfrq_el0 = OUNCE_CNTFRQ_HZ,
        .cntvct_t0 = 1000ull,
        .cntpct_t1 = 1001ull,
        .alias_addr = OUNCE_ALIAS_ADDR,
        .alias_size = OUNCE_ALIAS_SIZE,
        .heap_addr = OUNCE_HEAP_ADDR,
        .heap_size = OUNCE_HEAP_SIZE,
        .stack_addr = OUNCE_STACK_ADDR,
        .stack_size = OUNCE_STACK_SIZE,
        .total_memory_size = OUNCE_APP_POOL_BYTES,
        .sys_resource_size = OUNCE_SYS_RESOURCE_BYTES,
        .total_non_sys_memory = OUNCE_APP_POOL_BYTES - OUNCE_SYS_RESOURCE_BYTES,
    };
    char said[160];
    const bool ok = OunceJudgeInfo(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "ounceinfo: Switch 2 judge accepts 31.25 MHz counter, 128 GiB alias, 12 GiB heap and pool",
               CHECK_NONE, ok && StartsWith(said, "Switch 2 info ok:"),
               "good Switch 2 info gave ok=%d (%s)", (int)ok, said);

    OunceInfoObserved bad_freq = good;
    bad_freq.cntfrq_el0 = 19200000ull;
    const bool freq_ref = !OunceJudgeInfo(&bad_freq, said, sizeof(said)) &&
                          StartsWith(said, "CNTFRQ_EL0");

    OunceInfoObserved bad_cnt = good;
    bad_cnt.cntpct_t1 = bad_cnt.cntvct_t0;
    const bool cnt_ref = !OunceJudgeInfo(&bad_cnt, said, sizeof(said)) &&
                         StartsWith(said, "system counter");

    OunceInfoObserved bad_alias = good;
    bad_alias.alias_size = 0x0000001000000000ull;
    const bool alias_ref = !OunceJudgeInfo(&bad_alias, said, sizeof(said)) &&
                           StartsWith(said, "alias region");

    OunceInfoObserved bad_pool = good;
    bad_pool.total_non_sys_memory = OUNCE_APP_POOL_BYTES;
    const bool pool_ref = !OunceJudgeInfo(&bad_pool, said, sizeof(said)) &&
                          StartsWith(said, "pool accounting");

    CHECK_TRUE(SUITE, "ounceinfo: Switch 2 judge refuses 19.2 MHz counter, flat tick, 64 GiB alias or bad pool",
               CHECK_NONE, freq_ref && cnt_ref && alias_ref && pool_ref,
               "refusals freq=%d cnt=%d alias=%d pool=%d",
               (int)freq_ref, (int)cnt_ref, (int)alias_ref, (int)pool_ref);
}
