// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast frontend for Amberlith (docs/Frontends.md, docs/Dreamcast.md):
// runs the seven SH-4 / Dreamcast hardware suites (dc_cpu, dc_fpu, dc_mmu,
// dc_pvr, dc_aica, dc_maple, dc_gdrom), emits JSONL verdicts and AMBERLITH DONE
// over SCIF and into the AMBRLOG1 64 KiB uncached RAM ring buffer at 0xACFF0000,
// and sets the PowerVR2 border colour (green on zero failures, red otherwise).

#include <stdint.h>

#include "dc_io.h"

typedef struct {
    const char *name;
    void (*run)(void);
} DcStep;

static const DcStep DC_STEPS[] = {
    { "dc_cpu", RunDcCpu },
    { "dc_fpu", RunDcFpu },
    { "dc_mmu", RunDcMmu },
    { "dc_pvr", RunDcPvr },
    { "dc_aica", RunDcAica },
    { "dc_maple", RunDcMaple },
    { "dc_gdrom", RunDcGdrom },
};

int main(void) {
    DcLogLine("Amberlith " AMBERLITH_VERSION " (" AMBERLITH_HASH ")");
    DcNote("Amberlith " AMBERLITH_VERSION " (" AMBERLITH_BUILD ") starting");
    DcNote("target: dreamcast sh4 (SCIF 57600 8N1 + AMBRLOG1 RAM ring at 0xACFF0000)");

    for (size_t i = 0; i < sizeof(DC_STEPS) / sizeof(DC_STEPS[0]); ++i) {
        DC_STEPS[i].run();
    }

    DcReportSummary();

    // Visual status indicator via PowerVR2 border colour: green on all pass, red on any failure.
    PVR_VO_BORDER_COL = (DcFailed() == 0u) ? 0x0000C800u : 0x00C80000u;

    return DcFailed() == 0u ? 0 : 1;
}
