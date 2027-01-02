// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../gccpfiforef.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceGcCpFifo(void) {
    const GcCpFifoObserved good = {
        .base_lo = 0x1000u,
        .base_hi = 0x0010u,
        .expected_base = 0x00101000u,
        .sr_after_guest_write = 0x0000u,
        .sr_ovf_masked = GC_CP_SR_OVF,
        .int_cp_ovf_masked = false,
        .int_cp_ovf_enabled = true,
        .sr_after_clear_ovf = 0x0000u,
        .int_cp_after_clear_ovf = false,
        .int_cp_both_clr0 = true,
        .int_cp_both_clr1 = false,
        .int_cp_cr_masked_off = false,
    };
    char said[160];
    const bool ok = GcJudgeCpFifo(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "gccpfifo: CP FIFO judge accepts lo/hi registers, RO CP_SR and INT_CP masking",
               CHECK_NONE, ok && StartsWith(said, "GC CP FIFO ok:"),
               "good GC CP FIFO gave ok=%d (%s)", (int)ok, said);

    GcCpFifoObserved bad_base = good;
    bad_base.base_hi = 0x0000u;
    const bool base_ref = !GcJudgeCpFifo(&bad_base, said, sizeof(said)) &&
                          StartsWith(said, "CP FIFO base");

    GcCpFifoObserved bad_sr = good;
    bad_sr.sr_after_guest_write = 0x0003u;
    const bool sr_ref = !GcJudgeCpFifo(&bad_sr, said, sizeof(said)) &&
                        StartsWith(said, "CP_SR accepted");

    GcCpFifoObserved bad_mask = good;
    bad_mask.int_cp_ovf_masked = true;
    const bool mask_ref = !GcJudgeCpFifo(&bad_mask, said, sizeof(said)) &&
                          StartsWith(said, "CP overflow masked");

    GcCpFifoObserved bad_clr = good;
    bad_clr.int_cp_both_clr0 = false;
    const bool clr_ref = !GcJudgeCpFifo(&bad_clr, said, sizeof(said)) &&
                         StartsWith(said, "selective CP_CLEAR");

    GcCpFifoObserved bad_off = good;
    bad_off.int_cp_cr_masked_off = true;
    const bool off_ref = !GcJudgeCpFifo(&bad_off, said, sizeof(said)) &&
                         StartsWith(said, "PI INT_CP stayed");

    CHECK_TRUE(SUITE, "gccpfifo: CP FIFO judge refuses bad base, writable CP_SR or broken IRQ/clear",
               CHECK_NONE, base_ref && sr_ref && mask_ref && clr_ref && off_ref,
               "refusals base=%d sr=%d mask=%d clr=%d off=%d",
               (int)base_ref, (int)sr_ref, (int)mask_ref, (int)clr_ref, (int)off_ref);
}
