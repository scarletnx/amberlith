// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dmatimerref.h"

#include <stdio.h>

uint32_t ApbDmaAdvanceAddr(uint32_t addr, uint32_t bytes, uint8_t wrap, bool hold) {
    if (hold) {
        return addr;
    }
    if (wrap == 0u || wrap > 7u) {
        return addr + bytes;
    }
    const uint32_t win = 1u << (wrap + 6u);
    const uint32_t mask = win - 1u;
    const uint32_t base = addr & ~mask;
    return base | ((addr + bytes) & mask);
}

uint32_t ApbDmaSwap32(uint32_t word, bool ahb_swap, bool apb_swap) {
    if (ahb_swap == apb_swap) {
        return word;
    }
    return ((word & 0x000000FFu) << 24) |
           ((word & 0x0000FF00u) << 8) |
           ((word & 0x00FF0000u) >> 8) |
           ((word & 0xFF000000u) >> 24);
}

uint32_t IsaDmaAddr(uint8_t page, uint16_t addr, bool word_channel) {
    if (!word_channel) {
        return ((uint32_t)page << 16) | (uint32_t)addr;
    }
    return ((uint32_t)(page & 0xFEu) << 16) | ((uint32_t)addr << 1);
}

uint32_t IsaDmaAdvanceAddr(uint8_t page, uint16_t addr, uint16_t steps, bool word_channel) {
    const uint16_t next = (uint16_t)(addr + steps);
    return IsaDmaAddr(page, next, word_channel);
}

uint64_t HpetWrapDelta32(uint64_t counter, uint32_t comparator) {
    const uint32_t lo = (uint32_t)(counter & 0xFFFFFFFFu);
    return (uint64_t)((uint32_t)(comparator - lo));
}

uint16_t PitBcdDecrement(uint16_t bcd, uint32_t ticks) {
    uint32_t dec = ((uint32_t)((bcd >> 12) & 0xFu) * 1000u) +
                   ((uint32_t)((bcd >> 8) & 0xFu) * 100u) +
                   ((uint32_t)((bcd >> 4) & 0xFu) * 10u) +
                   (uint32_t)(bcd & 0xFu);
    dec = (dec + 10000u - (ticks % 10000u)) % 10000u;
    return (uint16_t)(((dec / 1000u) << 12) |
                      (((dec / 100u) % 10u) << 8) |
                      (((dec / 10u) % 10u) << 4) |
                      (dec % 10u));
}

bool HpetJudge(const HpetObserved *obs, char *out, size_t out_size) {
    if (obs->cfg_after_32bit != 0x13Cu || obs->cmp_lo_initial != 1000000u ||
        obs->cmp_hi_32bit != 0u) {
        snprintf(out, out_size, "HPET 32-bit setup cfg=0x%x lo=%u hi=0x%x",
                 (unsigned)obs->cfg_after_32bit, (unsigned)obs->cmp_lo_initial, (unsigned)obs->cmp_hi_32bit);
        return false;
    }
    if (obs->fired_before_period != 0u || obs->fired_at_period != 1u ||
        obs->cmp_lo_next != 2000000u || obs->next_event_ticks != 1000000u) {
        snprintf(out, out_size, "HPET periodic fire/advance before=%u at=%u next=%u delta=%llu",
                 (unsigned)obs->fired_before_period, (unsigned)obs->fired_at_period,
                 (unsigned)obs->cmp_lo_next, (unsigned long long)obs->next_event_ticks);
        return false;
    }
    if (obs->cmp_hi_64bit_default != 0xFFFFFFFFu ||
        obs->oneshot_fired_first != 1u || obs->oneshot_fired_again != 0u) {
        snprintf(out, out_size, "HPET 64-bit one-shot hi=0x%08x first=%u again=%u",
                 (unsigned)obs->cmp_hi_64bit_default, (unsigned)obs->oneshot_fired_first, (unsigned)obs->oneshot_fired_again);
        return false;
    }
    if (obs->wrap_ticks != 0x110u) {
        snprintf(out, out_size, "HPET 32-bit wrap delta 0x%llx, expected 0x110",
                 (unsigned long long)obs->wrap_ticks);
        return false;
    }
    snprintf(out, out_size, "HPET ok: 32-bit periodic, 64-bit one-shot, and wrap delta verified");
    return true;
}

bool Pit8254Judge(const Pit8254Observed *obs, char *out, size_t out_size) {
    if (obs->held_low_count != 0x1000u || obs->run_count != 0x0C00u ||
        obs->reheld_count != 0x0C00u || obs->resumed_count != 0x0BF0u) {
        snprintf(out, out_size, "8254 GATE counts 0x%04x/0x%04x/0x%04x/0x%04x",
                 (unsigned)obs->held_low_count, (unsigned)obs->run_count, (unsigned)obs->reheld_count, (unsigned)obs->resumed_count);
        return false;
    }
    if (obs->bcd_after_one != 0x0999u) {
        snprintf(out, out_size, "8254 BCD decrement 0x%04x, expected 0x0999",
                 (unsigned)obs->bcd_after_one);
        return false;
    }
    if (obs->oneshot_before_gate != 1u || obs->oneshot_during_count != 0u ||
        obs->oneshot_after_count != 1u) {
        snprintf(out, out_size, "8254 mode 1 OUT %u/%u/%u, expected 1/0/1",
                 (unsigned)obs->oneshot_before_gate, (unsigned)obs->oneshot_during_count, (unsigned)obs->oneshot_after_count);
        return false;
    }
    snprintf(out, out_size, "8254 PIT ok: GATE hold/resume, BCD decade, and mode 1 one-shot verified");
    return true;
}
