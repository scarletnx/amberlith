// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ps1dmaref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferencePs1Dma(void) {
    const Ps1OtcBurstObserved good = {
        .madr = 0x0011fffcu,
        .chcr_after = PS1_OTC_CHCR_DONE,
        .first_entry = 0x0011fff8u,
        .last_entry = PS1_OTC_END_MARKER,
        .dicr_after = 0x00c00000u | PS1_DICR_CH6_FLAG | PS1_DICR_MASTER_FLAG,
        .istat_after = PS1_ISTAT_DMA,
    };
    char said[160];
    const bool ok = Ps1JudgeOtcBurst(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "ps1dma: OTC burst judge accepts a completed burst with chain, DICR and IRQ3",
               CHECK_NONE, ok && StartsWith(said, "OTC burst done:"),
               "good OTC burst gave ok=%d (%s)", (int)ok, said);

    Ps1OtcBurstObserved busy = good;
    busy.chcr_after = 0x01000002u;
    const bool busy_ok = Ps1JudgeOtcBurst(&busy, said, sizeof(said));
    const bool busy_refused = !busy_ok && StartsWith(said, "CHCR after burst");

    Ps1OtcBurstObserved bad_first = good;
    bad_first.first_entry = 0x8011fff8u;
    const bool first_ok = Ps1JudgeOtcBurst(&bad_first, said, sizeof(said));
    const bool first_refused = !first_ok && StartsWith(said, "first OTC entry");

    Ps1OtcBurstObserved bad_last = good;
    bad_last.last_entry = 0x00000000u;
    const bool last_ok = Ps1JudgeOtcBurst(&bad_last, said, sizeof(said));
    const bool last_refused = !last_ok && StartsWith(said, "last OTC entry");

    Ps1OtcBurstObserved bad_dicr = good;
    bad_dicr.dicr_after = 0x00c00000u | PS1_DICR_CH6_FLAG;
    const bool dicr_ok = Ps1JudgeOtcBurst(&bad_dicr, said, sizeof(said));
    const bool dicr_refused = !dicr_ok && StartsWith(said, "DICR after burst");

    Ps1OtcBurstObserved bad_istat = good;
    bad_istat.istat_after = 0u;
    const bool istat_ok = Ps1JudgeOtcBurst(&bad_istat, said, sizeof(said));
    const bool istat_refused = !istat_ok && StartsWith(said, "I_STAT after burst");

    CHECK_TRUE(SUITE, "ps1dma: OTC burst judge refuses busy CHCR, bad chain, missing DICR or missing IRQ3",
               CHECK_NONE,
               busy_refused && first_refused && last_refused && dicr_refused && istat_refused,
               "refusals busy=%d first=%d last=%d dicr=%d istat=%d",
               (int)busy_refused, (int)first_refused, (int)last_refused,
               (int)dicr_refused, (int)istat_refused);
}
