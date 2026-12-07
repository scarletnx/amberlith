// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mega Drive frontend for Amberlith: runs the MD hardware suites (md_cpu,
// md_vdp, md_z80, md_sound, md_io), writes JSONL verdicts and AMBERLITH DONE
// into the AMBRLOG1 32 KiB SRAM ring buffer, and sets the VDP backdrop
// colour (green on all pass, red on any failure).

#include <stdint.h>

#include "md_io.h"

int main(void) {
    MdLogLine("{\"type\":\"note\",\"message\":\"Amberlith MD (" AMBERLITH_VERSION " " AMBERLITH_HASH ") starting\"}");

    RunMdCpu();
    RunMdVdp();
    RunMdZ80();
    RunMdSound();
    RunMdIo();

    MdReportSummary();

    /* Visual pass/fail indicator: green (0x00E0) if 0 failures, red (0x000E) otherwise */
    VdpReg(0, 0x04u);
    VdpReg(1, 0x64u);   /* display on, V-int on, mode 5 */
    VdpReg(7, 0x00u);   /* backdrop colour 0 */
    VdpReg(12, 0x81u);  /* H40 */
    VdpReg(15, 2u);
    VdpCmd(3u, 0x0000u);
    VDP_DATA = (MdFailed() == 0u) ? 0x00E0u : 0x000Eu;

    __asm__ volatile("move.w #0x2000, %sr");
    for (;;) {
        __asm__ volatile("stop #0x2000");
    }
    return 0;
}
