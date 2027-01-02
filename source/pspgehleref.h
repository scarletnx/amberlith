// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_PSPGEHLEREF_H
#define AMBERLITH_PSPGEHLEREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host reference judge for PSP sceGe_user eDRAM geometry, address translation
// width validation, display-list alignment, stall/resume sync, and error codes.

#define PSP_EDRAM_ADDR 0x04000000u
#define PSP_EDRAM_SIZE 0x00200000u
#define PSP_GE_ERR_ALREADY 0x80000020u
#define PSP_GE_ERR_BUSY 0x80000021u
#define PSP_GE_ERR_INVALID_ID 0x80000100u
#define PSP_GE_ERR_INVALID_PTR 0x80000103u
#define PSP_GE_ERR_INVALID_SIZE 0x80000104u
#define PSP_GE_ERR_INVALID_VALUE 0x800001feu

#define PSP_GE_LIST_DONE 0u
#define PSP_GE_LIST_STALL 3u
#define PSP_GE_LIST_PAUSED 4u

/// Observed PSP sceGe_user HLE query and display-list queue results.
typedef struct {
    uint32_t edram_addr;
    uint32_t edram_size;
    uint32_t bad_edram_size_rc;
    uint32_t bad_trans_width_rc;
    uint32_t unaligned_list_rc;
    uint32_t stalled_sync;
    uint32_t dequeue_stalled_rc;
    uint32_t completed_sync;
    uint32_t update_completed_rc;
    uint32_t head_paused_sync;
    uint32_t freed_list_sync_rc;
} PspGeHleObserved;

/// Judges a PSP sceGe_user HLE observation.
/// Writes a concise diagnostic into @p out and returns true iff all rules hold.
bool PspJudgeGeHle(const PspGeHleObserved *obs, char *out, size_t out_size);

#endif
