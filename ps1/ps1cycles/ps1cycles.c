// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps1cycles.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "report.h"

static const char *const SUITE = "ps1cycles";

// Root counter 2 counts the CPU clock with its mode's bits 8-9 at 0, and a write to the mode sets the count to
// nought (psx-spx's "Timers"); it is 16 bits wide, so a timed stretch stays under 65536 cycles
#define PS1_COUNTER2 ((volatile uint32_t *)(uintptr_t)0x1f801120u)
#define PS1_COUNTER2_MODE ((volatile uint32_t *)(uintptr_t)0x1f801124u)
constexpr uint32_t COUNTER2_CPU_CLOCK = 0x0u;
// The loop's instructions a pass (loop.S)
constexpr uint32_t LOOP_INSNS = 63u;
// KSEG0 is cached, its KSEG1 mirror is not (psx-spx's "Memory Map", "KUSEG,KSEG0,KSEG1,KSEG2")
constexpr uintptr_t KSEG_PHYSICAL = 0x1fffffffu;
constexpr uintptr_t KSEG1 = 0xa0000000u;

typedef void (*Ps1Loop)(uint32_t passes);

// The cycles @p passes passes of @p loop take, read off counter 2 around the call
static uint32_t Time(Ps1Loop loop, uint32_t passes) {
    const uint16_t start = (uint16_t)*PS1_COUNTER2;
    loop(passes);
    const uint16_t end = (uint16_t)*PS1_COUNTER2;
    return (uint16_t)(end - start);
}

// A case on @p loop: its instructions cost @p low to @p high thousandths of a cycle each, timed as the
// difference between 2 x @p passes passes and @p passes, which leaves out the call around them
static void Cost(const char *name, Ps1Loop loop, uint32_t passes, uint32_t low, uint32_t high) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    Ps1CyclesQuiet();
    const uint32_t mode = *PS1_COUNTER2_MODE & 0xffffu;
    *PS1_COUNTER2_MODE = COUNTER2_CPU_CLOCK;
    loop(1u);
    const uint32_t once = Time(loop, passes);
    const uint32_t twice = Time(loop, 2u * passes);
    *PS1_COUNTER2_MODE = mode;
    Ps1CyclesLoud();
    const uint32_t cycles = twice > once ? twice - once : 0u;
    const uint32_t each = (uint32_t)((uint64_t)cycles * 1000u / ((uint64_t)passes * LOOP_INSNS));
    char detail[160];
    snprintf(detail, sizeof(detail), "%lu passes took %lu cycles, %lu passes %lu: %lu.%03lu cycles an instruction",
             (unsigned long)passes, (unsigned long)once, (unsigned long)(2u * passes), (unsigned long)twice,
             (unsigned long)(each / 1000u), (unsigned long)(each % 1000u));
    ReportCase(SUITE, name, CHECK_BOUND, each >= low && each <= high, detail);
}

// psx-spx: the R3000A runs an instruction a cycle; the i-cache holds 4096 bytes of code from KUSEG and KSEG0, so
// the 252 bytes of the loop stay in it once run; a CPU DRAM access "takes 1 opcode cycle plus 6 waitstates, ie. 7
// cycles in total" ("DMA Channels", "DRAM Hyper Page mode"), and KSEG1 bypasses the cache, so each instruction
// fetched from there is such an access
void RunPs1Cycles(void) {
    const Ps1Loop cached = Ps1CyclesLoop;
    const Ps1Loop uncached = (Ps1Loop)(((uintptr_t)Ps1CyclesLoop & KSEG_PHYSICAL) | KSEG1);
    Cost("a loop run from the instruction cache costs 1 cycle an instruction", cached, 100u, 990u, 1050u);
    Cost("the same loop run from RAM uncached, through KSEG1, costs 7 cycles an instruction, a DRAM access's 1 cycle "
         "and 6 waitstates",
         uncached, 20u, 6500u, 7500u);
}
