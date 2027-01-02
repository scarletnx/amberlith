// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pspgehleref.h"

#include <stdio.h>

bool PspJudgeGeHle(const PspGeHleObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->edram_addr != PSP_EDRAM_ADDR || obs->edram_size != PSP_EDRAM_SIZE) {
        snprintf(out, out_size, "eDRAM geometry wrong: addr=0x%08lx size=0x%08lx",
                 (unsigned long)obs->edram_addr, (unsigned long)obs->edram_size);
        return false;
    }
    if (obs->bad_edram_size_rc != PSP_GE_ERR_INVALID_SIZE ||
        obs->bad_trans_width_rc != PSP_GE_ERR_INVALID_VALUE) {
        snprintf(out, out_size, "eDRAM error codes wrong: size_rc=0x%08lx trans_rc=0x%08lx",
                 (unsigned long)obs->bad_edram_size_rc,
                 (unsigned long)obs->bad_trans_width_rc);
        return false;
    }
    if (obs->unaligned_list_rc != PSP_GE_ERR_INVALID_PTR) {
        snprintf(out, out_size, "unaligned list returned 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->unaligned_list_rc,
                 (unsigned long)PSP_GE_ERR_INVALID_PTR);
        return false;
    }
    if (obs->stalled_sync != PSP_GE_LIST_STALL || obs->completed_sync != PSP_GE_LIST_DONE ||
        obs->head_paused_sync != PSP_GE_LIST_PAUSED) {
        snprintf(out, out_size, "list sync states wrong: stall=%lu done=%lu paused=%lu",
                 (unsigned long)obs->stalled_sync, (unsigned long)obs->completed_sync,
                 (unsigned long)obs->head_paused_sync);
        return false;
    }
    if (obs->dequeue_stalled_rc != PSP_GE_ERR_BUSY ||
        obs->update_completed_rc != PSP_GE_ERR_ALREADY ||
        obs->freed_list_sync_rc != PSP_GE_ERR_INVALID_ID) {
        snprintf(out, out_size, "queue error codes wrong: busy=0x%08lx already=0x%08lx inv=0x%08lx",
                 (unsigned long)obs->dequeue_stalled_rc,
                 (unsigned long)obs->update_completed_rc,
                 (unsigned long)obs->freed_list_sync_rc);
        return false;
    }
    snprintf(out, out_size, "PSP GE HLE ok: edram=0x%08lx/2MiB sync=3/0/4 errs=ok",
             (unsigned long)obs->edram_addr);
    return true;
}
