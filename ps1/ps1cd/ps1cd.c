// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps1cd.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "report.h"

static const char *const SUITE = "ps1cd";

// psx-spx's "CDROM Controller I/O Ports": four registers from 1F801800h in four banks. Register 0
// selects the bank (bits 0-1) and reads as HSTS, BUSYSTS bit 7 and RSLRRDY (a response byte to
// read) bit 5; register 1 takes a command (bank 0) and reads the response FIFO; register 2 takes a
// parameter (bank 0) or HINTMSK (bank 1); register 3 reads HINTMSK in bank 0 and HINTSTS in bank 1,
// whose bits 0-2 are the interrupt the controller raised, and takes HCLRCTL in bank 1, whose bits
// 0-4 acknowledge it.
#define CD_REG(n) ((volatile uint8_t *)(uintptr_t)(0x1f801800u + (n)))
constexpr uint8_t CD_BUSY = 0x80u;
constexpr uint8_t CD_RESULT = 0x20u;
constexpr uint8_t CD_ALL = 0x1fu;
// The interrupt controller (psx-spx's "Interrupts"): I_STAT and I_MASK, IRQ2 the CD-ROM's
#define PS1_I_STAT ((volatile uint32_t *)(uintptr_t)0x1f801070u)
#define PS1_I_MASK ((volatile uint32_t *)(uintptr_t)0x1f801074u)
constexpr uint32_t IRQ_CDROM = 1u << 2;
// Root counter 2 times the waits: its mode's bits 8-9 at 2 count an eighth of the CPU clock, and a
// write to the mode sets the count to nought (psx-spx's "Timers")
#define PS1_COUNTER2 ((volatile uint32_t *)(uintptr_t)0x1f801120u)
#define PS1_COUNTER2_MODE ((volatile uint32_t *)(uintptr_t)0x1f801124u)
constexpr uint32_t COUNTER2_BY_8 = 0x200u;

// The commands, by psx-spx's "CDROM Controller Command Summary"
constexpr uint8_t CMD_GETSTAT = 0x01u;
constexpr uint8_t CMD_SETLOC = 0x02u;
constexpr uint8_t CMD_READN = 0x06u;
constexpr uint8_t CMD_STOP = 0x08u;
constexpr uint8_t CMD_PAUSE = 0x09u;
constexpr uint8_t CMD_INIT = 0x0au;
constexpr uint8_t CMD_SETMODE = 0x0eu;
constexpr uint8_t CMD_GETTN = 0x13u;
constexpr uint8_t CMD_GETTD = 0x14u;
// Setmode's bit 7: double speed
constexpr uint8_t MODE_DOUBLE = 0x80u;

// Waits, in CPU cycles (33868800 a second): a first response comes within 0003115Bh of the command
// (psx-spx's "Response Timings", Nop's maximum; Init's average is 00013CCEh), so 2000000 is long; a
// second response after a spin-up or a seek, or a sector, within two seconds.
constexpr uint64_t WAIT_FIRST = 2000000u;
constexpr uint64_t WAIT_SECOND = 67737600u;
// psx-spx's measured second response of Pause during a double-speed read: 010477Ah to 011B302h
// cycles. The table does not say whether it counts from the command or from its first response,
// which comes up to 0003115Bh after it: the case takes the range both readings allow.
constexpr uint64_t PAUSE_2X_LOW = 0x010477au - 0x0003115bu;
constexpr uint64_t PAUSE_2X_HIGH = 0x011b302u;
// After Init's second response, a Pause it aborted would have answered by then: the window waits
// past the slowest single-speed Pause of the table, 0216E3Ch
constexpr uint64_t AFTER_PAUSE = 0x0216e3cu + 0x100000u;
// Stop's second response at single speed comes 0C3BC41h to 0DA554Dh cycles after it: past that, it
// never will
constexpr uint64_t AFTER_STOP = 0x0da554du + 0x100000u;
// Sectors timed for a rate, and the share it may miss by
constexpr uint32_t RATE_SECTORS = 30u;
constexpr uint32_t RATE_PERMILLE = 10u;
constexpr uint64_t PS1_CLOCK = 33868800u;

