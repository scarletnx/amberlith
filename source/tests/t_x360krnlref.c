// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../x360krnlref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceX360Krnl(void) {
    const X360KrnlObserved good = {
        .thr0_kpcr = 0x80000000u,
        .thr5_kpcr = 0x80005000u,
        .thr5_tid = 5u,
        .xlate_uncached_in = 0xa1234560u,
        .xlate_uncached_out = 0x01234560u,
        .xlate_cached_in = 0xc1234560u,
        .xlate_cached_out = 0x01234560u,
        .krnl_ver_major = 2u,
        .hw_num_cpus = 6u,
        .xex2_magic = X360_XEX2_MAGIC,
        .xex2_refused_encrypted = true,
        .xex2_refused_lzx = true,
    };
    char said[160];
    const bool ok = X360JudgeKrnl(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "x360krnl: Xenon kernel judge accepts 6-thread KPCR, 512 MiB xlate and XEX2 checks",
               CHECK_NONE, ok && StartsWith(said, "Xbox 360 Xenon ok:"),
               "good X360 kernel gave ok=%d (%s)", (int)ok, said);

    X360KrnlObserved bad_kpcr = good;
    bad_kpcr.thr5_kpcr = 0x80000000u;
    const bool kpcr_ref = !X360JudgeKrnl(&bad_kpcr, said, sizeof(said)) &&
                          StartsWith(said, "Xenon KPCR");

    X360KrnlObserved bad_xlate = good;
    bad_xlate.xlate_uncached_out = 0xa1234560u;
    const bool xlate_ref = !X360JudgeKrnl(&bad_xlate, said, sizeof(said)) &&
                           StartsWith(said, "512 MiB physical");

    X360KrnlObserved bad_cpus = good;
    bad_cpus.hw_num_cpus = 3u;
    const bool cpus_ref = !X360JudgeKrnl(&bad_cpus, said, sizeof(said)) &&
                          StartsWith(said, "kernel info");

    X360KrnlObserved bad_xex = good;
    bad_xex.xex2_refused_lzx = false;
    const bool xex_ref = !X360JudgeKrnl(&bad_xex, said, sizeof(said)) &&
                         StartsWith(said, "XEX2 checks");

    CHECK_TRUE(SUITE, "x360krnl: Xenon kernel judge refuses bad KPCR, xlate, CPU count or XEX2 policy",
               CHECK_NONE, kpcr_ref && xlate_ref && cpus_ref && xex_ref,
               "refusals kpcr=%d xlate=%d cpus=%d xex=%d",
               (int)kpcr_ref, (int)xlate_ref, (int)cpus_ref, (int)xex_ref);
}
