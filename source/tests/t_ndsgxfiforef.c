// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ndsgxfiforef.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceNdsGxFifo(void) {
    const uint32_t idle_base = NDS_GXSTAT_UNDER_HALF | NDS_GXSTAT_EMPTY;
    const NdsGxFifoObserved good = {
        .gxstat_irq_never = idle_base | (0u << NDS_GXSTAT_IRQ_SHIFT),
        .gxstat_irq_under_half = idle_base | (1u << NDS_GXSTAT_IRQ_SHIFT),
        .gxstat_irq_empty = idle_base | (2u << NDS_GXSTAT_IRQ_SHIFT),
        .powcnt1_a_top = 0x820fu,
        .powcnt1_a_bottom = 0x020fu,
    };
    char said[160];
    const bool ok = NdsJudgeGxFifoStatus(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "ndsgxfifo: GXSTAT IRQ mode and POWCNT1 display-swap judge accepts GBATEK states",
               CHECK_NONE, ok && StartsWith(said, "GXSTAT IRQ modes"),
               "good NDS GXFIFO observation gave ok=%d (%s)", (int)ok, said);

    NdsGxFifoObserved bad_irq = good;
    bad_irq.gxstat_irq_empty = idle_base;
    const bool irq_refused = !NdsJudgeGxFifoStatus(&bad_irq, said, sizeof(said)) &&
                             StartsWith(said, "irq=empty: GXSTAT IRQ mode");

    NdsGxFifoObserved bad_empty = good;
    bad_empty.gxstat_irq_never = NDS_GXSTAT_UNDER_HALF;
    const bool empty_refused = !NdsJudgeGxFifoStatus(&bad_empty, said, sizeof(said)) &&
                               StartsWith(said, "irq=never: GXSTAT missing empty");

    NdsGxFifoObserved bad_busy = good;
    bad_busy.gxstat_irq_under_half |= NDS_GXSTAT_BUSY;
    const bool busy_refused = !NdsJudgeGxFifoStatus(&bad_busy, said, sizeof(said)) &&
                              StartsWith(said, "irq=under_half: GXSTAT busy");

    NdsGxFifoObserved bad_top = good;
    bad_top.powcnt1_a_top = 0x020fu;
    const bool top_refused = !NdsJudgeGxFifoStatus(&bad_top, said, sizeof(said)) &&
                             StartsWith(said, "POWCNT1 with Engine A on top");

    NdsGxFifoObserved bad_bot = good;
    bad_bot.powcnt1_a_bottom = 0x820fu;
    const bool bot_refused = !NdsJudgeGxFifoStatus(&bad_bot, said, sizeof(said)) &&
                             StartsWith(said, "POWCNT1 with Engine A on bottom");

    CHECK_TRUE(SUITE, "ndsgxfifo: judge refuses unwritable IRQ mode, missing empty flag, stuck busy, or static POWCNT1",
               CHECK_NONE,
               irq_refused && empty_refused && busy_refused && top_refused && bot_refused,
               "refusals irq=%d empty=%d busy=%d top=%d bot=%d",
               (int)irq_refused, (int)empty_refused, (int)busy_refused,
               (int)top_refused, (int)bot_refused);
}
