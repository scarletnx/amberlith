// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../dmatimerref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceDmaTimer(void) {
    const uint32_t lin = ApbDmaAdvanceAddr(0x80001000u, 128u, 0u, false);
    const uint32_t w1_a = ApbDmaAdvanceAddr(0x80001000u, 124u, 1u, false);
    const uint32_t w1_b = ApbDmaAdvanceAddr(w1_a, 4u, 1u, false);
    const uint32_t w1_u = ApbDmaAdvanceAddr(0x80001040u, 64u, 1u, false);
    const uint32_t w2 = ApbDmaAdvanceAddr(0x80002000u, 256u, 2u, false);
    const uint32_t w7 = ApbDmaAdvanceAddr(0x80004000u, 8192u, 7u, false);
    const uint32_t held = ApbDmaAdvanceAddr(0x80001040u, 64u, 1u, true);
    const bool swap_ok = ApbDmaSwap32(0x12345678u, true, false) == 0x78563412u &&
                         ApbDmaSwap32(0x12345678u, false, true) == 0x78563412u &&
                         ApbDmaSwap32(0x12345678u, true, true) == 0x12345678u &&
                         ApbDmaSwap32(0x12345678u, false, false) == 0x12345678u;
    CHECK_TRUE(SUITE, "dmatimer: APBDMA AHB_ADDR_WRAP ring windows, CSR.HOLD and DATA_SWAP XOR match TRM",
               CHECK_NONE,
               lin == 0x80001080u && w1_a == 0x8000107Cu && w1_b == 0x80001000u &&
               w1_u == 0x80001000u && w2 == 0x80002000u && w7 == 0x80004000u &&
               held == 0x80001040u && swap_ok,
               "lin=0x%08x w1=0x%08x/0x%08x/0x%08x w2=0x%08x w7=0x%08x held=0x%08x swap=%d",
               (unsigned)lin, (unsigned)w1_a, (unsigned)w1_b, (unsigned)w1_u, (unsigned)w2, (unsigned)w7, (unsigned)held, (int)swap_ok);

    const uint32_t b_start = IsaDmaAddr(0x01u, 0xFFFEu, false);
    const uint32_t b_wrap = IsaDmaAdvanceAddr(0x01u, 0xFFFEu, 2u, false);
    const uint32_t w_start = IsaDmaAddr(0x03u, 0xFFFFu, true);
    const uint32_t w_wrap = IsaDmaAdvanceAddr(0x03u, 0xFFFFu, 1u, true);
    CHECK_TRUE(SUITE, "dmatimer: 8237 ISA DMA wraps byte channels at 64 KiB and word channels at 128 KiB",
               CHECK_NONE,
               b_start == 0x0001FFFEu && b_wrap == 0x00010000u &&
               w_start == 0x0003FFFEu && w_wrap == 0x00020000u,
               "b=0x%08x->0x%08x w=0x%08x->0x%08x", (unsigned)b_start, (unsigned)b_wrap, (unsigned)w_start, (unsigned)w_wrap);

    const uint64_t wrap_delta = HpetWrapDelta32(0x1FFFFFF00ull, 0x10u);
    const HpetObserved good_hpet = {
        .cfg_after_32bit = 0x13Cu,
        .cmp_lo_initial = 1000000u,
        .cmp_hi_32bit = 0u,
        .fired_before_period = 0u,
        .fired_at_period = 1u,
        .cmp_lo_next = 2000000u,
        .next_event_ticks = 1000000u,
        .cmp_hi_64bit_default = 0xFFFFFFFFu,
        .oneshot_fired_first = 1u,
        .oneshot_fired_again = 0u,
        .wrap_ticks = wrap_delta,
    };
    char said[160];
    const bool hpet_ok = HpetJudge(&good_hpet, said, sizeof(said)) &&
                         StartsWith(said, "HPET ok:");
    HpetObserved bad_hi = good_hpet;
    bad_hi.cmp_hi_32bit = 0xFFFFFFFFu;
    const bool hi_refused = !HpetJudge(&bad_hi, said, sizeof(said)) &&
                            StartsWith(said, "HPET 32-bit setup");
    CHECK_TRUE(SUITE, "dmatimer: HPET judge accepts 32-bit periodic, 64-bit one-shot and wrap, refusing stale high half",
               CHECK_NONE, wrap_delta == 0x110u && hpet_ok && hi_refused,
               "wrap=0x%llx hpet_ok=%d hi_refused=%d",
               (unsigned long long)wrap_delta, (int)hpet_ok, (int)hi_refused);

    const uint16_t bcd_step = PitBcdDecrement(0x1000u, 1u);
    const Pit8254Observed good_pit = {
        .held_low_count = 0x1000u,
        .run_count = 0x0C00u,
        .reheld_count = 0x0C00u,
        .resumed_count = 0x0BF0u,
        .bcd_after_one = bcd_step,
        .oneshot_before_gate = 1u,
        .oneshot_during_count = 0u,
        .oneshot_after_count = 1u,
    };
    const bool pit_ok = Pit8254Judge(&good_pit, said, sizeof(said)) &&
                        StartsWith(said, "8254 PIT ok:");
    Pit8254Observed bad_bcd = good_pit;
    bad_bcd.bcd_after_one = 0x0FFFu;
    const bool bcd_refused = !Pit8254Judge(&bad_bcd, said, sizeof(said)) &&
                             StartsWith(said, "8254 BCD decrement");
    CHECK_TRUE(SUITE, "dmatimer: 8254 PIT judge verifies GATE hold/resume, BCD decade countdown and mode 1 one-shot",
               CHECK_NONE, bcd_step == 0x0999u && pit_ok && bcd_refused,
               "bcd=0x%04x pit_ok=%d bcd_refused=%d", (unsigned)bcd_step, (int)pit_ok, (int)bcd_refused);
}