// The cases that need a disc, by name: run in this order, or skipped together with no disc
static const char *const NAME_INIT = "Init answers INT3, then INT2";
static const char *const NAME_GETTN = "GetTN answers the first and the last track, 01h and 01h on Amberlith's disc";
static const char *const NAME_GETTD = "GetTD of track 1 answers 00:02, where the disc's first track starts";
static const char *const NAME_RATE1 = "ReadN at single speed delivers 75 sectors a second";
static const char *const NAME_RATE2 = "ReadN at double speed delivers 150 sectors a second";
static const char *const NAME_PAUSE =
    "Pause during a double-speed read answers INT2 865823 to 1160962 cycles after its INT3, psx-spx's measured "
    "010477Ah to 011B302h";
static const char *const NAME_INITABORT =
    "Pause during a read, then Init: Init's INT3 and INT2 come, and no INT2 of the Pause after them, as Init "
    "aborts every command";
static const char *const NAME_PAUSEMODE =
    "Pause during a read, then Setmode: Setmode's INT3 and the Pause's INT2 both come, once each";
static const char *const NAME_STOPMODE =
    "Stop during a read, then Setmode: Setmode's INT3 comes, and Stop's INT2 never does";

static struct {
    // What the suite changes, put back after: I_MASK, HINTMSK and counter 2's mode
    uint32_t imask;
    uint32_t counter2_mode;
    uint8_t hintmsk;
    // Counter 2 kept to 64 bits, in eighths of the CPU clock
    uint16_t counter2_last;
    uint64_t counter2_high;
    // The last interrupt's response bytes
    uint8_t response[16];
    uint32_t responses;
} g_ps1cd;

// The CPU cycles since the suite started, from counter 2; read at least every 524288 cycles, which
// every wait here does
static uint64_t Cycles(void) {
    const uint16_t now = (uint16_t)*PS1_COUNTER2;
    g_ps1cd.counter2_high += (uint16_t)(now - g_ps1cd.counter2_last);
    g_ps1cd.counter2_last = now;
    return g_ps1cd.counter2_high * 8u;
}

static void Bank(uint8_t bank) {
    *CD_REG(0) = bank;
}

// The interrupt raised (HINTSTS bits 0-2), 0 when none
static uint8_t Raised(void) {
    Bank(1u);
    const uint8_t type = (uint8_t)(*CD_REG(3) & 7u);
    Bank(0u);
    return type;
}

// Acknowledges the controller's interrupt, and its line in the interrupt controller
static void Acknowledge(void) {
    Bank(1u);
    *CD_REG(3) = CD_ALL;
    Bank(0u);
    *PS1_I_STAT = ~IRQ_CDROM;
}

// The next interrupt within @p cycles: its type, 0 when none came; its response bytes in
// g_ps1cd.response. It is left unacknowledged.
static uint8_t Next(uint64_t cycles) {
    const uint64_t end = Cycles() + cycles;
    uint8_t type = 0u;
    do {
        type = Raised();
    } while (type == 0u && Cycles() < end);
    g_ps1cd.responses = 0u;
    while (type != 0u && (*CD_REG(0) & CD_RESULT) != 0u && g_ps1cd.responses < sizeof(g_ps1cd.response)) {
        g_ps1cd.response[g_ps1cd.responses++] = *CD_REG(1);
    }
    return type;
}

// The next interrupt within @p cycles that is not a sector's (INT1), acknowledged, as Next; the
// sectors' INT1s on the way are acknowledged and passed over
static uint8_t NextAnswer(uint64_t cycles) {
    const uint64_t end = Cycles() + cycles;
    while (true) {
        const uint64_t now = Cycles();
        const uint8_t type = Next(now < end ? end - now : 0u);
        if (type != 0u) {
            Acknowledge();
        }
        if (type != 1u) {
            return type;
        }
    }
}

