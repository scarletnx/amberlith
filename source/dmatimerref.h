// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Host reference judge for peripheral DMA and timer hardware semantics:
//  - APBDMA AHB_SEQ.AHB_ADDR_WRAP ring windows, CSR.HOLD, and DATA_SWAP XOR;
//  - 8237 ISA DMA 8-bit 64 KiB and 16-bit 128 KiB page wraps;
//  - HPET 32-bit periodic mode, 64-bit one-shot mode, and 32-bit wrap distance;
//  - 8254 PIT GATE hold/resume, BCD decade countdown, and mode 1 one-shot OUT.

/// Advances an APBDMA AHB address by @p bytes under @p wrap (0 = linear,
/// 1..7 = 2^(wrap+6) byte ring window: 128 B to 8192 B) and @p hold.
uint32_t ApbDmaAdvanceAddr(uint32_t addr, uint32_t bytes, uint8_t wrap, bool hold);

/// Applies APBDMA AHB_SEQ / APB_SEQ DATA_SWAP (XOR byte-swap on 32-bit word).
uint32_t ApbDmaSwap32(uint32_t word, bool ahb_swap, bool apb_swap);

/// Computes the physical address of an 8237 ISA DMA 8-bit channel (64 KiB page)
/// or 16-bit word channel (page bit 0 ignored, 128 KiB page, addr * 2).
uint32_t IsaDmaAddr(uint8_t page, uint16_t addr, bool word_channel);

/// Advances an 8237 ISA DMA address by @p steps inside its 64 KiB / 128 KiB page.
uint32_t IsaDmaAdvanceAddr(uint8_t page, uint16_t addr, uint16_t steps, bool word_channel);

/// Computes ticks until an HPET 32-bit comparator matches a 64-bit main counter
/// (wrapping within the low 32 bits when comparator <= counter_lo).
uint64_t HpetWrapDelta32(uint64_t counter, uint32_t comparator);

/// Decrements a 4-digit packed BCD 8254 counter by @p ticks (0000 wraps to 9999).
uint16_t PitBcdDecrement(uint16_t bcd, uint32_t ticks);

/// Observed HPET 32-bit periodic and 64-bit one-shot sequence.
typedef struct {
    uint32_t cfg_after_32bit;
    uint32_t cmp_lo_initial;
    uint32_t cmp_hi_32bit;
    uint32_t fired_before_period;
    uint32_t fired_at_period;
    uint32_t cmp_lo_next;
    uint64_t next_event_ticks;
    uint32_t cmp_hi_64bit_default;
    uint32_t oneshot_fired_first;
    uint32_t oneshot_fired_again;
    uint64_t wrap_ticks;
} HpetObserved;

/// Observed 8254 PIT GATE, BCD, and mode 1 one-shot sequence.
typedef struct {
    uint16_t held_low_count;
    uint16_t run_count;
    uint16_t reheld_count;
    uint16_t resumed_count;
    uint16_t bcd_after_one;
    uint8_t oneshot_before_gate;
    uint8_t oneshot_during_count;
    uint8_t oneshot_after_count;
} Pit8254Observed;

/// Judges HPET 32-bit periodic, 64-bit one-shot, and wrap semantics.
bool HpetJudge(const HpetObserved *obs, char *out, size_t out_size);

/// Judges 8254 PIT GATE, BCD, and mode 1 one-shot semantics.
bool Pit8254Judge(const Pit8254Observed *obs, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
