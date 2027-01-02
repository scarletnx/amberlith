// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../saturnscudspref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceSaturnScuDsp(void) {
    const SaturnScuDspObserved good = {
        .pdd_bank0_63 = 0x11223344u,
        .pdd_bank1_0 = 0x55667788u,
        .ppd_wo_read = 0u,
        .pda_wo_read = 0u,
        .pdd_while_running = 0xffffffffu,
        .ppaf_after_ep = 0x00000000u,
        .ppaf_after_pr = SATURN_SCU_DSP_PPAF_EX,
        .dot_alh = 0xfff60000u,
        .ist_after_endi = SATURN_SCU_IRQ_DSP_BIT,
        .sh2_irq_level = SATURN_SCU_DSP_IRL,
        .sh2_irq_vec = SATURN_SCU_DSP_VEC,
        .ppaf_first_read = SATURN_SCU_DSP_PPAF_E | SATURN_SCU_DSP_PPAF_S | 8u,
        .ppaf_second_read = SATURN_SCU_DSP_PPAF_S | 8u,
    };
    char said[160];
    const bool ok = SaturnJudgeScuDsp(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "saturnscudsp: SCU DSP judge accepts bank wrap, busy PDD, Q16.16 MAC and ENDI IRQ",
               CHECK_NONE, ok && StartsWith(said, "Saturn SCU DSP ok:"),
               "good Saturn SCU DSP gave ok=%d (%s)", (int)ok, said);

    SaturnScuDspObserved bad_wo = good;
    bad_wo.pda_wo_read = 0x3fu;
    const bool wo_ref = !SaturnJudgeScuDsp(&bad_wo, said, sizeof(said)) &&
                        StartsWith(said, "write-only PPD/PDA");

    SaturnScuDspObserved bad_busy = good;
    bad_busy.pdd_while_running = 0x11223344u;
    const bool busy_ref = !SaturnJudgeScuDsp(&bad_busy, said, sizeof(said)) &&
                          StartsWith(said, "PDD while running");

    SaturnScuDspObserved bad_dot = good;
    bad_dot.dot_alh = 0x000a0000u;
    const bool dot_ref = !SaturnJudgeScuDsp(&bad_dot, said, sizeof(said)) &&
                         StartsWith(said, "Q16.16 dot-product");

    SaturnScuDspObserved bad_irq = good;
    bad_irq.sh2_irq_vec = 0x40u;
    const bool irq_ref = !SaturnJudgeScuDsp(&bad_irq, said, sizeof(said)) &&
                         StartsWith(said, "ENDI IRQ");

    SaturnScuDspObserved bad_clr = good;
    bad_clr.ppaf_second_read = good.ppaf_first_read;
    const bool clr_ref = !SaturnJudgeScuDsp(&bad_clr, said, sizeof(said)) &&
                         StartsWith(said, "PPAF.E clear-on-read");

    CHECK_TRUE(SUITE, "saturnscudsp: SCU DSP judge refuses readable WO ports, unblocked PDD, bad MAC or stuck PPAF.E",
               CHECK_NONE, wo_ref && busy_ref && dot_ref && irq_ref && clr_ref,
               "refusals wo=%d busy=%d dot=%d irq=%d clr=%d",
               (int)wo_ref, (int)busy_ref, (int)dot_ref, (int)irq_ref, (int)clr_ref);
}