// Sends command @p command with @p count parameters, once the controller takes one (BUSYSTS off)
static void Send(uint8_t command, const uint8_t *params, uint32_t count) {
    const uint64_t end = Cycles() + WAIT_FIRST;
    while ((*CD_REG(0) & CD_BUSY) != 0u && Cycles() < end) {
    }
    Bank(0u);
    for (uint32_t i = 0u; i < count; ++i) {
        *CD_REG(2) = params[i];
    }
    *CD_REG(1) = command;
}

// Sends @p command and waits for its first response: true when it was INT3, acknowledged
static bool Command(uint8_t command, const uint8_t *params, uint32_t count) {
    Send(command, params, count);
    return NextAnswer(WAIT_FIRST) == 3u;
}

// Init and its second response: the drive at 20h, its motor on, nothing pending
static bool Init(void) {
    return Command(CMD_INIT, nullptr, 0u) && NextAnswer(WAIT_SECOND) == 2u;
}

// A read from the disc's first data, sector 16 (00:02:16), at double speed when @p fast, up to its
// first sector, whose INT1 is acknowledged -> true
static bool Reading(bool fast) {
    const uint8_t mode[1] = {fast ? MODE_DOUBLE : 0u};
    const uint8_t at[3] = {0x00u, 0x02u, 0x16u};
    if (!Command(CMD_SETMODE, mode, 1u) || !Command(CMD_SETLOC, at, 3u) || !Command(CMD_READN, nullptr, 0u)) {
        return false;
    }
    if (Next(WAIT_SECOND) != 1u) {
        return false;
    }
    Acknowledge();
    return true;
}

static void GetStat(void) {
    static const char *const NAME = "GetStat answers INT3 with one byte, the drive's stat";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Send(CMD_GETSTAT, nullptr, 0u);
    const uint8_t type = Next(WAIT_FIRST);
    const uint32_t bytes = g_ps1cd.responses;
    Acknowledge();
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, type == 3u && bytes == 1u, "INT%u with %lu bytes", type,
               (unsigned long)bytes);
}

static void InitOrder(void) {
    const char *const NAME = NAME_INIT;
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Send(CMD_INIT, nullptr, 0u);
    const uint8_t first = NextAnswer(WAIT_FIRST);
    const uint8_t second = NextAnswer(WAIT_SECOND);
    CHECK_TRUE(SUITE, NAME, CHECK_POSITION, first == 3u && second == 2u, "INT%u, then INT%u", first, second);
}

static void TrackCount(void) {
    const char *const NAME = NAME_GETTN;
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    Send(CMD_GETTN, nullptr, 0u);
    const uint8_t type = Next(WAIT_FIRST);
    const uint8_t *const r = g_ps1cd.response;
    const bool shape = type == 3u && g_ps1cd.responses == 3u;
    const uint8_t first = shape ? r[1] : 0u;
    const uint8_t last = shape ? r[2] : 0u;
    const uint32_t bytes = g_ps1cd.responses;
    Acknowledge();
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, shape && first == 1u && last == 1u,
               "INT%u with %lu bytes, tracks %02Xh to %02Xh", type, (unsigned long)bytes, first, last);
}

static void TrackStart(void) {
    const char *const NAME = NAME_GETTD;
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const uint8_t track[1] = {0x01u};
    Send(CMD_GETTD, track, 1u);
    const uint8_t type = Next(WAIT_FIRST);
    const uint8_t *const r = g_ps1cd.response;
    const bool shape = type == 3u && g_ps1cd.responses == 3u;
    const uint8_t minute = shape ? r[1] : 0xffu;
    const uint8_t second = shape ? r[2] : 0xffu;
    const uint32_t bytes = g_ps1cd.responses;
    Acknowledge();
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, shape && minute == 0x00u && second == 0x02u,
               "INT%u with %lu bytes, %02X:%02X", type, (unsigned long)bytes, minute, second);
}

