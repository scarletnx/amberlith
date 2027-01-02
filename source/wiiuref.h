// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_WIIUREF_H
#define AMBERLITH_WIIUREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for Wii U Espresso tri-core IDs, MEM1/MEM0/Locked-Cache
// address mirrors, and Latte/Hollywood HW_VERSION register semantics.

/// Expected Espresso HID2 power-on value (paired singles and write-gather enabled).
#define WIIU_ESPRESSO_HID2 0xe0000000u

/// Expected Latte/Hollywood HW_VERSION register value at 0x0D800214.
#define WIIU_LATTE_HW_VERSION 0x00000021u

/// Observed Wii U Espresso/Latte hardware state.
typedef struct {
    uint32_t active_core;
    uint32_t pir[3];
    uint32_t upir2;
    uint32_t core1_hid2;
    uint32_t mem1_written;
    uint32_t mem1_phys_mirror;
    uint32_t mem0_written;
    uint32_t mem0_virt_mirror;
    uint32_t lc_written;
    uint32_t lc_high_mirror;
    uint32_t hw_version;
} WiiUHardwareObserved;

/// Judges a Wii U Espresso/Latte hardware observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool WiiUJudgeHardware(const WiiUHardwareObserved *obs, char *out, size_t out_size);

#endif
