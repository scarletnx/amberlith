// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The GameCube's frontend (docs/Frontends.md, docs/GameCube.md), in the PS1's shape: no file
// system for the runner's journal and crash list, so the run is the report alone, with its mode
// compiled in: the judge's selfcheck, the references of the suites it runs, then the libc and
// system suites, the clocks family, the Gekko's own instructions (gccpu), its operating
// environment (gcoea), the console's interfaces (gchw) and its graphics processor (gcgx), each line
// on the expansion interface's UART and a USB Gecko (platform_gc.c). The screen names each step as
// it starts; the program stays on the last screen once the report is closed. The run is on a
// thread with a stack of its own: libogc's main thread has 64 KiB, and the judge's checks keep more
// in one frame.

#include <gccore.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include "gccpu/gccpu.h"
#include "gcgx/gcgx.h"
#include "gchw/gchw.h"
#include "gcoea/gcoea.h"
#include "mode.h"
#include "platform.h"
#include "report.h"
#include "tests/tests.h"

// The words of the mode file it has none of: a quick run of the libc and clocks families, of the
// processor's, which holds the Gekko's suites, of the kernel's, which holds the interfaces', and of
// the graphics family's, which holds GX's
static const char GC_MODE[] = "quick libc clocks cpu kernel graphics";

typedef struct {
    const char *name;
    void (*run)(void);
} GcStep;

// The references of the suites the GameCube runs: the libc family's and the clocks'
static void RunReferenceSteps(void) {
    RunReferenceLibc();
    RunReferenceClocks();
}

// The judge's selfcheck first, then those references, then the suites. The judge's support step
// writes files the GameCube has nowhere to keep, and the socket suite asks for a network it has not.
static const GcStep GC_STEPS[] = {
    { "selfcheck", RunSelfcheck },
    { "reference", RunReferenceSteps },
    { "libc", RunLibc },
    { "system", RunSystem },
    { "clocks", RunClocks },
    { "gccpu", RunGcCpu },
    { "gcoea", RunGcOea },
    { "gchw", RunGcHw },
    { "gcgx", RunGcGx },
};

#define GC_ENGINE_STACK (1024u * 1024u)

static void *Run([[maybe_unused]] void *unused) {
    // No file system: the report says so in a note and goes on, every line on the log
    ReportOpen("/amberlith/report.jsonl");
    ReportNote("Amberlith %s (%s) starting", AMBERLITH_VERSION, AMBERLITH_BUILD);
    const RunMode mode = ModeFromText(GC_MODE);
    char described[REPORT_NOTE_MAX + 1];
    ModeDescribe(described, sizeof(described), &mode,
                 (uint32_t)(MODE_FAMILY_LIBC | MODE_FAMILY_CLOCKS | MODE_FAMILY_CPU |
                            MODE_FAMILY_KERNEL | MODE_FAMILY_GRAPHICS));
    ReportNote("%s", described);
    for (size_t i = 0; i < sizeof(GC_STEPS) / sizeof(GC_STEPS[0]); ++i) {
        printf("%2u %s\n", (unsigned)(i + 1u), GC_STEPS[i].name);
        GC_STEPS[i].run();
    }
    ReportSummary();
    ReportClose();
    char done[160];
    const int length =
        snprintf(done, sizeof(done), "AMBERLITH DONE passed=%zu failed=%zu skipped=%zu crashed=%zu",
                 ReportPassed(), ReportFailed(), ReportSkipped(), ReportCrashed());
    PlatformLog(done, (size_t)length);
    printf("%zu passed, %zu failed\n", ReportPassed(), ReportFailed());
    return nullptr;
}

int main(void) {
    // The video interface in the console's own mode, its frame buffer the console's text
    VIDEO_Init();
    GXRModeObj *const screen = VIDEO_GetPreferredMode(nullptr);
    void *const frame = MEM_K0_TO_K1(SYS_AllocateFramebuffer(screen));
    console_init(frame, 20, 20, screen->fbWidth, screen->xfbHeight, screen->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_Configure(screen);
    VIDEO_SetNextFramebuffer(frame);
    VIDEO_SetBlack(false);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if ((screen->viTVMode & VI_NON_INTERLACE) != 0u) {
        VIDEO_WaitVSync();
    }
    // The version and the commit first, as the other frontends show them: the build's name, in the
    // note after, is the tag alone on a tagged commit
    char hello[96];
    const int said =
        snprintf(hello, sizeof(hello), "Amberlith %s (%s)", AMBERLITH_VERSION, AMBERLITH_HASH);
    PlatformLog(hello, (size_t)said);
    printf("%s\n", hello);
    pthread_attr_t attributes;
    pthread_t thread;
    int made = pthread_attr_init(&attributes);
    if (made == 0) {
        made = pthread_attr_setstacksize(&attributes, GC_ENGINE_STACK);
    }
    if (made == 0) {
        made = pthread_create(&thread, &attributes, Run, nullptr);
    }
    if (made != 0) {
        char refused[96];
        const int length = snprintf(refused, sizeof(refused),
                                    "amberlith: no thread with a %u-byte stack for the run (%d)",
                                    GC_ENGINE_STACK, made);
        PlatformLog(refused, (size_t)length);
        printf("%s\n", refused);
    } else {
        pthread_join(thread, nullptr);
    }
    while (true) {
        VIDEO_WaitVSync();
    }
}