// A case on ReadN's rate at double speed when @p fast: @p expected sectors a second, within
// RATE_PERMILLE thousandths, over RATE_SECTORS sectors after the first
static void Rate(const char *name, bool fast, uint32_t expected) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    if (!Reading(fast)) {
        ReportCase(SUITE, name, CHECK_BOUND, false, "the read never delivered its first sector");
        Init();
        return;
    }
    const uint64_t start = Cycles();
    uint32_t sectors = 0u;
    while (sectors < RATE_SECTORS && Next(WAIT_SECOND) == 1u) {
        Acknowledge();
        ++sectors;
    }
    const uint64_t took = Cycles() - start;
    Command(CMD_PAUSE, nullptr, 0u);
    NextAnswer(WAIT_SECOND);
    // sectors a second, in thousandths
    const uint64_t rate = took != 0u ? (uint64_t)sectors * PS1_CLOCK * 1000u / took : 0u;
    const uint64_t low = (uint64_t)expected * (1000u - RATE_PERMILLE);
    const uint64_t high = (uint64_t)expected * (1000u + RATE_PERMILLE);
    char detail[128];
    snprintf(detail, sizeof(detail), "%lu sectors in %lu cycles: %lu.%03lu a second, expected %lu",
             (unsigned long)sectors, (unsigned long)took, (unsigned long)(rate / 1000u),
             (unsigned long)(rate % 1000u), (unsigned long)expected);
    ReportCase(SUITE, name, CHECK_BOUND, sectors == RATE_SECTORS && rate >= low && rate <= high, detail);
}

static void PauseTime(void) {
    const char *const NAME = NAME_PAUSE;
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    if (!Reading(true)) {
        ReportCase(SUITE, NAME, CHECK_BOUND, false, "the read never delivered its first sector");
        Init();
        return;
    }
    Send(CMD_PAUSE, nullptr, 0u);
    const uint8_t first = NextAnswer(WAIT_FIRST);
    const uint64_t at = Cycles();
    const uint8_t second = NextAnswer(WAIT_SECOND);
    const uint64_t took = Cycles() - at;
    CHECK_TRUE(SUITE, NAME, CHECK_BOUND,
               first == 3u && second == 2u && took >= PAUSE_2X_LOW && took <= PAUSE_2X_HIGH,
               "INT%u, then INT%u %lu cycles after it", first, second, (unsigned long)took);
}

static void InitAbortsPause(void) {
    const char *const NAME = NAME_INITABORT;
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    if (!Reading(true)) {
        ReportCase(SUITE, NAME, CHECK_POSITION, false, "the read never delivered its first sector");
        Init();
        return;
    }
    Send(CMD_PAUSE, nullptr, 0u);
    const uint8_t pause = NextAnswer(WAIT_FIRST);
    Send(CMD_INIT, nullptr, 0u);
    const uint8_t first = NextAnswer(WAIT_FIRST);
    const uint8_t second = NextAnswer(WAIT_SECOND);
    const uint8_t after = NextAnswer(AFTER_PAUSE);
    CHECK_TRUE(SUITE, NAME, CHECK_POSITION, pause == 3u && first == 3u && second == 2u && after == 0u,
               "Pause INT%u; Init INT%u, then INT%u; after them INT%u (0: none)", pause, first, second, after);
}

static void PauseThenSetmode(void) {
    const char *const NAME = NAME_PAUSEMODE;
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    if (!Reading(true)) {
        ReportCase(SUITE, NAME, CHECK_POSITION, false, "the read never delivered its first sector");
        Init();
        return;
    }
    Send(CMD_PAUSE, nullptr, 0u);
    const uint8_t pause = NextAnswer(WAIT_FIRST);
    const uint8_t mode[1] = {MODE_DOUBLE};
    Send(CMD_SETMODE, mode, 1u);
    // the order of the two is not judged: psx-spx says both come, not which first
    uint32_t threes = 0u;
    uint32_t twos = 0u;
    uint32_t others = 0u;
    for (uint32_t i = 0u; i < 3u; ++i) {
        const uint8_t type = NextAnswer(i < 2u ? WAIT_SECOND : AFTER_PAUSE);
        threes += type == 3u;
        twos += type == 2u;
        others += type != 0u && type != 2u && type != 3u;
    }
    CHECK_TRUE(SUITE, NAME, CHECK_POSITION, pause == 3u && threes == 1u && twos == 1u && others == 0u,
               "Pause INT%u; then %lu INT3, %lu INT2 and %lu others", pause, (unsigned long)threes,
               (unsigned long)twos, (unsigned long)others);
}

