// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../wiiuref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceWiiU(void) {
    const WiiUHardwareObserved good = {
        .active_core = 1u,
        .pir = { 0u, 1u, 2u },
        .upir2 = 2u,
        .core1_hid2 = WIIU_ESPRESSO_HID2,
        .mem1_written = 0xdeadcafeu,
        .mem1_phys_mirror = 0xdeadcafeu,
        .mem0_written = 0x11223344u,
        .mem0_virt_mirror = 0x11223344u,
        .lc_written = 0x55667788u,
        .lc_high_mirror = 0x55667788u,
        .hw_version = WIIU_LATTE_HW_VERSION,
    };
    char said[160];
    const bool ok = WiiUJudgeHardware(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "wiiu: Espresso/Latte judge accepts tri-core PIR, mirrors and HW_VERSION",
               CHECK_NONE, ok && StartsWith(said, "Wii U Espresso/Latte ok:"),
               "good Wii U observation gave ok=%d (%s)", (int)ok, said);

    WiiUHardwareObserved bad_pir = good;
    bad_pir.pir[2] = 0u;
    const bool pir_ref = !WiiUJudgeHardware(&bad_pir, said, sizeof(said)) &&
                         StartsWith(said, "Espresso core IDs");

    WiiUHardwareObserved bad_hid2 = good;
    bad_hid2.core1_hid2 = 0u;
    const bool hid2_ref = !WiiUJudgeHardware(&bad_hid2, said, sizeof(said)) &&
                          StartsWith(said, "Core 1 HID2");

    WiiUHardwareObserved bad_mem1 = good;
    bad_mem1.mem1_phys_mirror = 0xdeadbeefu;
    const bool mem1_ref = !WiiUJudgeHardware(&bad_mem1, said, sizeof(said)) &&
                          StartsWith(said, "MEM1 mirror");

    WiiUHardwareObserved bad_lc = good;
    bad_lc.lc_high_mirror = 0u;
    const bool lc_ref = !WiiUJudgeHardware(&bad_lc, said, sizeof(said)) &&
                        StartsWith(said, "Locked Cache mirror");

    WiiUHardwareObserved bad_ver = good;
    bad_ver.hw_version = 0x00000010u;
    const bool ver_ref = !WiiUJudgeHardware(&bad_ver, said, sizeof(said)) &&
                         StartsWith(said, "HW_VERSION");

    CHECK_TRUE(SUITE, "wiiu: Espresso/Latte judge refuses bad PIR, HID2, mirrors or HW_VERSION",
               CHECK_NONE, pir_ref && hid2_ref && mem1_ref && lc_ref && ver_ref,
               "refusals pir=%d hid2=%d mem1=%d lc=%d ver=%d",
               (int)pir_ref, (int)hid2_ref, (int)mem1_ref, (int)lc_ref, (int)ver_ref);
}
