// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The GameCube's side of platform.h (docs/Frontends.md, docs/GameCube.md): its log is the UART on
// the expansion interface's IPL device and a USB Gecko in memory card slot B when one answers; its
// time sources are the time base and the C library's clocks, counted against the video interface's
// retraces; no sockets and no drawing surface, since its steps run neither suite.

#include <gccore.h>
#include <ogc/exi.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/usbgecko.h>
#include <stdint.h>
#include <string.h>

#include "clocks.h"
#include "platform.h"

// The IPL device's UART, as libogc's exi.c (WriteUARTN) drives it: channel 0, device 1; a command
// word, bit 31 a write and bits 6 to 30 the address 0x800400, then the bytes; a read of the same
// address gives how many of its 16 places hold bytes not sent yet.
#define GC_UART_CHANNEL EXI_CHANNEL_0
#define GC_UART_DEVICE EXI_DEVICE_1
#define GC_UART_READ 0x20010000u
#define GC_UART_WRITE 0xA0010000u
#define GC_UART_PLACES 16u

// A line goes out in pieces of 254 bytes, each followed by a carriage return and a newline, the
// last one shorter (empty for a line whose length is a multiple of 254), as the PS2's and the PS1's
// do: a reader joins a piece of 254 to the one after it (tools/ps2-report.py). Dolphin's IPL device
// takes a line at the carriage return, xspe's at either.
#define GC_LOG_PIECE 254u

static struct {
    bool started;
    // A USB Gecko answered in slot B
    bool gecko;
    // The video interface's retraces since the clocks family opened its beat, counted by its
    // retrace interrupt, and the callback it had before
    volatile uint32_t retraces;
    VIRetraceCallback before;
    // The clocks family's sources and beat, the beat's rate set by PlatformClocksOf
    PlatformClocks clocks;
} g_platform_gc;

/// The places free in the UART's queue, or -1 when the device did not take the command.
static int UartRoom(void) {
    if (EXI_Select(GC_UART_CHANNEL, GC_UART_DEVICE, EXI_SPEED8MHZ) == 0) {
        return -1;
    }
    uint32_t command = GC_UART_READ;
    uint8_t queued = 0;
    EXI_Imm(GC_UART_CHANNEL, &command, sizeof(command), EXI_WRITE, nullptr);
    EXI_Sync(GC_UART_CHANNEL);
    EXI_Imm(GC_UART_CHANNEL, &queued, sizeof(queued), EXI_READ, nullptr);
    EXI_Sync(GC_UART_CHANNEL);
    EXI_Deselect(GC_UART_CHANNEL);
    return queued > GC_UART_PLACES ? 0 : (int)(GC_UART_PLACES - queued);
}

/// @p length bytes to the UART, as many at a time as its queue has room for, four to a transfer.
/// Gives up on a device that does not take a command or leaves its queue full a million times
/// over, so a console without the UART is never held.
static void UartWrite(const char *bytes, size_t length) {
    if (EXI_Lock(GC_UART_CHANNEL, GC_UART_DEVICE, nullptr) == 0) {
        return;
    }
    size_t at = 0;
    uint32_t full = 0;
    while (at < length) {
        const int room = UartRoom();
        if (room < 0) {
            break;
        }
        if (room == 0) {
            if (++full == 1000000u) {
                break;
            }
            continue;
        }
        if (EXI_Select(GC_UART_CHANNEL, GC_UART_DEVICE, EXI_SPEED8MHZ) == 0) {
            break;
        }
        uint32_t command = GC_UART_WRITE;
        EXI_Imm(GC_UART_CHANNEL, &command, sizeof(command), EXI_WRITE, nullptr);
        EXI_Sync(GC_UART_CHANNEL);
        size_t free_bytes = (size_t)room;
        while (free_bytes > 0u && at < length) {
            uint8_t four[4] = {0};
            size_t count = length - at < 4u ? length - at : 4u;
            count = count < free_bytes ? count : free_bytes;
            memcpy(four, bytes + at, count);
            EXI_Imm(GC_UART_CHANNEL, four, (u32)count, EXI_WRITE, nullptr);
            EXI_Sync(GC_UART_CHANNEL);
            at += count;
            free_bytes -= count;
        }
        EXI_Deselect(GC_UART_CHANNEL);
    }
    EXI_Unlock(GC_UART_CHANNEL);
}

static void LogPiece(const char *bytes, size_t length) {
    char piece[GC_LOG_PIECE + 2u];
    memcpy(piece, bytes, length);
    piece[length] = '\r';
    piece[length + 1u] = '\n';
    UartWrite(piece, length + 2u);
    if (g_platform_gc.gecko) {
        usb_sendbuffer_safe(EXI_CHANNEL_1, piece, (int)(length + 2u));
    }
}