static void StopThenSetmode(void) {
    const char *const NAME = NAME_STOPMODE;
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    if (!Reading(false)) {
        ReportCase(SUITE, NAME, CHECK_POSITION, false, "the read never delivered its first sector");
        Init();
        return;
    }
    Send(CMD_STOP, nullptr, 0u);
    const uint8_t stop = NextAnswer(WAIT_FIRST);
    const uint8_t mode[1] = {0u};
    Send(CMD_SETMODE, mode, 1u);
    const uint8_t setmode = NextAnswer(WAIT_FIRST);
    const uint8_t after = NextAnswer(AFTER_STOP);
    CHECK_TRUE(SUITE, NAME, CHECK_POSITION, stop == 3u && setmode == 3u && after == 0u,
               "Stop INT%u; Setmode INT%u; after them INT%u (0: none)", stop, setmode, after);
    // the motor back on for what comes next
    Init();
}

// psx-spx's "Init": "Multiple effects at once. Sets mode=20h, activates drive motor, Standby, abort
// all commands"; "BUSYSTS flag": a Pause then a Setmode, Stop or SeekL after its first response "will
// not drop any of the two commands", while a Setmode or Pause after Stop's first response "will drop
// the second response of Stop()". The cases follow their sentences, and the read's rate its 75
// sectors a second at single speed and 150 at double.
void RunPs1Cd(void) {
    g_ps1cd.imask = *PS1_I_MASK;
    *PS1_I_MASK = g_ps1cd.imask & ~IRQ_CDROM;
    g_ps1cd.counter2_mode = *PS1_COUNTER2_MODE & 0xffffu;
    *PS1_COUNTER2_MODE = COUNTER2_BY_8;
    g_ps1cd.counter2_last = (uint16_t)*PS1_COUNTER2;
    g_ps1cd.counter2_high = 0u;
    Bank(0u);
    g_ps1cd.hintmsk = (uint8_t)(*CD_REG(3) & CD_ALL);
    Bank(1u);
    *CD_REG(2) = CD_ALL;
    Acknowledge();

    GetStat();
    // a drive with a disc answers GetTN with INT3; with none, INT5
    Send(CMD_GETTN, nullptr, 0u);
    const uint8_t probe = Next(WAIT_FIRST);
    const uint8_t error = g_ps1cd.responses > 1u ? g_ps1cd.response[1] : 0u;
    Acknowledge();
    if (probe != 3u) {
        const char *const DISC[] = {NAME_INIT,  NAME_GETTN,     NAME_GETTD,     NAME_RATE1,   NAME_RATE2,
                                    NAME_PAUSE, NAME_INITABORT, NAME_PAUSEMODE, NAME_STOPMODE};
        char detail[96];
        snprintf(detail, sizeof(detail), "no disc: GetTN answered INT%u, error %02Xh", probe, error);
        for (size_t i = 0; i < sizeof(DISC) / sizeof(DISC[0]); ++i) {
            ReportSkip(SUITE, DISC[i], REPORT_REASON_UNAVAILABLE, detail);
        }
    } else {
        InitOrder();
        TrackCount();
        TrackStart();
        Rate(NAME_RATE1, false, 75u);
        Rate(NAME_RATE2, true, 150u);
        PauseTime();
        InitAbortsPause();
        PauseThenSetmode();
        StopThenSetmode();
    }

    Acknowledge();
    Bank(1u);
    *CD_REG(2) = g_ps1cd.hintmsk;
    Bank(0u);
    *PS1_I_STAT = ~IRQ_CDROM;
    *PS1_COUNTER2_MODE = g_ps1cd.counter2_mode;
    *PS1_I_MASK = g_ps1cd.imask;
}
