// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_NDSGXFIFOREF_H
#define AMBERLITH_NDSGXFIFOREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for NDS GXSTAT FIFO status/IRQ mode bits and POWCNT1 display swap bit,
// from GBATEK ("DS 3D Geometry Engine - GXSTAT" and "DS Video - POWCNT1").

#define NDS_GXSTAT_ENTRIES_MASK (0x1ffu << 16)
#define NDS_GXSTAT_UNDER_HALF (1u << 25)
#define NDS_GXSTAT_EMPTY (1u << 26)
#define NDS_GXSTAT_BUSY (1u << 27)
#define NDS_GXSTAT_IRQ_SHIFT 30u
#define NDS_GXSTAT_IRQ_MASK (3u << NDS_GXSTAT_IRQ_SHIFT)

#define NDS_POWCNT1_DISPLAY_SWAP (1u << 15)

/// Observed GXSTAT values across IRQ mode writes (0, 1, 2) on an idle FIFO, plus POWCNT1 toggle.
typedef struct {
    uint32_t gxstat_irq_never;
    uint32_t gxstat_irq_under_half;
    uint32_t gxstat_irq_empty;
    uint16_t powcnt1_a_top;
    uint16_t powcnt1_a_bottom;
} NdsGxFifoObserved;

/// Judges NDS GXSTAT FIFO status/IRQ-mode readback and POWCNT1 bit 15 display swap.
bool NdsJudgeGxFifoStatus(const NdsGxFifoObserved *obs, char *out, size_t out_size);

#endif
