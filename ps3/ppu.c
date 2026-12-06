// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The PS3's ppu suite (docs/families/Cpu.md, docs/PS3.md "Its cores"): the PPU's two hardware
// threads at once on one word, as the Power ISA's Book II defines its reservations. lwarx and
// stwcx. (ldarx and stdcx. on a doubleword) add both threads' increments with none lost; a store
// of the other thread to the reserved granule makes the store conditional fail; and a writer's
// data, ordered by lwsync, is there for a reader that saw its flag and ordered its loads by isync.
// Each case runs its two threads through CoresRun, and the mode word deterministic, one thread of
// one core, skips them all: their question is the second thread. Every wait gives up after two
// seconds of the time base and says so, so a machine that never runs the other thread fails, never
// hangs; it reads the time base with mftb, which no reservation loses to, where a system call
// between lwarx and stwcx. may lose it.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/systime.h>

#include "check.h"
#include "cores.h"
#include "ppu.h"
#include "report.h"
#include "reservation.h"

static const char *const SUITE = "ppu";

/// The increments each thread adds, the rounds of the reservation and message cases, and how long
/// one thread waits for the other before it gives up, in seconds.
#define PPU_ADDS 200000u
#define PPU_ROUNDS 2000u
#define PPU_WAIT_SECONDS 2u
/// The Cell's reservation granule, a cache line of the PPU's L2: what the reservation covers and
/// what two words must be apart for one's store to leave the other's reservation alone.
#define PPU_GRANULE 128u

/// Each shared word in a granule of its own, so only the store a case means touches a reservation.
typedef struct {
    alignas(PPU_GRANULE) volatile uint32_t word;
    alignas(PPU_GRANULE) volatile uint64_t doubleword;
    alignas(PPU_GRANULE) volatile uint32_t ask;
    alignas(PPU_GRANULE) volatile uint32_t done;
    alignas(PPU_GRANULE) volatile uint32_t data[8];
    alignas(PPU_GRANULE) volatile uint32_t flag;
    alignas(PPU_GRANULE) volatile uint32_t seen;
    /// What each thread found, written by that thread alone.
    uint32_t failed[2];
    uint32_t wrong[2];
    uint32_t timed_out[2];
    uint32_t succeeded;
    /// The time base's ticks in PPU_WAIT_SECONDS, from lv2 before a case's threads start.
    uint64_t wait_ticks;
} PpuShared;

static PpuShared g_ppu;

/// Waits until @p word holds @p value, PPU_WAIT_SECONDS at most -> whether it came.
static bool WaitFor(const volatile uint32_t *word, uint32_t value) {
    const uint64_t start = Ps3TimeBase();
    while (*word != value) {
        if (Ps3TimeBase() - start > g_ppu.wait_ticks) {
            return false;
        }
    }
    return true;
}

/// ldarx/stdcx. adding @p add to @p doubleword until a store conditional takes -> the ones that
/// failed.
static uint32_t AddDoubleword(volatile uint64_t *doubleword, uint64_t add) {
    uint64_t value;
    uint32_t failed = 0;
    __asm__ volatile("1: ldarx %0,0,%3\n"
                     "   add %0,%0,%4\n"
                     "   stdcx. %0,0,%3\n"
                     "   beq+ 2f\n"
                     "   addi %1,%1,1\n"
                     "   b 1b\n"
                     "2:"
                     : "=&r"(value), "+b"(failed), "+m"(*doubleword)
                     : "r"(doubleword), "r"(add)
                     : "cr0", "memory");
    return failed;
}

/// One lwarx on @p word, then the wait for the other thread to say it stored there (or not), then
/// one stwcx. of what lwarx read plus one -> whether the store conditional took. A wait that
/// timed out is in @p timed_out.
static bool ReserveWaitStore(volatile uint32_t *word, uint32_t round, bool *timed_out) {
    uint32_t value;
    __asm__ volatile("lwarx %0,0,%1" : "=r"(value) : "r"(word) : "memory");
    g_ppu.ask = round;
    *timed_out = !WaitFor(&g_ppu.done, round);
    uint32_t cr;
    __asm__ volatile("stwcx. %2,0,%1\n"
                     "mfcr %0"
                     : "=r"(cr)
                     : "r"(word), "r"(value + 1u)
                     : "cr0", "memory");
    return (cr & 0x20000000u) != 0u;
}

