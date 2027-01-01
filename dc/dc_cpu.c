// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast dc_cpu suite: SH-4 (SH7091) integer multiply/accumulate, DIV1,
// dynamic shifts and swaps, TAS.B, P1/P2 RAM aliasing, Store Queue 32-byte
// burst transfer, TRAPA exception handling, and TMU0 countdown/underflow.

#include <stdint.h>

#include "dc_io.h"

static struct {
    alignas(64) uint32_t sq_dst[16];
    alignas(32) uint32_t alias_buf[8];
    alignas(32) uint8_t tas_buf[32];
} g_dc_cpu;

[[gnu::noinline]] static void TestMulAndMac(void) {
    uint32_t mul_lo = 0u;
    const uint32_t a = 0x00012345u;
    const uint32_t b = 0x00000010u;
    __asm__ volatile(
        "mul.l %1, %2\n\t"
        "sts macl, %0"
        : "=r"(mul_lo)
        : "r"(a), "r"(b)
        : "macl");
    DcCheck("dc_cpu", "mul_l", mul_lo == 0x00123450u, mul_lo, 0x00123450u);

    uint32_t dmulu_hi = 0u;
    uint32_t dmulu_lo = 0u;
    const uint32_t u1 = 0x80000000u;
    const uint32_t u2 = 0x00000004u;
    __asm__ volatile(
        "dmulu.l %2, %3\n\t"
        "sts mach, %0\n\t"
        "sts macl, %1"
        : "=r"(dmulu_hi), "=r"(dmulu_lo)
        : "r"(u1), "r"(u2)
        : "mach", "macl");
    DcCheck("dc_cpu", "dmulu_l", dmulu_hi == 2u && dmulu_lo == 0u, dmulu_hi, 2u);

    uint32_t dmuls_hi = 0u;
    uint32_t dmuls_lo = 0u;
    const uint32_t s1 = 0xFFFF0000u; // -65536
    const uint32_t s2 = 0x00020000u; // +131072
    __asm__ volatile(
        "dmuls.l %2, %3\n\t"
        "sts mach, %0\n\t"
        "sts macl, %1"
        : "=r"(dmuls_hi), "=r"(dmuls_lo)
        : "r"(s1), "r"(s2)
        : "mach", "macl");
    DcCheck("dc_cpu", "dmuls_l", dmuls_hi == 0xFFFFFFFEu && dmuls_lo == 0u,
            dmuls_hi, 0xFFFFFFFEu);

    static const int32_t VEC_A[2] = { 100, -50 };
    static const int32_t VEC_B[2] = { 200, 300 };
    const int32_t *pa = VEC_A;
    const int32_t *pb = VEC_B;
    uint32_t mac_hi = 0u;
    uint32_t mac_lo = 0u;
    __asm__ volatile(
        "clrmac\n\t"
        "mac.l @%0+, @%1+\n\t"
        "mac.l @%0+, @%1+\n\t"
        "sts mach, %2\n\t"
        "sts macl, %3"
        : "+r"(pa), "+r"(pb), "=r"(mac_hi), "=r"(mac_lo)
        :
        : "mach", "macl", "memory");
    const bool ptr_ok = (pa == VEC_A + 2) && (pb == VEC_B + 2);
    DcCheck("dc_cpu", "mac_l_accumulate", ptr_ok && mac_hi == 0u && mac_lo == 5000u,
            mac_lo, 5000u);
}

[[gnu::noinline]] static void TestDiv1(void) {
    // 100000 / 97 = quotient 1030, remainder 90 using SH-4 div0u + 32x (rotcl; div1)
    uint32_t lo = 100000u;
    uint32_t hi = 0u;
    const uint32_t divisor = 97u;
    __asm__ volatile(
        "div0u\n\t"
        ".rept 32\n\t"
        "rotcl %0\n\t"
        "div1 %2, %1\n\t"
        ".endr\n\t"
        "rotcl %0"
        : "+r"(lo), "+r"(hi)
        : "r"(divisor)
        : "t");
    if ((lo & 1u) == 0u) {
        hi += divisor;
    }
    const uint32_t packed = (hi << 16) | (lo & 0xFFFFu);
    const uint32_t want = (90u << 16) | 1030u;
    DcCheck("dc_cpu", "div1_100000_by_97", lo == 1030u && hi == 90u, packed, want);
}

[[gnu::noinline]] static void TestShiftsAndSwaps(void) {
    uint32_t shad_v = 0x80000000u;
    const int32_t shift_neg4 = -4;
    __asm__ volatile("shad %1, %0" : "+r"(shad_v) : "r"(shift_neg4));

    uint32_t shld_v = 0x80000000u;
    __asm__ volatile("shld %1, %0" : "+r"(shld_v) : "r"(shift_neg4));

    DcCheck("dc_cpu", "shad_shld",
            shad_v == 0xF8000000u && shld_v == 0x08000000u,
            (shad_v >> 16) | (shld_v >> 24),
            (0xF8000000u >> 16) | (0x08000000u >> 24));

    uint32_t swapped = 0x12345678u;
    __asm__ volatile(
        "swap.b %0, %0\n\t"
        "swap.w %0, %0"
        : "+r"(swapped));
    DcCheck("dc_cpu", "swap_b_w", swapped == 0x78561234u, swapped, 0x78561234u);

    uint32_t xtrct_dst = 0x9ABCDEF0u;
    const uint32_t xtrct_src = 0x12345678u;
    __asm__ volatile("xtrct %1, %0" : "+r"(xtrct_dst) : "r"(xtrct_src));
    DcCheck("dc_cpu", "xtrct", xtrct_dst == 0x56789ABCu, xtrct_dst, 0x56789ABCu);
}

