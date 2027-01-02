// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps1cycles.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "ps1dmaref.h"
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
typedef void (*Ps1Access)(uint32_t passes, uint32_t address);
typedef void (*Ps1Operation)(uint32_t passes, uint32_t rs, uint32_t rt);

// Memory Control: DEV2's (the BIOS ROM's) Delay/Size and COM_DELAY (psx-spx's "Memory Control")
#define PS1_BIOS_DELAY_SIZE ((volatile uint32_t *)(uintptr_t)0x1f801010u)
#define PS1_COM_DELAY ((volatile uint32_t *)(uintptr_t)0x1f801020u)
// A load loop's instructions a pass beside its 30 loads, each from the instruction cache at 1 cycle
constexpr uint32_t LOAD_OTHERS = 33u;
constexpr uint32_t LOADS = 30u;
// The scratchpad, the BIOS ROM through KSEG1 and I_STAT (psx-spx's "Memory Map" and "Interrupts")
constexpr uint32_t SCRATCHPAD = 0x1f800000u;
constexpr uint32_t BIOS_ROM_KSEG1 = 0xbfc00000u;
constexpr uint32_t I_STAT = 0x1f801070u;
// RAM the load and the store loops read and write, outside every cache: the R3000A has no data cache
static uint32_t g_ram_words[16];
// DPCR, and the ordering table the OTC burst writes, 2000h words: 8192 cycles at its 1 a word
#define PS1_DPCR ((volatile uint32_t *)(uintptr_t)0x1f8010f0u)
constexpr uint32_t DPCR_OTC_ON = 1u << 27;
constexpr uint32_t OTC_WORDS = 0x2000u;
static uint32_t g_ordering_table[0x2000];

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

// The cycles @p passes passes of @p access at @p address take, as Cost times a loop: interrupts off, root counter 2
// at the CPU clock, one pass first so its code is in the instruction cache, then 2 x @p passes less @p passes;
// @p once and @p twice get the two times
static uint32_t AccessCycles(Ps1Access access, uint32_t address, uint32_t passes, uint32_t *once, uint32_t *twice) {
    Ps1CyclesQuiet();
    const uint32_t mode = *PS1_COUNTER2_MODE & 0xffffu;
    *PS1_COUNTER2_MODE = COUNTER2_CPU_CLOCK;
    access(1u, address);
    uint16_t start = (uint16_t)*PS1_COUNTER2;
    access(passes, address);
    *once = (uint16_t)((uint16_t)*PS1_COUNTER2 - start);
    start = (uint16_t)*PS1_COUNTER2;
    access(2u * passes, address);
    *twice = (uint16_t)((uint16_t)*PS1_COUNTER2 - start);
    *PS1_COUNTER2_MODE = mode;
    Ps1CyclesLoud();
    return *twice > *once ? *twice - *once : 0u;
}

// A load's cost in thousandths of a cycle, from @p cycles for @p passes passes of the load loop: a pass less its 33
// other instructions, over its 30 loads
static uint32_t LoadThousandths(uint32_t cycles, uint32_t passes) {
    const uint64_t pass = (uint64_t)cycles * 1000u / passes;
    return pass > LOAD_OTHERS * 1000u ? (uint32_t)((pass - LOAD_OTHERS * 1000u) / LOADS) : 0u;
}

// A case on loads from @p address: each costs @p low to @p high thousandths of a cycle; with @p low above @p high,
// no document gives the cost and the case says the value it measured, unreferenced
static void LoadCost(const char *name, uint32_t address, uint32_t passes, uint32_t low, uint32_t high) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    uint32_t once = 0u;
    uint32_t twice = 0u;
    const uint32_t each = LoadThousandths(AccessCycles(Ps1CyclesLoads, address, passes, &once, &twice), passes);
    char detail[200];
    snprintf(detail, sizeof(detail),
             "%lu passes took %lu cycles, %lu passes %lu: %lu.%03lu cycles a load, beside 33 instructions at 1 each",
             (unsigned long)passes, (unsigned long)once, (unsigned long)(2u * passes), (unsigned long)twice,
             (unsigned long)(each / 1000u), (unsigned long)(each % 1000u));
    if (low > high) {
        ReportSkip(SUITE, name, REPORT_REASON_UNREFERENCED, detail);
        return;
    }
    ReportCase(SUITE, name, CHECK_BOUND, each >= low && each <= high, detail);
}

