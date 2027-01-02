// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gccpfiforef.h"

#include <stdio.h>

bool GcJudgeCpFifo(const GcCpFifoObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    const uint32_t base = ((uint32_t)obs->base_hi << 16) | (uint32_t)obs->base_lo;
    if (base != obs->expected_base) {
        snprintf(out, out_size, "CP FIFO base lo/hi was 0x%08lx, expected 0x%08lx",
                 (unsigned long)base, (unsigned long)obs->expected_base);
        return false;
    }
    if ((obs->sr_after_guest_write & (GC_CP_SR_OVF | GC_CP_SR_UDF)) != 0u) {
        snprintf(out, out_size, "CP_SR accepted guest write: 0x%04x",
                 (unsigned)obs->sr_after_guest_write);
        return false;
    }
    if ((obs->sr_ovf_masked & GC_CP_SR_OVF) == 0u || obs->int_cp_ovf_masked) {
        snprintf(out, out_size, "CP overflow masked state wrong: sr=0x%04x int_cp=%d",
                 (unsigned)obs->sr_ovf_masked, (int)obs->int_cp_ovf_masked);
        return false;
    }
    if (!obs->int_cp_ovf_enabled) {
        snprintf(out, out_size, "CP overflow IRQ failed to assert PI INT_CP");
        return false;
    }
    if ((obs->sr_after_clear_ovf & GC_CP_SR_OVF) != 0u || obs->int_cp_after_clear_ovf) {
        snprintf(out, out_size, "CP_CLEAR bit 0 failed to clear overflow: sr=0x%04x int_cp=%d",
                 (unsigned)obs->sr_after_clear_ovf, (int)obs->int_cp_after_clear_ovf);
        return false;
    }
    if (!obs->int_cp_both_clr0 || obs->int_cp_both_clr1) {
        snprintf(out, out_size, "selective CP_CLEAR wrong: after_clr0=%d after_clr1=%d",
                 (int)obs->int_cp_both_clr0, (int)obs->int_cp_both_clr1);
        return false;
    }
    if (obs->int_cp_cr_masked_off) {
        snprintf(out, out_size, "PI INT_CP stayed asserted after CP_CR masked off");
        return false;
    }
    snprintf(out, out_size, "GC CP FIFO ok: base=0x%08lx sr_ro=1 irq_mask=1 clear=1",
             (unsigned long)base);
    return true;
}
