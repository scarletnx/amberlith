// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../n64busref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceN64Bus(void) {
    const N64BusObserved good = {
        .rdram_after_sb_sh = 0xbeefaa04u,
        .dmem_after_sb = 0x56780000u,
        .dmem_mirror_read = 0xd0d0d0d0u,
        .mi_version = N64_MI_VERSION_EXPECTED,
        .mi_mask_all_set = 0x3fu,
        .mi_mask_sp_cleared = 0x3eu,
        .cause_ip2_on_dp = true,
        .mi_intr_after_ack = 0u,
        .cause_ip2_after_ack = false,
        .rom_magic = N64_ROM_MAGIC_Z64,
    };
    char said[160];
    const bool ok = N64JudgeBus(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "n64bus: N64 bus/MI judge accepts lane writes, DMEM latch, MI_MASK and DP ack",
               CHECK_NONE, ok && StartsWith(said, "N64 bus/MI ok:"),
               "good N64 bus gave ok=%d (%s)", (int)ok, said);

    N64BusObserved bad_dmem = good;
    bad_dmem.dmem_after_sb = 0xde78beefu;
    const bool dmem_ref = !N64JudgeBus(&bad_dmem, said, sizeof(said)) &&
                          StartsWith(said, "DMEM whole-word");

    N64BusObserved bad_ver = good;
    bad_ver.mi_version = 0x01010101u;
    const bool ver_ref = !N64JudgeBus(&bad_ver, said, sizeof(said)) &&
                         StartsWith(said, "MI_VERSION");

    N64BusObserved bad_mask = good;
    bad_mask.mi_mask_sp_cleared = 0x3fu;
    const bool mask_ref = !N64JudgeBus(&bad_mask, said, sizeof(said)) &&
                          StartsWith(said, "MI_MASK");

    N64BusObserved bad_dp = good;
    bad_dp.cause_ip2_after_ack = true;
    const bool dp_ref = !N64JudgeBus(&bad_dp, said, sizeof(said)) &&
                        StartsWith(said, "MI DP IRQ");

    N64BusObserved bad_rom = good;
    bad_rom.rom_magic = 0x37804012u;
    const bool rom_ref = !N64JudgeBus(&bad_rom, said, sizeof(said)) &&
                         StartsWith(said, "ROM magic");

    CHECK_TRUE(SUITE, "n64bus: N64 bus/MI judge refuses unlatched DMEM, bad MI_VERSION/MASK, stuck DP or swapped ROM",
               CHECK_NONE, dmem_ref && ver_ref && mask_ref && dp_ref && rom_ref,
               "refusals dmem=%d ver=%d mask=%d dp=%d rom=%d",
               (int)dmem_ref, (int)ver_ref, (int)mask_ref, (int)dp_ref, (int)rom_ref);
}
