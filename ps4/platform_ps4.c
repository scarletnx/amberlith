// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The PS4's side of platform.h (docs/Frontends.md, docs/PS4.md): its log is the program's standard
// output, which the system's kernel log, a loader's console and an emulator print; sockets are
// libkernel's own BSD calls, which need nothing brought up; the time sources are the C library's
// clocks (OpenOrbis's musl over libkernel), the processor's time-stamp counter and libkernel's
// process time, not yet counted against the display's vertical blanks; no drawing surface, since
// its steps run no draw suite.

#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "clocks.h"
#include "platform.h"

// libkernel's, as OpenOrbis's orbis/libkernel.h declares them
uint64_t sceKernelReadTsc(void);
uint64_t sceKernelGetTscFrequency(void);
uint64_t sceKernelGetProcessTime(void);
uint64_t sceKernelGetProcessTimeCounter(void);
uint64_t sceKernelGetProcessTimeCounterFrequency(void);

void PlatformLog(const char *line, size_t length) {
    // A short write is not tried again: what was left out shows in the report file.
    (void)write(STDOUT_FILENO, line, length);
    (void)write(STDOUT_FILENO, "\n", 1u);
}

// Standard output, but nothing on the console reads it back: the system's log takes it.
bool PlatformLogIsStandardOutput(void) {
    return false;
}

// Nothing here fails to come up: the sockets need nothing and the clocks are always listed
const char *PlatformError(void) {
    return "";
}

// libkernel's socket, bind, connect and the rest are the kernel's own calls: nothing to bring up,
// as on Android and the host
bool PlatformSocketsOpen(void) {
    return true;
}

void PlatformSocketsClose(void) {}

size_t PlatformNetworkOff(char *out, size_t out_size) {
    if (out != nullptr && out_size > 0u) {
        out[0] = '\0';
    }
    return 0;
}

// ---- the clocks family's sources (docs/families/Clocks.md) ----

static PlatformClockRead ReadTsc(uint64_t *count, [[maybe_unused]] char *why,
                                 [[maybe_unused]] size_t why_size) {
    *count = sceKernelReadTsc();
    return PLATFORM_CLOCK_READ;
}

static bool ReportedTsc(uint64_t *hz) {
    *hz = sceKernelGetTscFrequency();
    return *hz != 0u;
}

static PlatformClockRead ReadProcessTimeCounter(uint64_t *count, [[maybe_unused]] char *why,
                                                [[maybe_unused]] size_t why_size) {
    *count = sceKernelGetProcessTimeCounter();
    return PLATFORM_CLOCK_READ;
}

static bool ReportedProcessTimeCounter(uint64_t *hz) {
    *hz = sceKernelGetProcessTimeCounterFrequency();
    return *hz != 0u;
}

static PlatformClockRead ReadProcessTime(uint64_t *count, [[maybe_unused]] char *why,
                                         [[maybe_unused]] size_t why_size) {
    *count = sceKernelGetProcessTime();
    return PLATFORM_CLOCK_READ;
}

// The monotonic clock first: the one counter here whose rate a public document gives, which the
// others and the sleeps are timed with. The others' rates no public document read here gives: the
// family counts them, and says they are unreferenced.
static const PlatformClock PS4_CLOCKS[] = {
    { "clock_gettime(CLOCK_MONOTONIC)", PLATFORM_CLOCK_COUNTER, 64u, 1000000000u, 1u,
      "POSIX: clock_gettime counts nanoseconds", 0u, nullptr, ClocksReadMonotonic, nullptr,
      nullptr },
    { "clock_gettime(CLOCK_REALTIME)", PLATFORM_CLOCK_COUNTER, 64u, 1000000000u, 1u,
      "POSIX: clock_gettime counts nanoseconds", 0u, nullptr, ClocksReadRealtime, nullptr,
      nullptr },
    { "time()", PLATFORM_CLOCK_DATE, 64u, 1u, 1u, "POSIX: time counts seconds since 1970", 1u,
      "POSIX: time counts whole seconds", ClocksReadTime, nullptr, nullptr },
    { "sceKernelReadTsc", PLATFORM_CLOCK_COUNTER, 64u, 0u, 1u, nullptr, 0u, nullptr, ReadTsc,
      ReportedTsc, "sceKernelGetTscFrequency" },
    { "sceKernelGetProcessTimeCounter", PLATFORM_CLOCK_COUNTER, 64u, 0u, 1u, nullptr, 0u, nullptr,
      ReadProcessTimeCounter, ReportedProcessTimeCounter,
      "sceKernelGetProcessTimeCounterFrequency" },
    { "sceKernelGetProcessTime", PLATFORM_CLOCK_COUNTER, 64u, 0u, 1u, nullptr, 0u, nullptr,
      ReadProcessTime, nullptr, nullptr },
};

static const PlatformClocks PS4 = {
    .sources = PS4_CLOCKS,
    .count = sizeof(PS4_CLOCKS) / sizeof(PS4_CLOCKS[0]),
};

const PlatformClocks *PlatformClocksOf(void) {
    return &PS4;
}
