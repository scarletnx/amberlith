// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "n64busref.h"

#include <stdio.h>

bool N64JudgeBus(const N64BusObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->rdram_after_sb_sh != 0xbeefaa04u) {
        snprintf(out, out_size, "RDRAM lane write gave 0x%08lx, expected 0xBEEFAA04",
                 (unsigned long)obs->rdram_after_sb_sh);
        return false;
    }
    if (obs->dmem_after_sb != 0x56780000u) {
        snprintf(out, out_size, "DMEM whole-word SB latch gave 0x%08lx, expected 0x56780000",
                 (unsigned long)obs->dmem_after_sb);
        return false;
    }
    if (obs->dmem_mirror_read != 0xd0d0d0d0u) {
        snprintf(out, out_size, "DMEM 8 KiB mirror gave 0x%08lx, expected 0xD0D0D0D0",
                 (unsigned long)obs->dmem_mirror_read);
        return false;
    }
    if (obs->mi_version != N64_MI_VERSION_EXPECTED) {
        snprintf(out, out_size, "MI_VERSION was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->mi_version, (unsigned long)N64_MI_VERSION_EXPECTED);
        return false;
    }
    if (obs->mi_mask_all_set != 0x3fu || obs->mi_mask_sp_cleared != 0x3eu) {
        snprintf(out, out_size, "MI_MASK bit-pair decode wrong: all=0x%lx clr_sp=0x%lx",
                 (unsigned long)obs->mi_mask_all_set,
                 (unsigned long)obs->mi_mask_sp_cleared);
        return false;
    }
    if (!obs->cause_ip2_on_dp || obs->mi_intr_after_ack != 0u || obs->cause_ip2_after_ack) {
        snprintf(out, out_size, "MI DP IRQ wrong: ip2=%d intr_ack=0x%lx ip2_ack=%d",
                 (int)obs->cause_ip2_on_dp, (unsigned long)obs->mi_intr_after_ack,
                 (int)obs->cause_ip2_after_ack);
        return false;
    }
    if (obs->rom_magic != N64_ROM_MAGIC_Z64) {
        snprintf(out, out_size, "ROM magic was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->rom_magic, (unsigned long)N64_ROM_MAGIC_Z64);
        return false;
    }
    snprintf(out, out_size, "N64 bus/MI ok: MI_VER=0x%08lx mask=0x3F/0x3E DP_ack=1",
             (unsigned long)obs->mi_version);
    return true;
}
