// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "saturnscudspref.h"

#include <stdio.h>

bool SaturnJudgeScuDsp(const SaturnScuDspObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->pdd_bank0_63 != 0x11223344u || obs->pdd_bank1_0 != 0x55667788u) {
        snprintf(out, out_size, "PDD bank wrap wrong: b0[63]=0x%08lx b1[0]=0x%08lx",
                 (unsigned long)obs->pdd_bank0_63, (unsigned long)obs->pdd_bank1_0);
        return false;
    }
    if (obs->ppd_wo_read != 0u || obs->pda_wo_read != 0u) {
        snprintf(out, out_size, "write-only PPD/PDA returned non-zero: 0x%lx/0x%lx",
                 (unsigned long)obs->ppd_wo_read, (unsigned long)obs->pda_wo_read);
        return false;
    }
    if (obs->pdd_while_running != 0xffffffffu) {
        snprintf(out, out_size, "PDD while running read 0x%08lx, expected 0xFFFFFFFF",
                 (unsigned long)obs->pdd_while_running);
        return false;
    }
    if ((obs->ppaf_after_ep & SATURN_SCU_DSP_PPAF_EX) != 0u ||
        (obs->ppaf_after_pr & SATURN_SCU_DSP_PPAF_EX) == 0u) {
        snprintf(out, out_size, "EP/PR EX transition wrong: ep=0x%08lx pr=0x%08lx",
                 (unsigned long)obs->ppaf_after_ep, (unsigned long)obs->ppaf_after_pr);
        return false;
    }
    if (obs->dot_alh != 0xfff60000u) {
        snprintf(out, out_size, "Q16.16 dot-product ALH was 0x%08lx, expected 0xFFF60000",
                 (unsigned long)obs->dot_alh);
        return false;
    }
    if ((obs->ist_after_endi & SATURN_SCU_IRQ_DSP_BIT) == 0u ||
        obs->sh2_irq_level != SATURN_SCU_DSP_IRL ||
        obs->sh2_irq_vec != SATURN_SCU_DSP_VEC) {
        snprintf(out, out_size, "ENDI IRQ wrong: ist=0x%lx irl=%lu vec=0x%lx",
                 (unsigned long)obs->ist_after_endi, (unsigned long)obs->sh2_irq_level,
                 (unsigned long)obs->sh2_irq_vec);
        return false;
    }
    if ((obs->ppaf_first_read & (SATURN_SCU_DSP_PPAF_E | SATURN_SCU_DSP_PPAF_S)) !=
            (SATURN_SCU_DSP_PPAF_E | SATURN_SCU_DSP_PPAF_S) ||
        (obs->ppaf_second_read & SATURN_SCU_DSP_PPAF_E) != 0u) {
        snprintf(out, out_size, "PPAF.E clear-on-read wrong: r1=0x%08lx r2=0x%08lx",
                 (unsigned long)obs->ppaf_first_read, (unsigned long)obs->ppaf_second_read);
        return false;
    }
    snprintf(out, out_size, "Saturn SCU DSP ok: dot=0x%08lx irq=10/0x45 E_clr=1",
             (unsigned long)obs->dot_alh);
    return true;
}
