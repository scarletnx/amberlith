// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_GBABIOSREF_H
#define AMBERLITH_GBABIOSREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for GBA HLE BIOS immediate calls (GBATEK "GBA BIOS
// Functions"): Div, Sqrt, ArcTan2, GetBiosChecksum, BitUnPack,
// Diff8bitUnFilterWram, CpuFastSet fill rounding, and MidiKey2Freq.

#define GBA_BIOS_CHECKSUM 0xbaae187fu

/// Observed GBA BIOS SWI call outputs on hand-worked inputs.
typedef struct {
    int32_t div_q;
    int32_t div_r;
    uint32_t div_abs_q;
    uint32_t sqrt_1000;
    uint32_t atan2_diag;
    uint32_t bios_checksum;
    uint32_t bitunpack_word;
    uint32_t diff8_word;
    uint32_t cpufast_8th_word;
    uint32_t midi_octave_down;
} GbaBiosObserved;

/// Judges a GBA BIOS SWI observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool GbaJudgeBios(const GbaBiosObserved *obs, char *out, size_t out_size);

#endif
