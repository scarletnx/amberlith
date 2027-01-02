// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_PS2DMACREF_H
#define AMBERLITH_PS2DMACREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for PS2 EE DMAC CPCOND0 (D_PCR / D_STAT CIS) and D_ENABLEW CPND
// hold/release semantics, from the EE User's Manual ("DMAC").

/// Observed EE DMAC CPCOND0 and D_ENABLEW CPND state across a channel 0 (VIF0) probe.
typedef struct {
    uint32_t d_ctrl_dmae;
    uint32_t cpcond_none;
    uint32_t cpcond_selected_clear;
    uint32_t cpcond_selected_done;
    uint32_t cpcond_both_one_clear;
    uint32_t chcr_str_held;
    uint32_t cpcond_held;
    uint32_t chcr_str_released;
    uint32_t cpcond_released;
} Ps2DmacCpcondObserved;

/// Judges an EE DMAC CPCOND0 / D_ENABLEW observation against EE hardware semantics.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool Ps2JudgeDmacCpcond(const Ps2DmacCpcondObserved *obs, char *out, size_t out_size);

#endif
