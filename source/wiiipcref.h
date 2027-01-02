// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_WIIIPCREF_H
#define AMBERLITH_WIIIPCREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for Wii Hollywood HW_RESETS, Starlet/Broadway IPC
// doorbell IRQ re-assertion, PI_INTSR INT_ACR retention, and IOS 3-word reply.

#define WII_HW_RESETS_DEFAULT 0xffffffffu
#define WII_HW_IRQ_IPC (1u << 30)
#define WII_IOS_REPLY_CMD 8u

/// Observed Wii Hollywood reset and IOS IPC IRQ/reply state.
typedef struct {
    uint32_t hw_resets_default;
    uint32_t hw_resets_written;
    uint32_t hw_resets_expected_write;
    uint32_t hw_resets_restored;
    uint32_t reply_cmd;
    int32_t reply_result;
    uint32_t reply_orig_cmd;
    uint32_t expected_orig_cmd;
    uint32_t ppcirq_while_y1_set;
    bool int_acr_after_pi_w1c;
    uint32_t ppcirq_after_ack;
    bool int_acr_after_ack;
} WiiIpcObserved;

/// Judges a Wii Hollywood reset and IPC doorbell observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool WiiJudgeIpc(const WiiIpcObserved *obs, char *out, size_t out_size);

#endif
