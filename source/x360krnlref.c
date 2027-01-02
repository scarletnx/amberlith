// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "x360krnlref.h"

#include <stdio.h>

bool X360JudgeKrnl(const X360KrnlObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    const uint32_t want_thr5 = X360_KPCR_BASE + 5u * X360_KPCR_STRIDE;
    if (obs->thr0_kpcr != X360_KPCR_BASE || obs->thr5_kpcr != want_thr5 ||
        obs->thr5_tid != 5u) {
        snprintf(out, out_size, "Xenon KPCR layout wrong: t0=0x%08lx t5=0x%08lx tid=%lu",
                 (unsigned long)obs->thr0_kpcr, (unsigned long)obs->thr5_kpcr,
                 (unsigned long)obs->thr5_tid);
        return false;
    }
    const uint32_t want_u = obs->xlate_uncached_in & X360_PHYS_MASK;
    const uint32_t want_c = obs->xlate_cached_in & X360_PHYS_MASK;
    if (obs->xlate_uncached_out != want_u || obs->xlate_cached_out != want_c) {
        snprintf(out, out_size, "512 MiB physical translate wrong: u=0x%08lx c=0x%08lx",
                 (unsigned long)obs->xlate_uncached_out,
                 (unsigned long)obs->xlate_cached_out);
        return false;
    }
    if (obs->krnl_ver_major != 2u || obs->hw_num_cpus != X360_NUM_HW_THREADS) {
        snprintf(out, out_size, "kernel info wrong: major=%u cpus=%u",
                 (unsigned)obs->krnl_ver_major, (unsigned)obs->hw_num_cpus);
        return false;
    }
    if (obs->xex2_magic != X360_XEX2_MAGIC || !obs->xex2_refused_encrypted ||
        !obs->xex2_refused_lzx) {
        snprintf(out, out_size, "XEX2 checks wrong: magic=0x%08lx enc=%d lzx=%d",
                 (unsigned long)obs->xex2_magic, (int)obs->xex2_refused_encrypted,
                 (int)obs->xex2_refused_lzx);
        return false;
    }
    snprintf(out, out_size, "Xbox 360 Xenon ok: kpcr=6cpus phys=512MiB XEX2=ok");
    return true;
}