/// Whether the run has the two threads a case asks for: under deterministic it has one, and the
/// case says so as asked.
static bool TwoThreads(const char *name) {
    if (CoresCount() >= 2u) {
        g_ppu.wait_ticks = sysGetTimebaseFrequency() * PPU_WAIT_SECONDS;
        return true;
    }
    ReportSkip(SUITE, name, REPORT_REASON_ASKED,
               CoresDeterministic()
                   ? "the mode word deterministic asks for one thread of one core, and this case's "
                     "question is the PPU's second hardware thread"
                   : "this run spreads no work over a second thread, and this case's question is "
                     "the PPU's second hardware thread");
    return false;
}

static void AddWords(uint32_t part, [[maybe_unused]] void *context) {
    uint32_t failed = 0;
    for (uint32_t i = 0; i < PPU_ADDS; ++i) {
        failed += Ps3AddWord(&g_ppu.word, 1u);
    }
    g_ppu.failed[part] = failed;
}

static void WordAdds(void) {
    static const char *const NAME =
        "lwarx and stwcx. add both hardware threads' increments to one word, none lost";
    if (!ReportStart(SUITE, NAME) || !TwoThreads(NAME)) {
        return;
    }
    g_ppu.word = 0;
    (void)CoresRun(2u, AddWords, nullptr);
    const uint32_t got = g_ppu.word;
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, got == 2u * PPU_ADDS,
               "the word holds %u, not the %u that two threads' %u increments make (the store "
               "conditionals failed %u and %u times)",
               (unsigned)got, (unsigned)(2u * PPU_ADDS), (unsigned)PPU_ADDS,
               (unsigned)g_ppu.failed[0], (unsigned)g_ppu.failed[1]);
}

/// The doubleword's increment, with a bit in each word of it, so a carry or a half lost shows.
#define PPU_STEP 0x0000000100000003ull

static void AddDoublewords(uint32_t part, [[maybe_unused]] void *context) {
    uint32_t failed = 0;
    for (uint32_t i = 0; i < PPU_ADDS; ++i) {
        failed += AddDoubleword(&g_ppu.doubleword, PPU_STEP);
    }
    g_ppu.failed[part] = failed;
}

static void DoublewordAdds(void) {
    static const char *const NAME =
        "ldarx and stdcx. add both hardware threads' increments to one doubleword, none lost";
    if (!ReportStart(SUITE, NAME) || !TwoThreads(NAME)) {
        return;
    }
    g_ppu.doubleword = 0;
    (void)CoresRun(2u, AddDoublewords, nullptr);
    const uint64_t got = g_ppu.doubleword;
    const uint64_t want = 2ull * PPU_ADDS * PPU_STEP;
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, got == want,
               "the doubleword holds 0x%016llx, not the 0x%016llx that two threads' %u increments "
               "of 0x%016llx make (the store conditionals failed %u and %u times)",
               (unsigned long long)got, (unsigned long long)want, (unsigned)PPU_ADDS,
               (unsigned long long)PPU_STEP, (unsigned)g_ppu.failed[0],
               (unsigned)g_ppu.failed[1]);
}

/// Thread 0 reserves the word and waits; thread 1 stores to it in odd rounds and leaves it alone in
/// even ones, then says it is done. A store conditional must fail after every store, and take in
/// at least one round of each kind with none, or the case would pass on a machine where it never
/// takes.
static void Reservations(uint32_t part, [[maybe_unused]] void *context) {
    if (part == 0u) {
        uint32_t taken_after_store = 0;
        uint32_t timed_out = 0;
        for (uint32_t round = 1; round <= PPU_ROUNDS; ++round) {
            bool waited_out = false;
            const bool taken = ReserveWaitStore(&g_ppu.word, round, &waited_out);
            timed_out += waited_out ? 1u : 0u;
            if (round % 2u == 1u) {
                taken_after_store += taken ? 1u : 0u;
            } else {
                g_ppu.succeeded += taken ? 1u : 0u;
            }
            if (waited_out) {
                break;
            }
        }
        g_ppu.wrong[0] = taken_after_store;
        g_ppu.timed_out[0] = timed_out;
    } else {
        uint32_t timed_out = 0;
        for (uint32_t round = 1; round <= PPU_ROUNDS; ++round) {
            if (!WaitFor(&g_ppu.ask, round)) {
                timed_out = 1;
                break;
            }
            if (round % 2u == 1u) {
                g_ppu.word = round;
            }
            __asm__ volatile("sync" ::: "memory");
            g_ppu.done = round;
        }
        g_ppu.timed_out[1] = timed_out;
    }
}

