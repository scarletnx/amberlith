// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The PS1's frontend (docs/Frontends.md, docs/PS1.md), in the GBA's shape: no files for the
// runner's journal and crash list, so the run is the report alone, with its mode compiled in: the
// judge's selfcheck, the references of the libc and clocks families, then the libc suite, the
// clocks family over the root counters, ps1-tests, the BIOS's Kanji font, the CD-ROM controller, the
// CPU's cost of an instruction and the memory card's files, each line on the BIOS's TTY
// (platform_ps1.c). Its 2 MiB hold neither the judge's support step nor the other families'
// references, and it has no threads or clock for the system suite.

#include <stdio.h>

#include "mode.h"
#include "platform.h"
#include "ps1bios/ps1bios.h"
#include "ps1card/ps1card.h"
#include "ps1cd/ps1cd.h"
#include "ps1cycles/ps1cycles.h"
#include "ps1tests/ps1tests.h"
#include "report.h"
#include "tests/tests.h"

// The words of the mode file it has none of: a quick run of the libc and clocks families, of the
// console's own suite, which the cpu family holds, of the BIOS's font, the kernel family's, and of
// the CD-ROM controller and the memory card's files, the fs family's
static const char PS1_MODE[] = "quick libc clocks cpu kernel fs";

typedef struct {
    const char *name;
    void (*run)(void);
} Ps1Step;

// The references of the suites the PS1 runs, the libc and clocks families' and ps1-tests'
static void RunReferenceSteps(void) {
    RunReferenceLibc();
    RunReferenceClocks();
    RunReferenceAutotests();
    RunReferencePs1Dma();
}

// A console's own suite, ps1-tests, its ported programs (docs/Autotests.md, "The port")
static void RunPs1Tests(void) {
    PtRun(PT_PROGRAMS, PT_PROGRAM_COUNT);
}

static const Ps1Step PS1_STEPS[] = {
    { "selfcheck", RunSelfcheck },
    { "reference", RunReferenceSteps },
    { "libc", RunLibc },
    { "clocks", RunClocks },
    { "ps1tests", RunPs1Tests },
    { "ps1bios", RunPs1Bios },
    { "ps1cd", RunPs1Cd },
    { "ps1cycles", RunPs1Cycles },
    { "ps1card", RunPs1Card },
};

int main(void) {
    // The version and the commit first, as the other frontends show them on their screens: the
    // build's name, in the note after, is the tag alone on a tagged commit
    char hello[96];
    const int said =
        snprintf(hello, sizeof(hello), "Amberlith %s (%s)", AMBERLITH_VERSION, AMBERLITH_HASH);
    PlatformLog(hello, (size_t)said);
    // No file system: the report says so in a note and goes on, every line on the TTY
    ReportOpen("/amberlith/report.jsonl");
    ReportNote("Amberlith %s (%s) starting", AMBERLITH_VERSION, AMBERLITH_BUILD);
    const RunMode mode = ModeFromText(PS1_MODE);
    char described[REPORT_NOTE_MAX + 1];
    ModeDescribe(described, sizeof(described), &mode,
                 (uint32_t)(MODE_FAMILY_LIBC | MODE_FAMILY_CLOCKS | MODE_FAMILY_CPU | MODE_FAMILY_KERNEL |
                            MODE_FAMILY_FS));
    ReportNote("%s", described);
    for (size_t i = 0; i < sizeof(PS1_STEPS) / sizeof(PS1_STEPS[0]); ++i) {
        PS1_STEPS[i].run();
    }
    ReportSummary();
    ReportClose();
    char done[160];
    const int length =
        snprintf(done, sizeof(done), "AMBERLITH DONE passed=%zu failed=%zu skipped=%zu crashed=%zu",
                 ReportPassed(), ReportFailed(), ReportSkipped(), ReportCrashed());
    PlatformLog(done, (size_t)length);
    return ReportFailed() == 0u ? 0 : 1;
}
