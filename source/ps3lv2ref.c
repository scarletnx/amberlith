// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps3lv2ref.h"

#include <stdio.h>

bool Ps3JudgeLv2Mem(const Ps3Lv2MemObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->alloc_1m_res != PS3_LV2_OK) {
        snprintf(out, out_size, "1 MiB sys_memory_allocate returned 0x%08lx, expected 0",
                 (unsigned long)obs->alloc_1m_res);
        return false;
    }
    if (obs->alloc_64k_res != PS3_LV2_OK) {
        snprintf(out, out_size, "64 KiB sys_memory_allocate returned 0x%08lx, expected 0",
                 (unsigned long)obs->alloc_64k_res);
        return false;
    }
    if (obs->alloc_misaligned_res != PS3_LV2_EALIGN) {
        snprintf(out, out_size, "misaligned 1 MiB allocate returned 0x%08lx, expected CELL_EALIGN (0x%08lx)",
                 (unsigned long)obs->alloc_misaligned_res, (unsigned long)PS3_LV2_EALIGN);
        return false;
    }
    if (obs->alloc_bad_flags_res != PS3_LV2_EINVAL) {
        snprintf(out, out_size, "invalid page flag allocate returned 0x%08lx, expected CELL_EINVAL (0x%08lx)",
                 (unsigned long)obs->alloc_bad_flags_res, (unsigned long)PS3_LV2_EINVAL);
        return false;
    }
    const uint32_t expected_drop = PS3_LV2_ALLOC_1M + PS3_LV2_ALLOC_64K;
    if (obs->avail_before < expected_drop || obs->avail_before - obs->avail_after_alloc != expected_drop) {
        snprintf(out, out_size, "available user memory went from 0x%08lx to 0x%08lx, expected drop 0x%08lx",
                 (unsigned long)obs->avail_before, (unsigned long)obs->avail_after_alloc,
                 (unsigned long)expected_drop);
        return false;
    }
    if (obs->free_1m_res != PS3_LV2_OK) {
        snprintf(out, out_size, "freeing 1 MiB block returned 0x%08lx, expected 0",
                 (unsigned long)obs->free_1m_res);
        return false;
    }
    if (obs->double_free_res != PS3_LV2_EINVAL) {
        snprintf(out, out_size, "double free returned 0x%08lx, expected CELL_EINVAL (0x%08lx)",
                 (unsigned long)obs->double_free_res, (unsigned long)PS3_LV2_EINVAL);
        return false;
    }
    if (obs->free_64k_res != PS3_LV2_OK) {
        snprintf(out, out_size, "freeing 64 KiB block returned 0x%08lx, expected 0",
                 (unsigned long)obs->free_64k_res);
        return false;
    }
    if (obs->avail_after_free != obs->avail_before) {
        snprintf(out, out_size, "available user memory after free was 0x%08lx, expected 0x%08lx",
                 (unsigned long)obs->avail_after_free, (unsigned long)obs->avail_before);
        return false;
    }
    if (obs->timebase_hz != PS3_LV2_TIMEBASE_HZ) {
        snprintf(out, out_size, "timebase frequency was %llu Hz, expected %llu Hz",
                 (unsigned long long)obs->timebase_hz, (unsigned long long)PS3_LV2_TIMEBASE_HZ);
        return false;
    }
    snprintf(out, out_size, "LV2 memory budget (drop/restore 0x%06lx), error codes, and 79.8 MHz timebase matched",
             (unsigned long)expected_drop);
    return true;
}
