// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>

// The PS2's port of ps2autotests (docs/Autotests.md, "The port"): each program of the suite as its
// authors wrote it, in this program's C, run as their build of it ran on the console and judged
// against what the console printed for it, its .expected (source/autotestsref.c). The registers
// its asm names in the o32 ABI ($t6, $t0, $t9, $v0) are numbered ($14, $8, $25, $2): the n32 ABI
// GCC 15 builds for names $12 to $15 t0 to t3 and has no t6.

/// The suite's printf, caught for the judge
[[gnu::format(printf, 1, 2)]] void AtPrintf(const char *format, ...);

/// The suite's schedf: printed into a buffer of its own, which AtFlushSchedf prints whole, so a
/// program that switches threads prints its lines in one go (common-ee.cpp's schedf)
[[gnu::format(printf, 1, 2)]] void AtSchedf(const char *format, ...);
void AtFlushSchedf(void);

/// A line whose value is the suite's build's own layout, an address: its program derives the value
/// the architecture gives in this build (a jalr's return address is the jalr's own plus 8) and
/// the judge holds the line that starts with @p prefix to @p value instead of the console's, the
/// rest of the output to the console's as it is (docs/Autotests.md, "The port"). Up to 4 a program.
void AtDerive(const char *prefix, const char *value);

/// The suite's getThreadPriority: @p thread's current priority, or -1 when the kernel refers no
/// such thread
int AtThreadPriority(int thread);

/// One program of the suite: its name there ("cpu/ee_fpu/compare"), its body (the suite's
/// test_main), the console's output for it, and whether it prints each float's decimal after its
/// bits, which the judge leaves out (AutotestsSame)
typedef struct {
    const char *name;
    void (*main)(void);
    const char *console;
    bool floats;
} AtProgram;

/// The programs of the cpu area (cpu/ee, ee_fpu, ee_simd, ee_cop0, vu0_macro), in the suite's
/// order
extern const AtProgram AT_CPU[];
extern const size_t AT_CPU_COUNT;

/// One of the suite's IOP programs: its name there ("cpu/iop/alu"), its module as the port builds it
/// (ps2/autotests/iop/, an array ps2.mk makes of the IRX), and the console's output for it
typedef struct {
    const char *name;
    const unsigned char *irx;
    const unsigned int *size;
    const char *console;
} AtIopProgram;

/// The IOP programs of the cpu area (cpu/iop), in the suite's order
extern const AtIopProgram AT_IOP_CPU[];
extern const size_t AT_IOP_CPU_COUNT;

/// The IOP programs of the kernel area (kernel/iop), in the suite's order
extern const AtIopProgram AT_IOP_KERNEL[];
extern const size_t AT_IOP_KERNEL_COUNT;

/// Each of @p count IOP programs as one case of @p suite (`ps2autotests` for the cpu area,
/// `ps2autotests-kernel` for the kernel area: a suite has one family), named as the suite names it:
/// its module loaded from its buffer as ps2sdk's SifExecModuleBuffer loads one, as the suite's
/// runner loaded the IRX, its printf caught there (at_iop.c) and sent back over the SIF when its
/// start returns, then judged exactly against the console's output. Every wait for the IOP is
/// polled to a limit: a program that reaches it is skipped as `crashed`, with the step it hung in
/// (the bind, the allocation, the copy, the load, the run, the answer), and the one after it runs
/// on a load of its own. Up to four loads wait for an answer at once; a program that finds none
/// free is skipped as `depends`.
void AtRunIop(const char *suite, const AtIopProgram *programs, size_t count);

/// Each of @p count programs as one case of the suite `ps2autotests`, named as the suite names it:
/// run on a thread of its own at priority 0x40 with a 32 KiB stack while this one waits, as the
/// suite's main runs its test_main, then judged exactly against the console's output.
void AtRun(const AtProgram *programs, size_t count);
