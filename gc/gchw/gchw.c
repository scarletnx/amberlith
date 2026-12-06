// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gchw.h"

#include <gccore.h>
#include <ogc/aram.h>
#include <ogc/exi.h>
#include <ogc/irq.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/si.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "check.h"
#include "report.h"

static const char *const SUITE = "gchw";

// Where the answers come from: libogc, the GameCube's SDK, as its sources drive the hardware:
// video.c for the video interface's display interrupt 0 (DI0, its status in bit 15 of the
// register's high half at 0xcc002030, set once a frame at the line it names: video.c sets it at
// the frame's middle line, and DI1 at its first, so that the two make one retrace a field on an
// interlaced screen), tuxedo/interrupt.c
// for the processor interface's cause register (0xcc003000, the VI's line its bit 8), system.c for
// the SRAM's checksums, si.c and si.h for a standard controller's type, aram.c for ARAM's DMA; the
// NTSC and PAL field rates as ITU-R BT.601 gives them. The SRAM is read from its device as libogc's
// system.c reads it: channel 0, device 1, the command 0x20000100 (a read at 0x800004), then its 64
// bytes.

#define VI_DI0 ((volatile uint16_t *)0xcc002030u)
#define VI_DI0_STATUS 0x8000u
#define PI_CAUSE ((volatile uint32_t *)0xcc003000u)
#define PI_CAUSE_VI 0x00000100u

/// Waits with interrupts off until DI0's status is set, at most @p ticks of the time base; the
/// time base when it was, or 0 when it was not
static uint64_t WaitDisplayInterrupt(uint64_t ticks) {
    const uint64_t start = gettime();
    while ((*VI_DI0 & VI_DI0_STATUS) == 0u) {
        if (gettime() - start > ticks) {
            return 0u;
        }
    }
    return gettime();
}

static void DisplayInterrupt(void) {
    static const char *const NAME =
        "the video interface's display interrupt 0 comes once a frame, two fields on an interlaced "
        "screen, set in DI0 and in the processor interface's cause register as its bit 8, both "
        "clear once DI0's status is";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // A field is 675675 ticks of the 40.5 MHz time base on NTSC (40500000 x 1001 / 60000) and
    // 810000 on PAL; an interlaced frame two of them, a progressive one one. A non-interlaced
    // (double-strike) frame is 263 or 313 lines, whose rate no standard gives.
    const uint32_t scan = VIDEO_GetVideoScanMode();
    if (scan == VI_NON_INTERLACE) {
        ReportSkip(SUITE, NAME, REPORT_REASON_UNREFERENCED,
                   "the screen is non-interlaced (double-strike), whose frame rate no standard gives");
        return;
    }
    const bool pal = VIDEO_GetCurrentTvMode() == VI_PAL;
    const uint64_t field = (pal ? 810000u : 675675u) * (scan == VI_INTERLACE ? 2u : 1u);
    const uint32_t level = IRQ_Disable();
    // The interrupt libogc has not taken yet, if any, cleared: the wait starts at the next one
    *VI_DI0 = (uint16_t)(*VI_DI0 & ~VI_DI0_STATUS);
    const uint64_t first = WaitDisplayInterrupt(2u * field);
    const uint32_t cause_set = *PI_CAUSE & PI_CAUSE_VI;
    *VI_DI0 = (uint16_t)(*VI_DI0 & ~VI_DI0_STATUS);
    const uint32_t cause_clear = *PI_CAUSE & PI_CAUSE_VI;
    const uint64_t second = first == 0u ? 0u : WaitDisplayInterrupt(2u * field);
    *VI_DI0 = (uint16_t)(*VI_DI0 & ~VI_DI0_STATUS);
    IRQ_Restore(level);
    // One frame apart, within a hundredth of it: the two looks at the status are a loop's turn late
    // at most
    const uint64_t apart = second > first ? second - first : 0u;
    const uint64_t off = apart > field ? apart - field : field - apart;
    const bool passed = first != 0u && second != 0u && cause_set != 0u && cause_clear == 0u &&
                        off * 100u <= field;
    CHECK_TRUE(SUITE, NAME, CHECK_BOUND, passed,
               "DI0 %s, then %s; PI's cause bit 8 %s with it and %s once it cleared; %llu ticks "
               "apart where a frame is %llu (%s)",
               first != 0u ? "came" : "did not come within two frames",
               second != 0u ? "came again" : "did not come again",
               cause_set != 0u ? "set" : "clear", cause_clear != 0u ? "set" : "clear",
               (unsigned long long)apart, (unsigned long long)field,
               pal ? (scan == VI_INTERLACE ? "PAL, interlaced" : "PAL, progressive")
                   : (scan == VI_INTERLACE ? "NTSC, interlaced" : "NTSC, progressive"));
}

