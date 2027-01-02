// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_N64BUSREF_H
#define AMBERLITH_N64BUSREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for N64 RDRAM big-endian lane writes, SP DMEM whole-word
// SB/SH latching and 8 KiB mirror, MI_VERSION / MI_MASK bit-pair encoding, DP
// interrupt acknowledge, and big-endian ROM magic.

#define N64_MI_VERSION_EXPECTED 0x02020102u
#define N64_ROM_MAGIC_Z64 0x80371240u

/// Observed N64 bus, SP memory, MI interrupt and cartridge header state.
typedef struct {
    uint32_t rdram_after_sb_sh;
    uint32_t dmem_after_sb;
    uint32_t dmem_mirror_read;
    uint32_t mi_version;
    uint32_t mi_mask_all_set;
    uint32_t mi_mask_sp_cleared;
    bool cause_ip2_on_dp;
    uint32_t mi_intr_after_ack;
    bool cause_ip2_after_ack;
    uint32_t rom_magic;
} N64BusObserved;

/// Judges an N64 bus, SP memory and MI interrupt observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool N64JudgeBus(const N64BusObserved *obs, char *out, size_t out_size);

#endif
