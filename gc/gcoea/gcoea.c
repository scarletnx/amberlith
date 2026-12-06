// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gcoea.h"

#include <ogc/cache.h>
#include <ogc/irq.h>
#include <ogc/system.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <tuxedo/ppc/exception.h>

#include "check.h"
#include "report.h"

static const char *const SUITE = "gcoea";

// Where the answers come from: the PowerPC Microprocessor Family: The Programming Environments for
// 32-Bit Microprocessors (PEM) chapter 6 for the exceptions and their SRR0 and SRR1, and its
// time base and decrementer; IBM's PowerPC 750CL User's Manual (750CL) table 2-7 for HID2; libogc's
// tuxedo/early_init.S for the mirrors its BATs make of main memory, cached at 0x80000000 and not at
// 0xc0000000.

// HID2's bits PSE (2) and LCE (3), bit 0 the most significant (750CL table 2-7), are libogc's
// HID2_PSE and HID2_LCE (tuxedo/ppc/spr.h)
static_assert(HID2_PSE == 0x20000000u && HID2_LCE == 0x10000000u);
// SRR1's bit 12 for an illegal instruction (PEM table 6-14); the bits an exception's SRR1 takes from
// the MSR (16 to 23, 25 to 27, 30 and 31), and those it clears (1 to 4 and 10 to 15, the program
// exception's cause bits 11 to 15 among them)
#define SRR1_ILLEGAL 0x00080000u
#define SRR1_FROM_MSR 0x0000ff73u
#define SRR1_CLEARED 0x783f0000u
#define SRR1_CLEARED_BUT_CAUSE 0x78200000u
#define SRR1_CAUSES 0x001f0000u

// What the suite's exception handlers recorded: the SRR0 and SRR1 libogc's entry saved, and how
// many exceptions came
typedef struct {
    uint32_t srr0;
    uint32_t srr1;
    uint32_t taken;
} GcOeaTrap;

// Not static: the handlers below write it by name
GcOeaTrap g_gcoea;
static_assert(offsetof(GcOeaTrap, srr0) == 0 && offsetof(GcOeaTrap, srr1) == 4 &&
              offsetof(GcOeaTrap, taken) == 8);

// The handlers this suite puts in libogc's table for a case (tuxedo's exception_asm.S): entered
// with translation on, GPR11 and GPR12 in SPRG0 and SPRG1, and the SRR0, SRR1 and CR the
// exception came with at libogc's exception buffer, 0x800000d0 (libogc_common.ld's
// __ppc_excpt_buf: its PC at +0, its MSR at +4, its CR at +8). Each records SRR0 and SRR1 and counts
// the exception, then returns as libogc's own system call handler does: the system call's to the
// instruction after it, as SRR0 already says, the program exception's past the instruction it took.
void GcOeaTrapReturn(void);
void GcOeaTrapSkip(void);
__asm__(".section .text.GcOeaTrap,\"ax\",@progbits\n"
        "\t.globl GcOeaTrapReturn\n"
        "\t.globl GcOeaTrapSkip\n"
        "GcOeaTrapSkip:\n"
        "\tlis 11,0x8000\n"
        "\tlwz 12,0xd0(11)\n"
        "\tlis 11,g_gcoea@ha\n"
        "\tstw 12,g_gcoea@l+0(11)\n"
        "\taddi 12,12,4\n"
        "\tlis 11,0x8000\n"
        "\tstw 12,0xd0(11)\n"
        "\tb 1f\n"
        "GcOeaTrapReturn:\n"
        "\tlis 11,0x8000\n"
        "\tlwz 12,0xd0(11)\n"
        "\tlis 11,g_gcoea@ha\n"
        "\tstw 12,g_gcoea@l+0(11)\n"
        "1:\n"
        "\tlis 11,0x8000\n"
        "\tlwz 12,0xd4(11)\n"
        "\tlis 11,g_gcoea@ha\n"
        "\tstw 12,g_gcoea@l+4(11)\n"
        "\tlwz 12,g_gcoea@l+8(11)\n"
        "\taddi 12,12,1\n"
        "\tstw 12,g_gcoea@l+8(11)\n"
        "\tlis 11,0x8000\n"
        "\tlwz 12,0xd0(11)\n"
        "\tmtsrr0 12\n"
        "\tlwz 12,0xd4(11)\n"
        "\tmtsrr1 12\n"
        "\tlwz 12,0xd8(11)\n"
        "\tmtcr 12\n"
        "\tmfsprg0 11\n"
        "\tmfsprg1 12\n"
        "\trfi\n"
        "\t.previous\n");

