// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ndsgxfiforef.h"

#include <stdio.h>

static bool CheckIdleGxstat(const char *label, uint32_t val, uint32_t want_irq,
                            char *out, size_t out_size) {
    const uint32_t irq_mode = (val & NDS_GXSTAT_IRQ_MASK) >> NDS_GXSTAT_IRQ_SHIFT;
    if (irq_mode != want_irq) {
        snprintf(out, out_size, "%s: GXSTAT IRQ mode was %lu, expected %lu (GXSTAT=0x%08lx)",
                 label, (unsigned long)irq_mode, (unsigned long)want_irq, (unsigned long)val);
        return false;
    }
    if ((val & NDS_GXSTAT_ENTRIES_MASK) != 0u) {
        snprintf(out, out_size, "%s: GXSTAT FIFO entries non-zero (0x%08lx)",
                 label, (unsigned long)val);
        return false;
    }
    if ((val & NDS_GXSTAT_UNDER_HALF) == 0u || (val & NDS_GXSTAT_EMPTY) == 0u) {
        snprintf(out, out_size, "%s: GXSTAT missing empty/under-half bits (0x%08lx)",
                 label, (unsigned long)val);
        return false;
    }
    if ((val & NDS_GXSTAT_BUSY) != 0u) {
        snprintf(out, out_size, "%s: GXSTAT busy bit 27 still set on idle FIFO (0x%08lx)",
                 label, (unsigned long)val);
        return false;
    }
    return true;
}

bool NdsJudgeGxFifoStatus(const NdsGxFifoObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (!CheckIdleGxstat("irq=never", obs->gxstat_irq_never, 0u, out, out_size) ||
        !CheckIdleGxstat("irq=under_half", obs->gxstat_irq_under_half, 1u, out, out_size) ||
        !CheckIdleGxstat("irq=empty", obs->gxstat_irq_empty, 2u, out, out_size)) {
        return false;
    }
    if ((obs->powcnt1_a_top & NDS_POWCNT1_DISPLAY_SWAP) == 0u) {
        snprintf(out, out_size, "POWCNT1 with Engine A on top was 0x%04x, missing bit 15",
                 (unsigned)obs->powcnt1_a_top);
        return false;
    }
    if ((obs->powcnt1_a_bottom & NDS_POWCNT1_DISPLAY_SWAP) != 0u) {
        snprintf(out, out_size, "POWCNT1 with Engine A on bottom was 0x%04x, bit 15 still set",
                 (unsigned)obs->powcnt1_a_bottom);
        return false;
    }
    snprintf(out, out_size, "GXSTAT IRQ modes 0/1/2, empty/under-half flags, and POWCNT1 bit 15 toggle matched");
    return true;
}