void PlatformLog(const char *line, size_t length) {
    if (!g_platform_gc.started) {
        g_platform_gc.started = true;
        g_platform_gc.gecko = usb_isgeckoalive(EXI_CHANNEL_1) != 0;
    }
    size_t at = 0;
    do {
        const size_t piece = length - at < GC_LOG_PIECE ? length - at : GC_LOG_PIECE;
        LogPiece(line + at, piece);
        at += piece;
        if (piece < GC_LOG_PIECE) {
            break;
        }
    } while (true);
}

bool PlatformLogIsStandardOutput(void) {
    return false;
}

const char *PlatformError(void) {
    return "the GameCube's frontend has no network";
}

bool PlatformSocketsOpen(void) {
    return false;
}

void PlatformSocketsClose(void) {}

size_t PlatformNetworkOff(char *out, size_t out_size) {
    if (out != nullptr && out_size > 0u) {
        out[0] = '\0';
    }
    return 0;
}

// ---- the clocks family's sources (docs/families/Clocks.md) ----

#define GC_TIMEBASE_FROM                                                                           \
    "a quarter of the 162 MHz bus clock, 40.5 MHz (libogc's tuxedo/ppc/clock.h: PPC_TIMER_CLOCK "  \
    "is PPC_BUS_CLOCK / 4)"
#define GC_TIMEBASE_STEP_FROM                                                                      \
    "the time base counts up by one each tick (PowerPC Operating Environment Architecture, Book "   \
    "III: the time base)"

static PlatformClockRead ReadTimeBase(uint64_t *count, [[maybe_unused]] char *why,
                                      [[maybe_unused]] size_t why_size) {
    // libogc's gettime: TBU, TBL and TBU again until the two TBU agree
    *count = gettime();
    return PLATFORM_CLOCK_READ;
}

static const PlatformClock GC_CLOCKS[] = {
    { "the time base (mftbu, mftb)", PLATFORM_CLOCK_COUNTER, 64u, PPC_TIMER_CLOCK, 1u,
      GC_TIMEBASE_FROM, 1u, GC_TIMEBASE_STEP_FROM, ReadTimeBase, nullptr, nullptr },
    { "clock_gettime(CLOCK_MONOTONIC)", PLATFORM_CLOCK_COUNTER, 64u, 1000000000u, 1u,
      "POSIX: clock_gettime counts nanoseconds", 0u, nullptr, ClocksReadMonotonic, nullptr,
      nullptr },
    { "time()", PLATFORM_CLOCK_DATE, 64u, 1u, 1u, "POSIX: time counts seconds since 1970", 1u,
      "POSIX: time counts whole seconds", ClocksReadTime, nullptr, nullptr },
};

static void Retrace(u32 count) {
    ++g_platform_gc.retraces;
    if (g_platform_gc.before != nullptr) {
        g_platform_gc.before(count);
    }
}

static bool BlankOpen([[maybe_unused]] char *why, [[maybe_unused]] size_t why_size) {
    g_platform_gc.retraces = 0;
    g_platform_gc.before = VIDEO_SetPostRetraceCallback(Retrace);
    return true;
}

static void BlankClose(void) {
    VIDEO_SetPostRetraceCallback(g_platform_gc.before);
    g_platform_gc.before = nullptr;
}

/// The video interface's retraces since the family opened its beat: one a field, each counted in
/// the retrace interrupt (libogc's post-retrace callback).
static uint32_t Blanks(void) {
    return g_platform_gc.retraces;
}

const PlatformClocks *PlatformClocksOf(void) {
    PlatformClocks *const clocks = &g_platform_gc.clocks;
    clocks->sources = GC_CLOCKS;
    clocks->count = sizeof(GC_CLOCKS) / sizeof(GC_CLOCKS[0]);
    clocks->vblank_open = BlankOpen;
    clocks->vblank_close = BlankClose;
    clocks->vblanks = Blanks;
    clocks->vblank_name = "the video interface's retrace interrupt";
    // A field's rate is the television standard's the console is set to: 50 a second for PAL, 60000
    // / 1001 for NTSC, MPAL and PAL at 60 Hz, which libogc gives the NTSC timings
    if (VIDEO_GetCurrentTvMode() == VI_PAL) {
        clocks->vblank_num = 50u;
        clocks->vblank_den = 1u;
        clocks->vblank_from =
            "a PAL field: 312.5 lines of 864 samples at 13.5 MHz, 50 a second (ITU-R BT.601)";
    } else {
        clocks->vblank_num = 60000u;
        clocks->vblank_den = 1001u;
        clocks->vblank_from =
            "an NTSC field: 262.5 lines of 858 samples at 13.5 MHz, 60000 / 1001 a second (ITU-R "
            "BT.601)";
    }
    return clocks;
}