// The cycles @p passes passes of the multiply or divide loop @p op on @p rs and @p rt take, timed as AccessCycles
// times a loop; @p once and @p twice get the two times
static uint32_t OperationCycles(Ps1Operation op, uint32_t rs, uint32_t rt, uint32_t passes, uint32_t *once,
                                uint32_t *twice) {
    Ps1CyclesQuiet();
    const uint32_t mode = *PS1_COUNTER2_MODE & 0xffffu;
    *PS1_COUNTER2_MODE = COUNTER2_CPU_CLOCK;
    op(1u, rs, rt);
    uint16_t start = (uint16_t)*PS1_COUNTER2;
    op(passes, rs, rt);
    *once = (uint16_t)((uint16_t)*PS1_COUNTER2 - start);
    start = (uint16_t)*PS1_COUNTER2;
    op(2u * passes, rs, rt);
    *twice = (uint16_t)((uint16_t)*PS1_COUNTER2 - start);
    *PS1_COUNTER2_MODE = mode;
    Ps1CyclesLoud();
    return *twice > *once ? *twice - *once : 0u;
}

// How long a result keeps the instruction that reads it waiting, in thousandths of a cycle, from @p cycles for
// @p passes passes of a loop of 30 operations each followed by a read of its result: a pass less its 3 other
// instructions, over 30, less the operation's and the read's own cycles
static uint32_t WaitThousandths(uint32_t cycles, uint32_t passes) {
    const uint64_t pair = ((uint64_t)cycles * 1000u / passes - 3000u) / 30u;
    return pair > 2000u ? (uint32_t)(pair - 2000u) : 0u;
}

// A case on an operation whose result, read at once, keeps the read waiting @p wait cycles, within one; @p cycles
// for @p passes passes as @p once and @p twice
static void WaitCase(const char *name, uint32_t wait, uint32_t cycles, uint32_t passes, uint32_t once, uint32_t twice) {
    const uint32_t each = WaitThousandths(cycles, passes);
    char detail[200];
    snprintf(detail, sizeof(detail),
             "%lu passes took %lu cycles, %lu passes %lu: the read waits %lu.%03lu cycles beside its own and the "
             "operation's",
             (unsigned long)passes, (unsigned long)once, (unsigned long)(2u * passes), (unsigned long)twice,
             (unsigned long)(each / 1000u), (unsigned long)(each % 1000u));
    ReportCase(SUITE, name, CHECK_BOUND, each + 1000u >= wait * 1000u && each <= wait * 1000u + 1000u, detail);
}

// A case on the multiply or divide @p op on @p rs and @p rt, its result waited for @p wait cycles
static void OperationCost(const char *name, Ps1Operation op, uint32_t rs, uint32_t rt, uint32_t wait) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    uint32_t once = 0u;
    uint32_t twice = 0u;
    const uint32_t cycles = OperationCycles(op, rs, rt, 20u, &once, &twice);
    WaitCase(name, wait, cycles, 20u, once, twice);
}

// A case on the GTE command loop @p loop, its result waited for @p wait cycles
static void GteCost(const char *name, Ps1Loop loop, uint32_t wait) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    Ps1CyclesQuiet();
    const uint32_t mode = *PS1_COUNTER2_MODE & 0xffffu;
    *PS1_COUNTER2_MODE = COUNTER2_CPU_CLOCK;
    loop(1u);
    const uint32_t once = Time(loop, 20u);
    const uint32_t twice = Time(loop, 40u);
    *PS1_COUNTER2_MODE = mode;
    Ps1CyclesLoud();
    WaitCase(name, wait, twice > once ? twice - once : 0u, 20u, once, twice);
}

