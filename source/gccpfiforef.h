// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_GCCPFIFOREF_H
#define AMBERLITH_GCCPFIFOREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for GameCube Flipper GX CP FIFO register lo/hi
// reconstruction, read-only CP_SR, CP_CR overflow/underflow IRQ masking,
// CP_CLEAR selective clear, and PI INT_CP routing.

#define GC_CP_SR_OVF (1u << 0)
#define GC_CP_SR_UDF (1u << 1)
#define GC_CP_CR_OVF_IRQ (1u << 2)
#define GC_CP_CR_UDF_IRQ (1u << 3)

/// Observed GameCube CP FIFO state across register and IRQ transitions.
typedef struct {
    uint16_t base_lo;
    uint16_t base_hi;
    uint32_t expected_base;
    uint16_t sr_after_guest_write;
    uint16_t sr_ovf_masked;
    bool int_cp_ovf_masked;
    bool int_cp_ovf_enabled;
    uint16_t sr_after_clear_ovf;
    bool int_cp_after_clear_ovf;
    bool int_cp_both_clr0;
    bool int_cp_both_clr1;
    bool int_cp_cr_masked_off;
} GcCpFifoObserved;

/// Judges a GameCube CP FIFO register and IRQ observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool GcJudgeCpFifo(const GcCpFifoObserved *obs, char *out, size_t out_size);

#endif
