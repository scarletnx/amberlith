// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../irqref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceIrq(void) {
    const uint8_t pmr_sec = Gicv2NsToSecurePrio(0xF0u);
    const uint8_t prio_sec = Gicv2NsToSecurePrio(0xA0u);
    const bool roundtrip = Gicv2SecureToNsPrio(pmr_sec) == 0xF0u &&
                           Gicv2SecureToNsPrio(prio_sec) == 0xA0u &&
                           Gicv2SecureToNsPrio(0x40u) == 0u;
    const Gicv2RoutingObserved good_route = {
        .typer_low11 = 0x466u,
        .itargetsr_cpu2 = 0x04040404u,
        .secure_iar_spi64 = 64u,
        .secure_iar_spurious = GICV2_IAR_SPURIOUS,
        .rpr_idle = 0xFFu,
        .gicd_ctlr_ns = 1u,
        .gicd_ctlr_sec = 3u,
        .pmr_sec_from_f0 = pmr_sec,
        .prio_sec_from_a0 = prio_sec,
        .secure_iar_no_ackctl = GICV2_IAR_NS_GROUP1,
        .ns_iar_spi64 = 64u,
    };
    char said[160];
    const bool route_ok = Gicv2JudgeRouting(&good_route, said, sizeof(said)) &&
                          StartsWith(said, "GICv2 routing ok:");
    Gicv2RoutingObserved bad_iar = good_route;
    bad_iar.secure_iar_no_ackctl = 64u;
    const bool iar_refused = !Gicv2JudgeRouting(&bad_iar, said, sizeof(said)) &&
                             StartsWith(said, "GICv2 Group 1 IAR");
    CHECK_TRUE(SUITE, "irq: GICv2 routing judge verifies TYPER, NS priority scaling and IAR 1022/1023",
               CHECK_NONE, roundtrip && route_ok && iar_refused,
               "roundtrip=%d route_ok=%d iar_refused=%d",
               (int)roundtrip, (int)route_ok, (int)iar_refused);

    const Gicv2PreemptObserved good_preempt = {
        .bpr_min = 2u,
        .sgi5_from_cpu1_iar = Gicv2SgiIar(1u, 5u),
        .sgi_nsatt_mismatch_pending = 0u,
        .preempt_iar_spi41 = 41u,
        .rpr_after_spi41_eoi = 0x40u,
        .active_after_eoimodes_eoi = 1u,
        .active_after_dir = 0u,
        .fiq_masked_at_pmr48 = 0u,
    };
    const bool preempt_ok = Gicv2JudgePreempt(&good_preempt, said, sizeof(said)) &&
                            StartsWith(said, "GICv2 preemption ok:");
    Gicv2PreemptObserved bad_eoimode = good_preempt;
    bad_eoimode.active_after_eoimodes_eoi = 0u;
    const bool eoimode_refused = !Gicv2JudgePreempt(&bad_eoimode, said, sizeof(said)) &&
                                 StartsWith(said, "GICv2 EOImodeS");
    CHECK_TRUE(SUITE, "irq: GICv2 preemption judge verifies SGI source IDs, nested RPR and EOImodeS DIR",
               CHECK_NONE, preempt_ok && eoimode_refused,
               "preempt_ok=%d eoimode_refused=%d", (int)preempt_ok, (int)eoimode_refused);

    const Pic8259Observed good_pic = {
        .ir1_vector = 9,
        .pending_ir5_while_ir1_in_service = -1,
        .pending_ir5_special_mask = 5,
        .pending_ir5_after_exit_special_mask = -1,
        .pending_after_withdraw = -1,
    };
    const bool pic_ok = Pic8259Judge(&good_pic, said, sizeof(said)) &&
                        StartsWith(said, "8259A PIC ok:");
    Pic8259Observed bad_smm = good_pic;
    bad_smm.pending_ir5_special_mask = -1;
    const bool smm_refused = !Pic8259Judge(&bad_smm, said, sizeof(said)) &&
                             StartsWith(said, "8259A special mask mode");
    CHECK_TRUE(SUITE, "irq: 8259A PIC judge verifies vectoring, in-service blocking, special mask mode and withdraw",
               CHECK_NONE, pic_ok && smm_refused,
               "pic_ok=%d smm_refused=%d", (int)pic_ok, (int)smm_refused);
}
