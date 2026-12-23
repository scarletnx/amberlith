// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast dc_aica suite: Yamaha AICA 2 MiB Sound RAM R/W, channel registers,
// Timer A & Timer B overflow and IRQ-clear flags, RTC read stability, and
// ARM7DI sound coprocessor boot and shared-RAM write verification.

#include <stdint.h>

#include "dc_io.h"

constexpr uint32_t AICA_IRQ_TIMA = (1u << 6);
constexpr uint32_t AICA_IRQ_TIMB = (1u << 7);
constexpr uint32_t AICA_ARM_MAGIC = 0xA1CA2026u;

static uint32_t ReadRtcSeconds(void) {
    uint32_t prev = 0u;
    for (uint32_t attempt = 0; attempt < 8u; ++attempt) {
        DcG2FifoWait();
        const uint32_t hi = AICA_RTC_HIGH & 0xFFFFu;
        const uint32_t lo = AICA_RTC_LOW & 0xFFFFu;
        const uint32_t val = (hi << 16) | lo;
        if (attempt > 0u && val == prev) {
            return val;
        }
        prev = val;
    }
    return prev;
}

void RunDcAica(void) {
    // Hold ARM7DI in reset while probing AICA Sound RAM and registers.
    DcG2FifoWait();
    AICA_ARM_RESET = 1u;

    // 1. 2 MiB AICA Sound RAM read/write (low and near-top addresses)
    DcG2FifoWait();
    AICA_RAM[0x00400u] = 0x13579BDFu;
    AICA_RAM[0x00401u] = 0x2468ACE0u;
    AICA_RAM[0x7FC00u] = 0x5A5AA5A5u;
    DcG2FifoWait();
    const uint32_t r0 = AICA_RAM[0x00400u];
    const uint32_t r1 = AICA_RAM[0x00401u];
    const uint32_t r2 = AICA_RAM[0x7FC00u];
    DcCheck("dc_aica", "aica_ram_rw",
            r0 == 0x13579BDFu && r1 == 0x2468ACE0u && r2 == 0x5A5AA5A5u,
            r2, 0x5A5AA5A5u);

    // 2. Channel 0 SA_LOW, LSA, LEA register read/write
    DcG2FifoWait();
    AICA_CH_REG(0u, 0x04u) = 0x1234u;
    AICA_CH_REG(0u, 0x08u) = 0x0040u;
    AICA_CH_REG(0u, 0x0Cu) = 0x0100u;
    DcG2FifoWait();
    const uint32_t sa_lo = AICA_CH_REG(0u, 0x04u) & 0xFFFFu;
    const uint32_t lsa = AICA_CH_REG(0u, 0x08u) & 0xFFFFu;
    const uint32_t lea = AICA_CH_REG(0u, 0x0Cu) & 0xFFFFu;
    DcCheck("dc_aica", "aica_channel_reg_rw",
            sa_lo == 0x1234u && lsa == 0x0040u && lea == 0x0100u,
            (sa_lo << 16) | lea, 0x12340100u);

    // 3. Timer A overflow (TACTL=0 -> 44.1 kHz, start at 0xFE -> 2 ticks) and clear
    DcG2FifoWait();
    AICA_MCIRE = AICA_IRQ_TIMA;
    AICA_SCIRE = AICA_IRQ_TIMA;
    AICA_TIMA = 0x00FEu;
    uint32_t pend_a = 0u;
    for (uint32_t i = 0; i < 65536u; ++i) {
        DcG2FifoWait();
        pend_a = AICA_MCIPD | AICA_SCIPD;
        if ((pend_a & AICA_IRQ_TIMA) != 0u) {
            break;
        }
    }
    DcG2FifoWait();
    AICA_MCIRE = AICA_IRQ_TIMA;
    AICA_SCIRE = AICA_IRQ_TIMA;
    DcG2FifoWait();
    const uint32_t cleared_a = (AICA_MCIPD | AICA_SCIPD) & AICA_IRQ_TIMA;
    DcCheck("dc_aica", "aica_timer_a_overflow",
            (pend_a & AICA_IRQ_TIMA) != 0u && cleared_a == 0u,
            pend_a & AICA_IRQ_TIMA, AICA_IRQ_TIMA);

    // 4. Timer B overflow (TBCTL=0 -> 44.1 kHz, start at 0xFE) and clear
    DcG2FifoWait();
    AICA_MCIRE = AICA_IRQ_TIMB;
    AICA_SCIRE = AICA_IRQ_TIMB;
    AICA_TIMB = 0x00FEu;
    uint32_t pend_b = 0u;
    for (uint32_t i = 0; i < 65536u; ++i) {
        DcG2FifoWait();
        pend_b = AICA_MCIPD | AICA_SCIPD;
        if ((pend_b & AICA_IRQ_TIMB) != 0u) {
            break;
        }
    }
    DcG2FifoWait();
    AICA_MCIRE = AICA_IRQ_TIMB;
    AICA_SCIRE = AICA_IRQ_TIMB;
    DcG2FifoWait();
    const uint32_t cleared_b = (AICA_MCIPD | AICA_SCIPD) & AICA_IRQ_TIMB;
    DcCheck("dc_aica", "aica_timer_b_overflow",
            (pend_b & AICA_IRQ_TIMB) != 0u && cleared_b == 0u,
            pend_b & AICA_IRQ_TIMB, AICA_IRQ_TIMB);

    // 5. Real-Time Clock monotonic/consistent read
    const uint32_t rtc0 = ReadRtcSeconds();
    const uint32_t rtc1 = ReadRtcSeconds();
    const bool rtc_ok = (rtc1 == rtc0) || (rtc1 == rtc0 + 1u);
    DcCheck("dc_aica", "aica_rtc_readable", rtc_ok, rtc1, rtc0);

    // 6. ARM7DI coprocessor boot from AICA Sound RAM 0x00000000:
    //    0x00: ldr r0, [pc, #12]  (0x00000100)
    //    0x04: ldr r1, [pc, #12]  (0xA1CA2026)
    //    0x08: str r1, [r0]
    //    0x0C: b .
    static const uint32_t ARM7_PROG[7] = {
        0xE59F000Cu,
        0xE59F100Cu,
        0xE5801000u,
        0xEAFFFFFEu,
        0xE1A00000u,
        0x00000100u,
        AICA_ARM_MAGIC,
    };
    DcG2FifoWait();
    AICA_ARM_RESET = 1u;
    for (uint32_t i = 0; i < 7u; ++i) {
        DcG2FifoWait();
        AICA_RAM[i] = ARM7_PROG[i];
    }
    DcG2FifoWait();
    AICA_RAM[0x40u] = 0u; // byte offset 0x100
    DcG2FifoWait();
    AICA_ARM_RESET = 0u; // release ARM7DI

    uint32_t arm_got = 0u;
    for (uint32_t i = 0; i < 65536u; ++i) {
        DcG2FifoWait();
        arm_got = AICA_RAM[0x40u];
        if (arm_got == AICA_ARM_MAGIC) {
            break;
        }
    }
    DcG2FifoWait();
    AICA_ARM_RESET = 1u;
    DcCheck("dc_aica", "aica_arm7_exec", arm_got == AICA_ARM_MAGIC, arm_got, AICA_ARM_MAGIC);
}
