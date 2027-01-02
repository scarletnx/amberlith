// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ps3lv2ref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferencePs3Lv2(void) {
    const Ps3Lv2MemObserved good = {
        .alloc_1m_res = PS3_LV2_OK,
        .alloc_64k_res = PS3_LV2_OK,
        .alloc_misaligned_res = PS3_LV2_EALIGN,
        .alloc_bad_flags_res = PS3_LV2_EINVAL,
        .avail_before = 0x0d500000u,
        .avail_after_alloc = 0x0d500000u - (PS3_LV2_ALLOC_1M + PS3_LV2_ALLOC_64K),
        .free_1m_res = PS3_LV2_OK,
        .double_free_res = PS3_LV2_EINVAL,
        .free_64k_res = PS3_LV2_OK,
        .avail_after_free = 0x0d500000u,
        .timebase_hz = PS3_LV2_TIMEBASE_HZ,
    };
    char said[160];
    const bool ok = Ps3JudgeLv2Mem(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "ps3lv2: memory budget and error code judge accepts LV2 specification answers",
               CHECK_NONE, ok && StartsWith(said, "LV2 memory budget"),
               "good LV2 observation gave ok=%d (%s)", (int)ok, said);

    Ps3Lv2MemObserved bad_align = good;
    bad_align.alloc_misaligned_res = PS3_LV2_EINVAL;
    const bool align_refused = !Ps3JudgeLv2Mem(&bad_align, said, sizeof(said)) &&
                               StartsWith(said, "misaligned 1 MiB");

    Ps3Lv2MemObserved bad_flags = good;
    bad_flags.alloc_bad_flags_res = PS3_LV2_OK;
    const bool flags_refused = !Ps3JudgeLv2Mem(&bad_flags, said, sizeof(said)) &&
                               StartsWith(said, "invalid page flag");

    Ps3Lv2MemObserved bad_drop = good;
    bad_drop.avail_after_alloc = good.avail_before;
    const bool drop_refused = !Ps3JudgeLv2Mem(&bad_drop, said, sizeof(said)) &&
                              StartsWith(said, "available user memory went");

    Ps3Lv2MemObserved bad_dfree = good;
    bad_dfree.double_free_res = PS3_LV2_OK;
    const bool dfree_refused = !Ps3JudgeLv2Mem(&bad_dfree, said, sizeof(said)) &&
                               StartsWith(said, "double free");

    Ps3Lv2MemObserved bad_restore = good;
    bad_restore.avail_after_free = good.avail_after_alloc;
    const bool restore_refused = !Ps3JudgeLv2Mem(&bad_restore, said, sizeof(said)) &&
                                 StartsWith(said, "available user memory after free");

    Ps3Lv2MemObserved bad_tb = good;
    bad_tb.timebase_hz = 80000000ull;
    const bool tb_refused = !Ps3JudgeLv2Mem(&bad_tb, said, sizeof(said)) &&
                            StartsWith(said, "timebase frequency");

    CHECK_TRUE(SUITE, "ps3lv2: memory judge refuses wrong error codes, broken budget accounting, or wrong timebase",
               CHECK_NONE,
               align_refused && flags_refused && drop_refused && dfree_refused && restore_refused && tb_refused,
               "refusals align=%d flags=%d drop=%d dfree=%d restore=%d tb=%d",
               (int)align_refused, (int)flags_refused, (int)drop_refused,
               (int)dfree_refused, (int)restore_refused, (int)tb_refused);
}
