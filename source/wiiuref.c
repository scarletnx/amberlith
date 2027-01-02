// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wiiuref.h"

#include <stdio.h>

bool WiiUJudgeHardware(const WiiUHardwareObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->active_core != 1u || obs->pir[0] != 0u || obs->pir[1] != 1u ||
        obs->pir[2] != 2u || obs->upir2 != 2u) {
        snprintf(out, out_size, "Espresso core IDs invalid: active=%lu pir=(%lu,%lu,%lu) upir2=%lu",
                 (unsigned long)obs->active_core, (unsigned long)obs->pir[0],
                 (unsigned long)obs->pir[1], (unsigned long)obs->pir[2],
                 (unsigned long)obs->upir2);
        return false;
    }
    if (obs->core1_hid2 != WIIU_ESPRESSO_HID2) {
        snprintf(out, out_size, "Core 1 HID2 was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->core1_hid2, (unsigned long)WIIU_ESPRESSO_HID2);
        return false;
    }
    if (obs->mem1_phys_mirror != obs->mem1_written) {
        snprintf(out, out_size, "MEM1 mirror read 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->mem1_phys_mirror, (unsigned long)obs->mem1_written);
        return false;
    }
    if (obs->mem0_virt_mirror != obs->mem0_written) {
        snprintf(out, out_size, "MEM0 mirror read 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->mem0_virt_mirror, (unsigned long)obs->mem0_written);
        return false;
    }
    if (obs->lc_high_mirror != obs->lc_written) {
        snprintf(out, out_size, "Locked Cache mirror read 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->lc_high_mirror, (unsigned long)obs->lc_written);
        return false;
    }
    if (obs->hw_version != WIIU_LATTE_HW_VERSION) {
        snprintf(out, out_size, "HW_VERSION was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->hw_version, (unsigned long)WIIU_LATTE_HW_VERSION);
        return false;
    }
    snprintf(out, out_size, "Wii U Espresso/Latte ok: cores=0/1/2 HID2=0x%08lx HW_VER=0x%08lx",
             (unsigned long)obs->core1_hid2, (unsigned long)obs->hw_version);
    return true;
}
