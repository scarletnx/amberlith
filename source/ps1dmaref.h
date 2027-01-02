// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_PS1DMAREF_H
#define AMBERLITH_PS1DMAREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for PS1 DMA channel 6 (OTC) burst completion semantics,
// from PSX-SPX ("DMA Channels", "DMA Transfer Rates", "Interrupts").

/// Expected CHCR value immediately after an OTC reverse-burst transfer completes
/// (SyncMode 0, reverse direction bit 1 set, start/busy bit 24 and trigger bit 28 cleared).
#define PS1_OTC_CHCR_DONE 0x00000002u

/// End-of-ordering-table marker written to the final word of an OTC transfer.
#define PS1_OTC_END_MARKER 0x00ffffffu

/// DICR channel 6 IRQ flag (bit 30) and master IRQ flag (bit 31).
#define PS1_DICR_CH6_FLAG (1u << 30)
#define PS1_DICR_MASTER_FLAG (1u << 31)

/// I_STAT bit 3 (DMA interrupt).
#define PS1_ISTAT_DMA (1u << 3)

/// Observed register and memory state immediately after starting an OTC burst.
typedef struct {
    uint32_t madr;
    uint32_t chcr_after;
    uint32_t first_entry;
    uint32_t last_entry;
    uint32_t dicr_after;
    uint32_t istat_after;
} Ps1OtcBurstObserved;

/// Judges an OTC burst observation against PS1 hardware semantics.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool Ps1JudgeOtcBurst(const Ps1OtcBurstObserved *obs, char *out, size_t out_size);

#endif
