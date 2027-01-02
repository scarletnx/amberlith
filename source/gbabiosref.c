// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gbabiosref.h"

#include <stdio.h>

bool GbaJudgeBios(const GbaBiosObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->div_q != -3 || obs->div_r != 1 || obs->div_abs_q != 3u) {
        snprintf(out, out_size, "Div(7,-2) gave q=%ld r=%ld abs=%lu, expected -3/1/3",
                 (long)obs->div_q, (long)obs->div_r, (unsigned long)obs->div_abs_q);
        return false;
    }
    if (obs->sqrt_1000 != 31u) {
        snprintf(out, out_size, "Sqrt(1000) gave %lu, expected 31",
                 (unsigned long)obs->sqrt_1000);
        return false;
    }
    if (obs->atan2_diag != 0x2000u) {
        snprintf(out, out_size, "ArcTan2(0x100,0x100) gave 0x%04lx, expected 0x2000",
                 (unsigned long)obs->atan2_diag);
        return false;
    }
    if (obs->bios_checksum != GBA_BIOS_CHECKSUM) {
        snprintf(out, out_size, "GetBiosChecksum gave 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->bios_checksum, (unsigned long)GBA_BIOS_CHECKSUM);
        return false;
    }
    if (obs->bitunpack_word != 0x20200202u) {
        snprintf(out, out_size, "BitUnPack gave 0x%08lx, expected 0x20200202",
                 (unsigned long)obs->bitunpack_word);
        return false;
    }
    if (obs->diff8_word != 0x04030201u) {
        snprintf(out, out_size, "Diff8bitUnFilterWram gave 0x%08lx, expected 0x04030201",
                 (unsigned long)obs->diff8_word);
        return false;
    }
    if (obs->cpufast_8th_word != 0xcafef00du) {
        snprintf(out, out_size, "CpuFastSet 8th fill word was 0x%08lx, expected 0xCAFEF00D",
                 (unsigned long)obs->cpufast_8th_word);
        return false;
    }
    if (obs->midi_octave_down != 0x8000u) {
        snprintf(out, out_size, "MidiKey2Freq octave down gave 0x%lx, expected 0x8000",
                 (unsigned long)obs->midi_octave_down);
        return false;
    }
    snprintf(out, out_size, "GBA BIOS ok: crc=0x%08lx div=-3/1 sqrt=31 midi=0x8000",
             (unsigned long)obs->bios_checksum);
    return true;
}
