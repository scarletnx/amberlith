// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps2dmacref.h"

#include <stdio.h>

bool Ps2JudgeDmacCpcond(const Ps2DmacCpcondObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->d_ctrl_dmae != 1u) {
        snprintf(out, out_size, "D_CTRL.DMAE was %lu, expected 1", (unsigned long)obs->d_ctrl_dmae);
        return false;
    }
    if (obs->cpcond_none != 1u) {
        snprintf(out, out_size, "CPCOND0 with no channel selected in D_PCR was %lu, expected 1",
                 (unsigned long)obs->cpcond_none);
        return false;
    }
    if (obs->cpcond_selected_clear != 0u) {
        snprintf(out, out_size, "CPCOND0 with VIF0 selected and CIS clear was %lu, expected 0",
                 (unsigned long)obs->cpcond_selected_clear);
        return false;
    }
    if (obs->cpcond_selected_done != 1u) {
        snprintf(out, out_size, "CPCOND0 after VIF0 transfer set CIS was %lu, expected 1",
                 (unsigned long)obs->cpcond_selected_done);
        return false;
    }
    if (obs->cpcond_both_one_clear != 0u) {
        snprintf(out, out_size, "CPCOND0 with VIF0 and VIF1 selected (VIF1 CIS clear) was %lu, expected 0",
                 (unsigned long)obs->cpcond_both_one_clear);
        return false;
    }
    if (obs->chcr_str_held != 1u || obs->cpcond_held != 0u) {
        snprintf(out, out_size, "while held by D_ENABLEW.CPND: CHCR.STR=%lu CPCOND0=%lu, expected 1 and 0",
                 (unsigned long)obs->chcr_str_held, (unsigned long)obs->cpcond_held);
        return false;
    }
    if (obs->chcr_str_released != 0u || obs->cpcond_released != 1u) {
        snprintf(out, out_size, "after D_ENABLEW.CPND cleared: CHCR.STR=%lu CPCOND0=%lu, expected 0 and 1",
                 (unsigned long)obs->chcr_str_released, (unsigned long)obs->cpcond_released);
        return false;
    }
    snprintf(out, out_size, "DMAC CPCOND0 and D_ENABLEW.CPND matched EE specification across all 7 states");
    return true;
}