static void SramChecksums(void) {
    static const char *const NAME =
        "the SRAM's checksum is the sum of its halfwords 6 to 9 and its inverse checksum the sum "
        "of their complements";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(32) uint8_t bytes[64] = {0};
    bool read = false;
    if (EXI_Lock(EXI_CHANNEL_0, EXI_DEVICE_1, nullptr) != 0) {
        if (EXI_Select(EXI_CHANNEL_0, EXI_DEVICE_1, EXI_SPEED8MHZ) != 0) {
            uint32_t command = 0x20000100u;
            read = EXI_Imm(EXI_CHANNEL_0, &command, sizeof(command), EXI_WRITE, nullptr) != 0 &&
                   EXI_Sync(EXI_CHANNEL_0) != 0 &&
                   EXI_ImmEx(EXI_CHANNEL_0, bytes, sizeof(bytes), EXI_READ) != 0;
            EXI_Deselect(EXI_CHANNEL_0);
        }
        EXI_Unlock(EXI_CHANNEL_0);
    }
    if (!read) {
        ReportSkip(SUITE, NAME, REPORT_REASON_UNAVAILABLE,
                   "the expansion interface's IPL device did not take the SRAM's read");
        return;
    }
    // Halfwords 6 to 9 are bytes 12 to 19: the counter bias, the display offset, ntd, the language
    // and the flags (system.c's __buildchecksum)
    uint16_t sum = 0;
    uint16_t inverse = 0;
    for (size_t i = 0; i < 4u; ++i) {
        const uint16_t word = (uint16_t)(bytes[12u + 2u * i] << 8 | bytes[13u + 2u * i]);
        sum = (uint16_t)(sum + word);
        inverse = (uint16_t)(inverse + (uint16_t)~word);
    }
    const uint16_t checksum = (uint16_t)(bytes[0] << 8 | bytes[1]);
    const uint16_t checksum_inverse = (uint16_t)(bytes[2] << 8 | bytes[3]);
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, checksum == sum && checksum_inverse == inverse,
               "checksums %04x and %04x where the words give %04x and %04x", checksum,
               checksum_inverse, sum, inverse);
}

static void ControllerType(void) {
    static const char *const NAME =
        "a standard controller in port 1 answers the serial interface's type command with 09 00";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // si.h: SI_GC_CONTROLLER is 0x09000000, the type's high bytes; a port with nothing in it
    // answers SI_ERROR_NO_RESPONSE. SI_GetType sends the type command and answers
    // SI_ERROR_BUSY until its answer came (si.c): asked again every 10 ms, for a second at most.
    uint32_t type = SI_GetType(0);
    for (uint32_t i = 0; i < 100u && (type & SI_ERROR_BUSY) != 0u; ++i) {
        usleep(10000);
        type = SI_GetType(0);
    }
    if ((type & SI_ERROR_BUSY) != 0u) {
        CHECK_TRUE(SUITE, NAME, CHECK_EXACT, false, "type %08lx: still busy after a second",
                   (unsigned long)type);
        return;
    }
    if ((type & SI_ERROR_NO_RESPONSE) != 0u) {
        ReportSkip(SUITE, NAME, REPORT_REASON_UNAVAILABLE, "no controller answered in port 1");
        return;
    }
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, (type & 0xffff0000u) == SI_GC_CONTROLLER,
               "type %08lx", (unsigned long)type);
}

static void AramRoundTrip(void) {
    static const char *const NAME =
        "64 bytes taken to ARAM by its DMA and brought back by it come back the same";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(32) static uint8_t out[64];
    alignas(32) static uint8_t back[64];
    for (size_t i = 0; i < sizeof(out); ++i) {
        out[i] = (uint8_t)(i * 37u + 11u);
    }
    memset(back, 0, sizeof(back));
    const uint32_t base = AR_Init(nullptr, 0);
    DCFlushRange(out, sizeof(out));
    AR_StartDMA(AR_MRAMTOARAM, (uint32_t)out, base, sizeof(out));
    while (AR_GetDMAStatus() != 0u) {
    }
    DCInvalidateRange(back, sizeof(back));
    AR_StartDMA(AR_ARAMTOMRAM, (uint32_t)back, base, sizeof(back));
    while (AR_GetDMAStatus() != 0u) {
    }
    DCInvalidateRange(back, sizeof(back));
    size_t first = sizeof(back);
    for (size_t i = 0; i < sizeof(back); ++i) {
        if (back[i] != out[i]) {
            first = i;
            break;
        }
    }
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, first == sizeof(back),
               "byte %zu came back %02x where %02x went, at ARAM %08lx", first,
               first < sizeof(back) ? back[first] : 0u, first < sizeof(out) ? out[first] : 0u,
               (unsigned long)base);
}

void RunGcHw(void) {
    DisplayInterrupt();
    SramChecksums();
    ControllerType();
    AramRoundTrip();
}