// psx-spx's "Memory Control": the cycles a 32-bit read takes through a device whose Delay/Size register is @p delay
// with COM_DELAY @p com, from the formula for its first and its sequential accesses (the read delay's field plus
// one is its access time; COM0 when bit 8, COM2 when bit 10, COM3 when bit 11), a word being the first access and
// three sequential ones on an 8-bit bus (bit 12 clear), one on a 16-bit one
static uint32_t DeviceWordRead(uint32_t delay, uint32_t com) {
    const int32_t access = (int32_t)((delay >> 4) & 0xfu) + 1;
    int32_t first = 0;
    int32_t seq = 0;
    int32_t min = 0;
    if ((delay & (1u << 8)) != 0u) {
        first += (int32_t)(com & 0xfu) - 1;
        seq += (int32_t)(com & 0xfu) - 1;
    }
    if ((delay & (1u << 10)) != 0u) {
        first += (int32_t)((com >> 8) & 0xfu);
        seq += (int32_t)((com >> 8) & 0xfu);
    }
    if ((delay & (1u << 11)) != 0u) {
        min = (int32_t)((com >> 12) & 0xfu);
    }
    if (first < 6) {
        first += 1;
    }
    first += access + 2;
    seq += access + 2;
    if (first < min + 6) {
        first = min + 6;
    }
    if (seq < min + 2) {
        seq = min + 2;
    }
    return (uint32_t)(first + seq * ((delay & (1u << 12)) != 0u ? 1 : 3));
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
    // psx-spx's "Memory Map": the scratchpad is the data cache used as fast RAM, so a load from it is the
    // instruction's own cycle; a load from RAM is a CPU DRAM access ("DMA Channels": 7 cycles in total), as no data
    // cache serves RAM; a load from the BIOS ROM takes the access time "Memory Control"'s formula gives for its
    // Delay/Size and COM_DELAY, as the program finds them (the BIOS's 0013243Fh and 00031125h give 29); no document
    // gives an I/O port's, so I_STAT's is said, unreferenced
    LoadCost("a load from the scratchpad, its value used at once, costs 1 cycle: the data cache used as fast RAM",
             SCRATCHPAD, 100u, 990u, 1050u);
    LoadCost("a load from RAM, its value used at once, costs 7 cycles, a CPU DRAM access's 1 cycle and 6 waitstates",
             (uint32_t)(uintptr_t)g_ram_words, 100u, 6500u, 7500u);
    const uint32_t rom = DeviceWordRead(*PS1_BIOS_DELAY_SIZE, *PS1_COM_DELAY);
    LoadCost("a load from the BIOS ROM through KSEG1 costs the access time its Delay/Size and COM_DELAY give",
             BIOS_ROM_KSEG1, 20u, rom * 1000u - 1000u, rom * 1000u + 1000u);
    LoadCost("a load from I_STAT, an I/O port, costs what no document gives yet", I_STAT, 50u, 1u, 0u);
    // psx-spx's "Write queue": the CPU writes through a queue 4 words deep, so four stores in a row cost a cycle each
    // when it was empty; the loop's 56 NOPs after them let it empty before the next pass
    static const char *const STORES =
        "four stores in a row to RAM cost 1 cycle each, into the write queue 4 words deep";
    if (ReportStart(SUITE, STORES)) {
        uint32_t once = 0u;
        uint32_t twice = 0u;
        const uint32_t cycles = AccessCycles(Ps1CyclesStores, (uint32_t)(uintptr_t)g_ram_words, 100u, &once, &twice);
        const uint32_t each = (uint32_t)((uint64_t)cycles * 1000u / (100u * LOOP_INSNS));
        char detail[160];
        snprintf(detail, sizeof(detail), "100 passes took %lu cycles, 200 passes %lu: %lu.%03lu cycles an instruction",
                 (unsigned long)once, (unsigned long)twice, (unsigned long)(each / 1000u),
                 (unsigned long)(each % 1000u));
        ReportCase(SUITE, STORES, CHECK_BOUND, each >= 990u && each <= 1050u, detail);
    }
    // Sixteen stores in a row fill the queue and wait for it to empty: how fast it does, no document gives, so the
    // case says a store's cost over the run, a pass less its 47 other instructions over its 16 stores, unreferenced
    static const char *const RUN = "sixteen stores in a row to RAM, more than the write queue holds, cost what no "
                                   "document gives yet";
    if (ReportStart(SUITE, RUN)) {
        uint32_t once = 0u;
        uint32_t twice = 0u;
        const uint32_t cycles = AccessCycles(Ps1CyclesStoreRun, (uint32_t)(uintptr_t)g_ram_words, 100u, &once, &twice);
        const uint64_t pass = (uint64_t)cycles * 1000u / 100u;
        const uint32_t each = pass > 47000u ? (uint32_t)((pass - 47000u) / 16u) : 0u;
        char detail[160];
        snprintf(detail, sizeof(detail), "100 passes took %lu cycles, 200 passes %lu: %lu.%03lu cycles a store",
                 (unsigned long)once, (unsigned long)twice, (unsigned long)(each / 1000u),
                 (unsigned long)(each % 1000u));
        ReportSkip(SUITE, RUN, REPORT_REASON_UNREFERENCED, detail);
    }
    // A load from RAM, then 6 instructions that do not need its value, then one that does: if a load holds the CPU
    // for its waitstates, as the load case above counts them, a group costs 14 cycles; if the instructions after it
    // run while it waits, down to 8. No document says which, so the case says a group's cost, unreferenced
    static const char *const OVERLAP = "a load from RAM with 6 instructions that do not need its value before one "
                                       "that does: whether they wait for it, which no document gives yet";
    if (ReportStart(SUITE, OVERLAP)) {
        uint32_t once = 0u;
        uint32_t twice = 0u;
        const uint32_t cycles =
            AccessCycles(Ps1CyclesLoadOverlap, (uint32_t)(uintptr_t)g_ram_words, 100u, &once, &twice);
        const uint64_t pass = (uint64_t)cycles * 1000u / 100u;
        const uint32_t each = pass > 15000u ? (uint32_t)((pass - 15000u) / 6u) : 0u;
        char detail[200];
        snprintf(detail, sizeof(detail),
                 "100 passes took %lu cycles, 200 passes %lu: %lu.%03lu cycles a group of 8 (14 if they wait, 8 if "
                 "not)",
                 (unsigned long)once, (unsigned long)twice, (unsigned long)(each / 1000u),
                 (unsigned long)(each % 1000u));
        ReportSkip(SUITE, OVERLAP, REPORT_REASON_UNREFERENCED, detail);
    }
    // psx-spx's "CPU Specifications", "Multiply/divide": a multiply or a divide starts in a cycle, and reading its
    // result before it ends holds the CPU until it does; a multiply takes 6, 9 or 13 cycles by rs's size, a divide
    // 36 whatever its operands, and up to six instructions fit between a fast multiply and its MFLO with no wait, so
    // an MFLO right after it waits those cycles
    OperationCost("multu with rs below 800h: its MFLO waits 6 cycles, a fast multiply", Ps1CyclesMultu, 0x123u,
                  0x12345678u, 6u);
    OperationCost("multu with rs from 800h below 100000h: its MFLO waits 9 cycles", Ps1CyclesMultu, 0x12345u,
                  0x12345678u, 9u);
    OperationCost("multu with rs from 100000h: its MFLO waits 13 cycles", Ps1CyclesMultu, 0x12345678u, 0x12345678u,
                  13u);
    OperationCost("mult with rs a small negative, from FFFFF800h: its MFLO waits 6 cycles", Ps1CyclesMult,
                  0xfffffeddu, 0x12345678u, 6u);
    OperationCost("mult with rs from FFF00000h below FFFFF800h: its MFLO waits 9 cycles", Ps1CyclesMult, 0xfffe0000u,
                  0x12345678u, 9u);
    OperationCost("mult with rs below FFF00000h, a large negative: its MFLO waits 13 cycles", Ps1CyclesMult,
                  0x80000000u, 0x12345678u, 13u);
    OperationCost("divu: its MFLO waits 36 cycles, whatever the operands", Ps1CyclesDivu, 0x12345678u, 0x123u, 36u);
    OperationCost("div: its MFLO waits 36 cycles, whatever the operands", Ps1CyclesDiv, 0xfedcba98u, 0x123u, 36u);
    // psx-spx's "GTE": reading a GTE register, or a new command, before the command running ends holds the CPU until
    // it does, and the command list gives each command's cycles; an MFC2 right after a command waits them
    GteCost("RTPS: an MFC2 after it waits 15 cycles", Ps1CyclesGteRtps, 15u);
    GteCost("RTPT: an MFC2 after it waits 23 cycles", Ps1CyclesGteRtpt, 23u);
    GteCost("NCLIP: an MFC2 after it waits 8 cycles", Ps1CyclesGteNclip, 8u);
    GteCost("AVSZ3: an MFC2 after it waits 5 cycles", Ps1CyclesGteAvsz3, 5u);
    GteCost("MVMVA: an MFC2 after it waits 8 cycles", Ps1CyclesGteMvmva, 8u);
    GteCost("SQR: an MFC2 after it waits 5 cycles", Ps1CyclesGteSqr, 5u);
    GteCost("NCDS: an MFC2 after it waits 19 cycles", Ps1CyclesGteNcds, 19u);
    GteCost("NCCT: an MFC2 after it waits 39 cycles", Ps1CyclesGteNcct, 39u);
    // psx-spx's "DMA Channels": "CPU Operation during DMA", the CPU keeps running while it touches only its cache,
    // the scratchpad, COP0 and the GTE, and a read of RAM or a port waits for the transfer's end; "DMA Transfer
    // Rates", an OTC transfer moves a word a cycle. So 4095 instructions from the cache run during an OTC burst of
    // 2000h words, and the counter's read after them comes at the burst's end: from 8192 cycles and below 10240,
    // half way to the 12287 a CPU that stops for the whole burst takes
    static const char *const DMA = "an OTC burst of 2000h words: 4095 instructions from the cache run during it, "
                                   "and a port's read after them waits for its end, not for the two in a row";
    if (ReportStart(SUITE, DMA)) {
        const uint32_t madr = (uint32_t)(uintptr_t)&g_ordering_table[OTC_WORDS - 1u];
        Ps1CyclesQuiet();
        const uint32_t mode = *PS1_COUNTER2_MODE & 0xffffu;
        const uint32_t dpcr = *PS1_DPCR;
        *PS1_COUNTER2_MODE = COUNTER2_CPU_CLOCK;
        *PS1_DPCR = dpcr | DPCR_OTC_ON;
        const uint32_t cycles = Ps1CyclesDmaOverlap(65u, madr, OTC_WORDS);
        *PS1_DPCR = dpcr;
        *PS1_COUNTER2_MODE = mode;
        Ps1CyclesLoud();
        char detail[160];
        snprintf(detail, sizeof(detail),
                 "%lu cycles from the start to the read: the burst alone 8192, with the 4095 instructions after it "
                 "12287",
                 (unsigned long)cycles);
        ReportCase(SUITE, DMA, CHECK_BOUND, cycles >= OTC_WORDS && cycles < OTC_WORDS + 2048u, detail);
    }
    // psx-spx's "DMA Channels" and "Interrupts": starting a channel 6 (OTC) reverse burst clears
    // CHCR.24/28 by the very next read, writes the 24-bit reverse chain ending in 0x00FFFFFF,
    // raises DICR bits 30-31 and sets I_STAT bit 3 (DMA IRQ).
    static const char *const OTC_DONE =
        "an OTC burst completes by the next CHCR read with 24-bit chain, 0x00FFFFFF end, DICR flags and IRQ3";
    if (ReportStart(SUITE, OTC_DONE)) {
        volatile uint32_t *const dicr_reg = (volatile uint32_t *)(uintptr_t)0x1f8010f4u;
        volatile uint32_t *const istat_reg = (volatile uint32_t *)(uintptr_t)0x1f801070u;
        volatile uint32_t *const dma6_madr = (volatile uint32_t *)(uintptr_t)0x1f8010e0u;
        volatile uint32_t *const dma6_bcr = (volatile uint32_t *)(uintptr_t)0x1f8010e4u;
        volatile uint32_t *const dma6_chcr = (volatile uint32_t *)(uintptr_t)0x1f8010e8u;
        const uint32_t madr = (uint32_t)(uintptr_t)&g_ordering_table[OTC_WORDS - 1u] & 0x00ffffffu;
        g_ordering_table[0] = 0x11111111u;
        g_ordering_table[OTC_WORDS - 1u] = 0x22222222u;
        Ps1CyclesQuiet();
        const uint32_t saved_dpcr = *PS1_DPCR;
        const uint32_t saved_dicr = *dicr_reg;
        *PS1_DPCR = saved_dpcr | DPCR_OTC_ON;
        *dicr_reg = 0x00c00000u | (1u << 30);
        *istat_reg = ~PS1_ISTAT_DMA;
        *dma6_madr = madr;
        *dma6_bcr = OTC_WORDS;
        *dma6_chcr = 0x11000002u;
        const Ps1OtcBurstObserved obs = {
            .madr = madr,
            .chcr_after = *dma6_chcr,
            .first_entry = g_ordering_table[OTC_WORDS - 1u],
            .last_entry = g_ordering_table[0],
            .dicr_after = *dicr_reg,
            .istat_after = *istat_reg,
        };
        *dicr_reg = (saved_dicr & 0x00ffffffu) | (1u << 30);
        *istat_reg = ~PS1_ISTAT_DMA;
        *PS1_DPCR = saved_dpcr;
        Ps1CyclesLoud();
        char said[160];
        const bool ok = Ps1JudgeOtcBurst(&obs, said, sizeof(said));
        CHECK_TRUE(SUITE, OTC_DONE, CHECK_EXACT, ok, "%s", said);
    }
}
