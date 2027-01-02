// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xboxkrnlref.h"

#include <stdio.h>

bool XboxJudgeKrnl(const XboxKrnlObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->xbe_magic != XBOX_XBE_MAGIC) {
        snprintf(out, out_size, "XBE magic was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->xbe_magic, (unsigned long)XBOX_XBE_MAGIC);
        return false;
    }
    const uint32_t want_tls = obs->stack_base - obs->tls_size;
    if (obs->tls_size == 0u || obs->tls_data_addr != want_tls) {
        snprintf(out, out_size, "TLS data at 0x%08lx, expected stack_base-tls_size=0x%08lx",
                 (unsigned long)obs->tls_data_addr, (unsigned long)want_tls);
        return false;
    }
    if (obs->critsec_lock_count != -1) {
        snprintf(out, out_size, "critical section LockCount was %ld after balanced leave, expected -1",
                 (long)obs->critsec_lock_count);
        return false;
    }
    if (obs->contig_alloc_addr < XBOX_KERNEL_BASE) {
        snprintf(out, out_size, "contiguous alloc 0x%08lx below kernel base 0x%08lx",
                 (unsigned long)obs->contig_alloc_addr, (unsigned long)XBOX_KERNEL_BASE);
        return false;
    }
    if (obs->nv2a_dma_get != obs->nv2a_dma_put) {
        snprintf(out, out_size, "NV2A DMA_GET 0x%08lx did not reach DMA_PUT 0x%08lx",
                 (unsigned long)obs->nv2a_dma_get, (unsigned long)obs->nv2a_dma_put);
        return false;
    }
    snprintf(out, out_size, "Xbox kernel ok: XBEH tls=0x%08lx contig=0x%08lx dma=0x%08lx",
             (unsigned long)obs->tls_data_addr, (unsigned long)obs->contig_alloc_addr,
             (unsigned long)obs->nv2a_dma_get);
    return true;
}
