// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mdbusref.h"

#include <stdio.h>

bool MdJudgeBus(const MdBusObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->ram_mirror_read != 0xcafeu) {
        snprintf(out, out_size, "68k RAM mirror E00000 read 0x%04x, expected 0xCAFE",
                 (unsigned)obs->ram_mirror_read);
        return false;
    }
    if (obs->z80_busreq_idle_bit != 1u || obs->z80_busreq_granted_bit != 0u ||
        obs->z80_word_dup_read != 0x7777u) {
        snprintf(out, out_size, "Z80 bus/window wrong: idle=%u grant=%u dup=0x%04x",
                 (unsigned)obs->z80_busreq_idle_bit, (unsigned)obs->z80_busreq_granted_bit,
                 (unsigned)obs->z80_word_dup_read);
        return false;
    }
    if (obs->tmss_value != MD_TMSS_SEGA) {
        snprintf(out, out_size, "TMSS was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->tmss_value, (unsigned long)MD_TMSS_SEGA);
        return false;
    }
    if (obs->sram_after_wp_write != 0x3cu) {
        snprintf(out, out_size, "SRAM write-protect failed: read 0x%02x, expected 0x3C",
                 (unsigned)obs->sram_after_wp_write);
        return false;
    }
    if (obs->version_us != 0xa0u || obs->pad_phase5_lo != 0u ||
        obs->pad_phase6_7bit != 0x6au) {
        snprintf(out, out_size, "I/O or 6-button pad wrong: ver=0x%02x p5=0x%x p6=0x%02x",
                 (unsigned)obs->version_us, (unsigned)obs->pad_phase5_lo,
                 (unsigned)obs->pad_phase6_7bit);
        return false;
    }
    if (obs->ym_status_before_ovf != 0u || obs->ym_status_at_ovf != 1u) {
        snprintf(out, out_size, "YM2612 Timer A overflow wrong: pre=%u at=%u",
                 (unsigned)obs->ym_status_before_ovf, (unsigned)obs->ym_status_at_ovf);
        return false;
    }
    snprintf(out, out_size, "Mega Drive bus/IO ok: TMSS=SEGA pad6=0x6A ymA=4032clk");
    return true;
}
