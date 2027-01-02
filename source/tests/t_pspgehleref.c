// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../pspgehleref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferencePspGeHle(void) {
    const PspGeHleObserved good = {
        .edram_addr = PSP_EDRAM_ADDR,
        .edram_size = PSP_EDRAM_SIZE,
        .bad_edram_size_rc = PSP_GE_ERR_INVALID_SIZE,
        .bad_trans_width_rc = PSP_GE_ERR_INVALID_VALUE,
        .unaligned_list_rc = PSP_GE_ERR_INVALID_PTR,
        .stalled_sync = PSP_GE_LIST_STALL,
        .dequeue_stalled_rc = PSP_GE_ERR_BUSY,
        .completed_sync = PSP_GE_LIST_DONE,
        .update_completed_rc = PSP_GE_ERR_ALREADY,
        .head_paused_sync = PSP_GE_LIST_PAUSED,
        .freed_list_sync_rc = PSP_GE_ERR_INVALID_ID,
    };
    char said[160];
    const bool ok = PspJudgeGeHle(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "pspgehle: sceGe_user judge accepts eDRAM geometry, stall/done/paused sync and errors",
               CHECK_NONE, ok && StartsWith(said, "PSP GE HLE ok:"),
               "good PSP GE HLE gave ok=%d (%s)", (int)ok, said);

    PspGeHleObserved bad_edram = good;
    bad_edram.edram_size = 0x00100000u;
    const bool edram_ref = !PspJudgeGeHle(&bad_edram, said, sizeof(said)) &&
                           StartsWith(said, "eDRAM geometry");

    PspGeHleObserved bad_align = good;
    bad_align.unaligned_list_rc = 0u;
    const bool align_ref = !PspJudgeGeHle(&bad_align, said, sizeof(said)) &&
                           StartsWith(said, "unaligned list");

    PspGeHleObserved bad_sync = good;
    bad_sync.stalled_sync = PSP_GE_LIST_DONE;
    const bool sync_ref = !PspJudgeGeHle(&bad_sync, said, sizeof(said)) &&
                          StartsWith(said, "list sync states");

    PspGeHleObserved bad_err = good;
    bad_err.dequeue_stalled_rc = 0u;
    const bool err_ref = !PspJudgeGeHle(&bad_err, said, sizeof(said)) &&
                         StartsWith(said, "queue error codes");

    CHECK_TRUE(SUITE, "pspgehle: sceGe_user judge refuses bad eDRAM, alignment, sync or queue errors",
               CHECK_NONE, edram_ref && align_ref && sync_ref && err_ref,
               "refusals edram=%d align=%d sync=%d err=%d",
               (int)edram_ref, (int)align_ref, (int)sync_ref, (int)err_ref);
}
