// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../mdbusref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceMdBus(void) {
    const MdBusObserved good = {
        .ram_mirror_read = 0xcafeu,
        .z80_busreq_idle_bit = 1u,
        .z80_busreq_granted_bit = 0u,
        .z80_word_dup_read = 0x7777u,
        .tmss_value = MD_TMSS_SEGA,
        .sram_after_wp_write = 0x3cu,
        .version_us = 0xa0u,
        .pad_phase5_lo = 0x0u,
        .pad_phase6_7bit = 0x6au,
        .ym_status_before_ovf = 0u,
        .ym_status_at_ovf = 1u,
    };
    char said[160];
    const bool ok = MdJudgeBus(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "mdbus: Mega Drive judge accepts RAM mirror, Z80 BUSREQ, SRAM WP, 6-btn pad and YM2612",
               CHECK_NONE, ok && StartsWith(said, "Mega Drive bus/IO ok:"),
               "good Mega Drive bus gave ok=%d (%s)", (int)ok, said);

    MdBusObserved bad_z80 = good;
    bad_z80.z80_busreq_granted_bit = 1u;
    const bool z80_ref = !MdJudgeBus(&bad_z80, said, sizeof(said)) &&
                         StartsWith(said, "Z80 bus/window");

    MdBusObserved bad_wp = good;
    bad_wp.sram_after_wp_write = 0x99u;
    const bool wp_ref = !MdJudgeBus(&bad_wp, said, sizeof(said)) &&
                        StartsWith(said, "SRAM write-protect");

    MdBusObserved bad_pad = good;
    bad_pad.pad_phase5_lo = 0x0fu;
    const bool pad_ref = !MdJudgeBus(&bad_pad, said, sizeof(said)) &&
                         StartsWith(said, "I/O or 6-button pad");

    MdBusObserved bad_ym = good;
    bad_ym.ym_status_before_ovf = 1u;
    const bool ym_ref = !MdJudgeBus(&bad_ym, said, sizeof(said)) &&
                        StartsWith(said, "YM2612 Timer A");

    CHECK_TRUE(SUITE, "mdbus: Mega Drive judge refuses bad Z80 BUSREQ, SRAM WP bypass, pad phase or YM2612 timing",
               CHECK_NONE, z80_ref && wp_ref && pad_ref && ym_ref,
               "refusals z80=%d wp=%d pad=%d ym=%d",
               (int)z80_ref, (int)wp_ref, (int)pad_ref, (int)ym_ref);
}