static uint32_t ReadHid2(void) {
    uint32_t value;
    __asm__ volatile("mfspr %0,920" : "=r"(value));
    return value;
}

static void WriteHid2(uint32_t value) {
    __asm__ volatile("mtspr 920,%0\n\tisync" : : "r"(value));
    // An enable bit of HID2 changed: the instruction cache decodes again (750CL table 2-7)
    ICFlashInvalidate();
}

static void SystemCall(void) {
    static const char *const NAME =
        "sc takes the system call exception: SRR0 the instruction after it, SRR1 the MSR's bits 16 "
        "to 23, 25 to 27, 30 and 31, bits 1 to 4 and 10 to 15 clear";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const uint32_t level = IRQ_Disable();
    const PPCExcptHandlerFn before = PPCExcptGetHandler(PPC_EXCPT_SYSCALL);
    PPCExcptSetHandler(PPC_EXCPT_SYSCALL, GcOeaTrapReturn);
    g_gcoea = (GcOeaTrap){0};
    uint32_t msr;
    uint32_t after;
    __asm__ volatile("mfmsr %0\n\tlis %1,2f@ha\n\taddi %1,%1,2f@l\n\tsc\n2:"
                     : "=&r"(msr), "=&b"(after)
                     :
                     : "memory");
    PPCExcptSetHandler(PPC_EXCPT_SYSCALL, before);
    IRQ_Restore(level);
    const GcOeaTrap got = g_gcoea;
    const bool passed = got.taken == 1u && got.srr0 == after &&
                        (got.srr1 & SRR1_FROM_MSR) == (msr & SRR1_FROM_MSR) &&
                        (got.srr1 & SRR1_CLEARED) == 0u;
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, passed,
               "%lu exceptions; SRR0 %08lx where %08lx was expected; SRR1 %08lx with the MSR %08lx",
               (unsigned long)got.taken, (unsigned long)got.srr0, (unsigned long)after,
               (unsigned long)got.srr1, (unsigned long)msr);
}

/// Whether a program exception came for the instruction at @p at as an illegal one, with its
/// SRR1 as PEM table 6-14 sets it; what came said in @p said
static bool IllegalAt(const GcOeaTrap *got, uint32_t at, uint32_t msr, char *said, size_t size) {
    snprintf(said, size, "%lu exceptions; SRR0 %08lx where %08lx was expected; SRR1 %08lx with the MSR %08lx",
             (unsigned long)got->taken, (unsigned long)got->srr0, (unsigned long)at,
             (unsigned long)got->srr1, (unsigned long)msr);
    return got->taken == 1u && got->srr0 == at && (got->srr1 & SRR1_CAUSES) == SRR1_ILLEGAL &&
           (got->srr1 & SRR1_CLEARED_BUT_CAUSE) == 0u &&
           (got->srr1 & SRR1_FROM_MSR) == (msr & SRR1_FROM_MSR);
}

static void PairedSinglesOff(void) {
    static const char *const NAME =
        "with HID2[PSE] clear, ps_add and psq_l are illegal instructions: a program exception at "
        "each, SRR1[12] set";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(8) static const uint32_t pair[2] = { 0x3f800000u, 0x3f800000u };
    const uint32_t level = IRQ_Disable();
    const PPCExcptHandlerFn before = PPCExcptGetHandler(PPC_EXCPT_UNDEF);
    PPCExcptSetHandler(PPC_EXCPT_UNDEF, GcOeaTrapSkip);
    const uint32_t hid2 = ReadHid2();
    WriteHid2(hid2 & ~HID2_PSE);
    g_gcoea = (GcOeaTrap){0};
    uint32_t msr;
    uint32_t add_at;
    double x;
    __asm__ volatile("mfmsr %0\n\tlis %1,2f@ha\n\taddi %1,%1,2f@l\n2:\tps_add %2,%2,%2"
                     : "=&r"(msr), "=&b"(add_at), "=&f"(x)
                     :
                     : "memory");
    const GcOeaTrap add = g_gcoea;
    g_gcoea = (GcOeaTrap){0};
    uint32_t load_at;
    __asm__ volatile("lis %0,2f@ha\n\taddi %0,%0,2f@l\n2:\tpsq_l %1,0(%2),0,0"
                     : "=&b"(load_at), "=&f"(x)
                     : "b"(pair)
                     : "memory");
    const GcOeaTrap load = g_gcoea;
    WriteHid2(hid2);
    PPCExcptSetHandler(PPC_EXCPT_UNDEF, before);
    IRQ_Restore(level);
    char add_said[160];
    char load_said[160];
    const bool add_passed = IllegalAt(&add, add_at, msr, add_said, sizeof(add_said));
    const bool load_passed = IllegalAt(&load, load_at, msr, load_said, sizeof(load_said));
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, add_passed && load_passed, "ps_add: %s; psq_l: %s", add_said,
               load_said);
}

