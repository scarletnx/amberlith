// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps1dmaref.h"

#include <stdio.h>

bool Ps1JudgeOtcBurst(const Ps1OtcBurstObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    const uint32_t want_first = (obs->madr - 4u) & 0x00ffffffu;
    if (obs->chcr_after != PS1_OTC_CHCR_DONE) {
        snprintf(out, out_size, "CHCR after burst was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->chcr_after, (unsigned long)PS1_OTC_CHCR_DONE);
        return false;
    }
    if (obs->first_entry != want_first) {
        snprintf(out, out_size, "first OTC entry was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->first_entry, (unsigned long)want_first);
        return false;
    }
    if (obs->last_entry != PS1_OTC_END_MARKER) {
        snprintf(out, out_size, "last OTC entry was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->last_entry, (unsigned long)PS1_OTC_END_MARKER);
        return false;
    }
    const uint32_t dicr_want = PS1_DICR_CH6_FLAG | PS1_DICR_MASTER_FLAG;
    if ((obs->dicr_after & dicr_want) != dicr_want) {
        snprintf(out, out_size, "DICR after burst was 0x%08lx, missing bits 30-31 (0x%08lx)",
                 (unsigned long)obs->dicr_after, (unsigned long)dicr_want);
        return false;
    }
    if ((obs->istat_after & PS1_ISTAT_DMA) == 0u) {
        snprintf(out, out_size, "I_STAT after burst was 0x%08lx, missing DMA IRQ3 (0x%08lx)",
                 (unsigned long)obs->istat_after, (unsigned long)PS1_ISTAT_DMA);
        return false;
    }
    snprintf(out, out_size, "OTC burst done: CHCR=0x%08lx first=0x%06lx last=0x%06lx DICR_hi=0x%02lx IRQ3=1",
             (unsigned long)obs->chcr_after, (unsigned long)obs->first_entry,
             (unsigned long)obs->last_entry, (unsigned long)(obs->dicr_after >> 24));
    return true;
}
