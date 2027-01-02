// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_MDBUSREF_H
#define AMBERLITH_MDBUSREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for Sega Mega Drive 68000 work RAM mirror, Z80 BUSREQ
// and word-read byte duplication, TMSS, SRAM write-protect, 6-button pad TH
// state machine, and YM2612 Timer A overflow timing.

#define MD_TMSS_SEGA 0x53454741u

/// Observed Mega Drive bus, Z80 window, SRAM, 6-button pad and YM2612 timer state.
typedef struct {
    uint16_t ram_mirror_read;
    uint16_t z80_busreq_idle_bit;
    uint16_t z80_busreq_granted_bit;
    uint16_t z80_word_dup_read;
    uint32_t tmss_value;
    uint8_t sram_after_wp_write;
    uint8_t version_us;
    uint8_t pad_phase5_lo;
    uint8_t pad_phase6_7bit;
    uint8_t ym_status_before_ovf;
    uint8_t ym_status_at_ovf;
} MdBusObserved;

/// Judges a Mega Drive bus, I/O and YM2612 observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool MdJudgeBus(const MdBusObserved *obs, char *out, size_t out_size);

#endif