static void LockedCacheOff(void) {
    static const char *const NAME =
        "with HID2[LCE] clear, dcbz_l is an illegal instruction: a program exception at it";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(32) static uint8_t line[32];
    const uint32_t level = IRQ_Disable();
    const PPCExcptHandlerFn before = PPCExcptGetHandler(PPC_EXCPT_UNDEF);
    PPCExcptSetHandler(PPC_EXCPT_UNDEF, GcOeaTrapSkip);
    const uint32_t hid2 = ReadHid2();
    WriteHid2(hid2 & ~HID2_LCE);
    g_gcoea = (GcOeaTrap){0};
    uint32_t msr;
    uint32_t at;
    __asm__ volatile("mfmsr %0\n\tlis %1,2f@ha\n\taddi %1,%1,2f@l\n2:\tdcbz_l 0,%2"
                     : "=&r"(msr), "=&b"(at)
                     : "b"(line)
                     : "memory");
    const GcOeaTrap got = g_gcoea;
    WriteHid2(hid2);
    PPCExcptSetHandler(PPC_EXCPT_UNDEF, before);
    IRQ_Restore(level);
    char said[160];
    const bool passed = IllegalAt(&got, at, msr, said, sizeof(said));
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, passed, "%s", said);
}

static void Mirrors(void) {
    static const char *const NAME =
        "a word written at 0x8xxxxxxx and flushed reads the same at 0xcxxxxxxx, and one written "
        "there reads the same at 0x8xxxxxxx once the line is invalidated";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(32) static uint32_t line[8];
    volatile uint32_t *const cached = line;
    volatile uint32_t *const uncached = (volatile uint32_t *)MEM_K0_TO_K1(line);
    cached[0] = 0x12345678u;
    DCFlushRange(line, sizeof(line));
    const uint32_t seen_uncached = uncached[0];
    uncached[1] = 0x9abcdef0u;
    DCInvalidateRange(line, sizeof(line));
    const uint32_t seen_cached = cached[1];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, seen_uncached == 0x12345678u && seen_cached == 0x9abcdef0u,
               "%08lx through the mirror at %p, %08lx back at %p", (unsigned long)seen_uncached,
               (void *)uncached, (unsigned long)seen_cached, (void *)cached);
}

static void Decrementer(void) {
    static const char *const NAME =
        "the decrementer counts down as fast as the time base counts up, within one tick over "
        "200000 loops";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const uint32_t level = IRQ_Disable();
    uint32_t tb0;
    uint32_t dec0;
    uint32_t tb1;
    uint32_t dec1;
    __asm__ volatile("mftb %0\n\tmfdec %1" : "=&r"(tb0), "=&r"(dec0));
    for (volatile uint32_t i = 0; i < 200000u; ++i) {
    }
    __asm__ volatile("mftb %0\n\tmfdec %1" : "=&r"(tb1), "=&r"(dec1));
    IRQ_Restore(level);
    const uint32_t up = tb1 - tb0;
    const uint32_t down = dec0 - dec1;
    const uint32_t apart = up > down ? up - down : down - up;
    CHECK_TRUE(SUITE, NAME, CHECK_BOUND, up > 0u && apart <= 1u,
               "the time base moved %lu ticks, the decrementer %lu", (unsigned long)up,
               (unsigned long)down);
}

void RunGcOea(void) {
    SystemCall();
    PairedSinglesOff();
    LockedCacheOff();
    Mirrors();
    Decrementer();
}