[[gnu::noinline]] static void TestTasAndP1P2Mirror(void) {
    DcCacheInvalidateRange(&g_dc_cpu.tas_buf[0], sizeof(g_dc_cpu.tas_buf));
    DcCacheInvalidateRange(&g_dc_cpu.alias_buf[0], sizeof(g_dc_cpu.alias_buf));
    volatile uint8_t *tas_p2 = (volatile uint8_t *)DcUncachedAddr(&g_dc_cpu.tas_buf[0]);
    *tas_p2 = 0x00u;

    uint32_t t0 = 0u;
    uint32_t t1 = 0u;
    __asm__ volatile(
        "tas.b @%2\n\t"
        "movt %0\n\t"
        "tas.b @%2\n\t"
        "movt %1"
        : "=&r"(t0), "=&r"(t1)
        : "r"(tas_p2)
        : "t", "memory");
    const uint8_t after = *tas_p2;
    DcCheck("dc_cpu", "tas_b_atomic",
            t0 == 1u && t1 == 0u && after == 0x80u,
            (t0 << 16) | (t1 << 8) | after,
            0x00010080u);

    volatile uint32_t *p1 = &g_dc_cpu.alias_buf[0];
    volatile uint32_t *p2 = (volatile uint32_t *)DcUncachedAddr(&g_dc_cpu.alias_buf[0]);
    *p2 = 0xA55A1337u;
    __asm__ volatile("ocbi @%0" : : "r"(p1) : "memory");
    const uint32_t got_p1 = *p1;
    DcCheck("dc_cpu", "ram_p1_p2_mirror", got_p1 == 0xA55A1337u, got_p1, 0xA55A1337u);
}

[[gnu::noinline]] static void TestStoreQueueBurst(void) {
    DcCacheInvalidateRange(&g_dc_cpu.sq_dst[0], sizeof(g_dc_cpu.sq_dst));
    volatile uint32_t *dst_p2 = (volatile uint32_t *)DcUncachedAddr(&g_dc_cpu.sq_dst[0]);
    for (uint32_t i = 0; i < 8u; ++i) {
        dst_p2[i] = 0u;
    }

    const uint32_t phys = DcPhysAddr(&g_dc_cpu.sq_dst[0]);
    const uint32_t qacr = (phys >> 24) & 0x1Cu;
    SH4_QACR0 = qacr;
    SH4_QACR1 = qacr;

    volatile uint32_t *sq = (volatile uint32_t *)(SH4_SQ_BASE | (phys & 0x03FFFFE0u));
    for (uint32_t i = 0; i < 8u; ++i) {
        sq[i] = 0x51000000u | (i * 0x010101u);
    }
    __asm__ volatile("pref @%0" : : "r"(sq) : "memory");

    bool ok = true;
    uint32_t first_bad = 0u;
    for (uint32_t i = 0; i < 8u; ++i) {
        const uint32_t want = 0x51000000u | (i * 0x010101u);
        if (dst_p2[i] != want) {
            ok = false;
            first_bad = dst_p2[i];
            break;
        }
    }
    DcCheck("dc_cpu", "store_queue_burst", ok, ok ? dst_p2[7] : first_bad, 0x51070707u);
}

[[gnu::noinline]] static void TestTrapaException(void) {
    const uint32_t before = g_dc_exc.trapa_count;
    g_dc_exc.last_expevt = 0u;
    g_dc_exc.last_tra = 0u;
    __asm__ volatile("trapa #0x2A" : : : "memory");
    const uint32_t delta = g_dc_exc.trapa_count - before;
    const uint32_t expevt = g_dc_exc.last_expevt;
    const uint32_t tra = g_dc_exc.last_tra;
    DcCheck("dc_cpu", "trapa_exception",
            delta == 1u && expevt == 0x160u && tra == 0x2Au,
            (expevt << 8) | (tra & 0xFFu),
            (0x160u << 8) | 0x2Au);
}

[[gnu::noinline]] static void TestTmu0(void) {
    SH4_TMU_TSTR &= (uint8_t)~1u;
    SH4_TMU_TCR0 = 0x0000u; // Pphi/4 (12.5 MHz), UNF=0, UNIE=0
    SH4_TMU_TCOR0 = 0xFFFFFFFFu;
    SH4_TMU_TCNT0 = 0x00010000u;
    SH4_TMU_TSTR |= 1u;

    const uint32_t t0 = SH4_TMU_TCNT0;
    uint32_t t1 = t0;
    for (uint32_t i = 0; i < 4096u && t1 == t0; ++i) {
        t1 = SH4_TMU_TCNT0;
    }
    SH4_TMU_TSTR &= (uint8_t)~1u;
    DcCheck("dc_cpu", "tmu0_countdown", t1 < t0, t1, t0);

    // Underflow flag (TCR0 bit 8) and reload from TCOR0
    SH4_TMU_TCR0 = 0x0000u;
    SH4_TMU_TCOR0 = 0x0000FFFFu;
    SH4_TMU_TCNT0 = 0x00000040u;
    SH4_TMU_TSTR |= 1u;

    uint16_t tcr = 0u;
    for (uint32_t i = 0; i < 65536u; ++i) {
        tcr = SH4_TMU_TCR0;
        if ((tcr & 0x0100u) != 0u) {
            break;
        }
    }
    SH4_TMU_TSTR &= (uint8_t)~1u;
    SH4_TMU_TCR0 = 0x0000u;
    DcCheck("dc_cpu", "tmu0_underflow_flag", (tcr & 0x0100u) != 0u, tcr & 0x0100u, 0x0100u);
}

void RunDcCpu(void) {
    TestMulAndMac();
    TestDiv1();
    TestShiftsAndSwaps();
    TestTasAndP1P2Mirror();
    TestStoreQueueBurst();
    TestTrapaException();
    TestTmu0();
}
