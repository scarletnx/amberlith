// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../xboxkrnlref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceXboxKrnl(void) {
    const XboxKrnlObserved good = {
        .xbe_magic = XBOX_XBE_MAGIC,
        .stack_base = 0x00210000u,
        .tls_size = 0x94u,
        .tls_data_addr = 0x00210000u - 0x94u,
        .critsec_lock_count = -1,
        .contig_alloc_addr = 0x80100000u,
        .nv2a_dma_put = 0x00000040u,
        .nv2a_dma_get = 0x00000040u,
    };
    char said[160];
    const bool ok = XboxJudgeKrnl(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "xboxkrnl: Xbox kernel judge accepts XBEH, TLS layout, LockCount and NV2A DMA",
               CHECK_NONE, ok && StartsWith(said, "Xbox kernel ok:"),
               "good Xbox kernel gave ok=%d (%s)", (int)ok, said);

    XboxKrnlObserved bad_magic = good;
    bad_magic.xbe_magic = 0x464c457fu;
    const bool magic_ref = !XboxJudgeKrnl(&bad_magic, said, sizeof(said)) &&
                           StartsWith(said, "XBE magic");

    XboxKrnlObserved bad_tls = good;
    bad_tls.tls_data_addr = 0x00200000u;
    const bool tls_ref = !XboxJudgeKrnl(&bad_tls, said, sizeof(said)) &&
                         StartsWith(said, "TLS data");

    XboxKrnlObserved bad_cs = good;
    bad_cs.critsec_lock_count = 0;
    const bool cs_ref = !XboxJudgeKrnl(&bad_cs, said, sizeof(said)) &&
                        StartsWith(said, "critical section");

    XboxKrnlObserved bad_contig = good;
    bad_contig.contig_alloc_addr = 0x00100000u;
    const bool contig_ref = !XboxJudgeKrnl(&bad_contig, said, sizeof(said)) &&
                            StartsWith(said, "contiguous alloc");

    XboxKrnlObserved bad_dma = good;
    bad_dma.nv2a_dma_get = 0x00000000u;
    const bool dma_ref = !XboxJudgeKrnl(&bad_dma, said, sizeof(said)) &&
                         StartsWith(said, "NV2A DMA_GET");

    CHECK_TRUE(SUITE, "xboxkrnl: Xbox kernel judge refuses bad XBEH, TLS, LockCount, contig or NV2A DMA",
               CHECK_NONE, magic_ref && tls_ref && cs_ref && contig_ref && dma_ref,
               "refusals magic=%d tls=%d cs=%d contig=%d dma=%d",
               (int)magic_ref, (int)tls_ref, (int)cs_ref, (int)contig_ref, (int)dma_ref);
}