static void ReservationLost(void) {
    static const char *const NAME =
        "a store of the other hardware thread to the reserved granule makes stwcx. fail";
    if (!ReportStart(SUITE, NAME) || !TwoThreads(NAME)) {
        return;
    }
    g_ppu.word = 0;
    g_ppu.ask = 0;
    g_ppu.done = 0;
    g_ppu.succeeded = 0;
    g_ppu.wrong[0] = 0;
    g_ppu.timed_out[0] = g_ppu.timed_out[1] = 0;
    (void)CoresRun(2u, Reservations, nullptr);
    const bool waited = g_ppu.timed_out[0] == 0u && g_ppu.timed_out[1] == 0u;
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, waited && g_ppu.wrong[0] == 0u && g_ppu.succeeded > 0u,
               "%s; of %u rounds where the other thread stored to the reserved word, stwcx. took "
               "in %u (it takes in none); of %u where it did not, stwcx. took in %u (at least one)",
               waited ? "both threads kept in step"
                      : "a thread waited past 2 s for the other, which never answered",
               (unsigned)(PPU_ROUNDS / 2u), (unsigned)g_ppu.wrong[0], (unsigned)(PPU_ROUNDS / 2u),
               (unsigned)g_ppu.succeeded);
}

/// Thread 0 writes a round's data, lwsync, then the flag; thread 1 waits for the flag, isync, reads
/// the data and says it saw the round, before thread 0 writes the next.
static void Messages(uint32_t part, [[maybe_unused]] void *context) {
    if (part == 0u) {
        for (uint32_t round = 1; round <= PPU_ROUNDS; ++round) {
            for (uint32_t k = 0; k < 8u; ++k) {
                g_ppu.data[k] = round * 8u + k;
            }
            __asm__ volatile("lwsync" ::: "memory");
            g_ppu.flag = round;
            if (!WaitFor(&g_ppu.seen, round)) {
                g_ppu.timed_out[0] = 1;
                return;
            }
        }
    } else {
        uint32_t wrong = 0;
        for (uint32_t round = 1; round <= PPU_ROUNDS; ++round) {
            if (!WaitFor(&g_ppu.flag, round)) {
                g_ppu.timed_out[1] = 1;
                break;
            }
            __asm__ volatile("isync" ::: "memory");
            for (uint32_t k = 0; k < 8u; ++k) {
                wrong += g_ppu.data[k] != round * 8u + k ? 1u : 0u;
            }
            g_ppu.seen = round;
        }
        g_ppu.wrong[1] = wrong;
    }
}

static void MessagePassing(void) {
    static const char *const NAME =
        "a reader that sees the writer's flag reads the data the writer stored before it";
    if (!ReportStart(SUITE, NAME) || !TwoThreads(NAME)) {
        return;
    }
    g_ppu.flag = 0;
    g_ppu.seen = 0;
    g_ppu.wrong[1] = 0;
    g_ppu.timed_out[0] = g_ppu.timed_out[1] = 0;
    (void)CoresRun(2u, Messages, nullptr);
    const bool waited = g_ppu.timed_out[0] == 0u && g_ppu.timed_out[1] == 0u;
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, waited && g_ppu.wrong[1] == 0u,
               "%s; of %u rounds of 8 words, the reader found %u words that were not the round's",
               waited ? "both threads kept in step"
                      : "a thread waited past 2 s for the other, which never answered",
               (unsigned)PPU_ROUNDS, (unsigned)g_ppu.wrong[1]);
}

void RunPs3Ppu(void) {
    WordAdds();
    DoublewordAdds();
    ReservationLost();
    MessagePassing();
}
