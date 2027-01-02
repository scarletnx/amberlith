// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_SATURNSCUDSPREF_H
#define AMBERLITH_SATURNSCUDSPREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for Sega Saturn SCU DSP port auto-increment across bank
// boundaries, write-only port readback, busy PDD read, EP/PR pause-resume,
// Q16.16 MAC dot-product, and ENDI PPAF.E / SCU DSP End IRQ semantics.

#define SATURN_SCU_DSP_PPAF_EX (1u << 16)
#define SATURN_SCU_DSP_PPAF_E (1u << 18)
#define SATURN_SCU_DSP_PPAF_S (1u << 22)
#define SATURN_SCU_IRQ_DSP_BIT (1u << 5)
#define SATURN_SCU_DSP_IRL 10u
#define SATURN_SCU_DSP_VEC 0x45u

/// Observed Saturn SCU DSP port, MAC and ENDI IRQ state.
typedef struct {
    uint32_t pdd_bank0_63;
    uint32_t pdd_bank1_0;
    uint32_t ppd_wo_read;
    uint32_t pda_wo_read;
    uint32_t pdd_while_running;
    uint32_t ppaf_after_ep;
    uint32_t ppaf_after_pr;
    uint32_t dot_alh;
    uint32_t ist_after_endi;
    uint32_t sh2_irq_level;
    uint32_t sh2_irq_vec;
    uint32_t ppaf_first_read;
    uint32_t ppaf_second_read;
} SaturnScuDspObserved;

/// Judges a Saturn SCU DSP observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool SaturnJudgeScuDsp(const SaturnScuDspObserved *obs, char *out, size_t out_size);

#endif
