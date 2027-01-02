// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../gbabiosref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceGbaBios(void) {
    const GbaBiosObserved good = {
        .div_q = -3,
        .div_r = 1,
        .div_abs_q = 3u,
        .sqrt_1000 = 31u,
        .atan2_diag = 0x2000u,
        .bios_checksum = GBA_BIOS_CHECKSUM,
        .bitunpack_word = 0x20200202u,
        .diff8_word = 0x04030201u,
        .cpufast_8th_word = 0xcafef00du,
        .midi_octave_down = 0x8000u,
    };
    char said[160];
    const bool ok = GbaJudgeBios(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "gbabios: GBA BIOS judge accepts Div, Sqrt, ArcTan2, checksum, BitUnPack and MidiKey2Freq",
               CHECK_NONE, ok && StartsWith(said, "GBA BIOS ok:"),
               "good GBA BIOS gave ok=%d (%s)", (int)ok, said);

    GbaBiosObserved bad_div = good;
    bad_div.div_r = -1;
    const bool div_ref = !GbaJudgeBios(&bad_div, said, sizeof(said)) &&
                         StartsWith(said, "Div(7,-2)");

    GbaBiosObserved bad_crc = good;
    bad_crc.bios_checksum = 0x00000000u;
    const bool crc_ref = !GbaJudgeBios(&bad_crc, said, sizeof(said)) &&
                         StartsWith(said, "GetBiosChecksum");

    GbaBiosObserved bad_unpack = good;
    bad_unpack.bitunpack_word = 0x10100101u;
    const bool unpack_ref = !GbaJudgeBios(&bad_unpack, said, sizeof(said)) &&
                            StartsWith(said, "BitUnPack");

    GbaBiosObserved bad_fast = good;
    bad_fast.cpufast_8th_word = 0u;
    const bool fast_ref = !GbaJudgeBios(&bad_fast, said, sizeof(said)) &&
                          StartsWith(said, "CpuFastSet");

    GbaBiosObserved bad_midi = good;
    bad_midi.midi_octave_down = 0x10000u;
    const bool midi_ref = !GbaJudgeBios(&bad_midi, said, sizeof(said)) &&
                          StartsWith(said, "MidiKey2Freq");

    CHECK_TRUE(SUITE, "gbabios: GBA BIOS judge refuses wrong Div, checksum, BitUnPack, CpuFastSet or MidiKey2Freq",
               CHECK_NONE, div_ref && crc_ref && unpack_ref && fast_ref && midi_ref,
               "refusals div=%d crc=%d unpack=%d fast=%d midi=%d",
               (int)div_ref, (int)crc_ref, (int)unpack_ref, (int)fast_ref, (int)midi_ref);
}
