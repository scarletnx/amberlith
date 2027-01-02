// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cafeosref.h"

#include <stdio.h>
#include <string.h>

static bool InRange(uint32_t addr, uint32_t width, uint32_t base, uint32_t size,
                    uint32_t *offset_out) {
    if (width == 0u || addr < base) {
        return false;
    }
    const uint32_t off = addr - base;
    if (off >= size || width > size - off) {
        return false;
    }
    *offset_out = off;
    return true;
}

CafeOsAddr CafeOsTranslateAddr(uint32_t addr, uint32_t width) {
    CafeOsAddr out = { CAFEOS_REGION_NONE, 0u, false };
    uint32_t off = 0u;
    if (InRange(addr, width, CAFEOS_MEM1_PHYS_BASE, CAFEOS_MEM1_SIZE, &off) ||
        InRange(addr, width, CAFEOS_MEM1_VIRT_BASE, CAFEOS_MEM1_SIZE, &off)) {
        out.region = CAFEOS_REGION_MEM1;
        out.phys_offset = off;
        out.valid = true;
        return out;
    }
    if (InRange(addr, width, CAFEOS_MEM0_PHYS_BASE, CAFEOS_MEM0_SIZE, &off) ||
        InRange(addr, width, CAFEOS_MEM0_VIRT_BASE, CAFEOS_MEM0_SIZE, &off)) {
        out.region = CAFEOS_REGION_MEM0;
        out.phys_offset = off;
        out.valid = true;
        return out;
    }
    if (InRange(addr, width, CAFEOS_LC_BASE, CAFEOS_LC_SIZE, &off) ||
        InRange(addr, width, CAFEOS_LC_MIRROR_BASE, CAFEOS_LC_SIZE, &off)) {
        out.region = CAFEOS_REGION_LOCKED_CACHE;
        out.phys_offset = off;
        out.valid = true;
        return out;
    }
    return out;
}

void CafeOsCoreInitReset(CafeOsCoreInit *st) {
    memset(st, 0, sizeof(*st));
    st->bus_clock_hz = CAFEOS_BUS_CLOCK_HZ;
    st->core_clock_hz = CAFEOS_CORE_CLOCK_HZ;
    st->mem1_addr = CAFEOS_MEM1_VIRT_BASE;
    st->mem1_size = CAFEOS_MEM1_SIZE;
    st->thread_tag = CAFEOS_THREAD_TAG;
}

bool CafeOsSetThreadSpecific(CafeOsCoreInit *st, uint32_t slot, uint32_t value) {
    if (slot >= CAFEOS_TLS_SLOTS) {
        return false;
    }
    st->tls[slot] = value;
    return true;
}

uint32_t CafeOsGetThreadSpecific(const CafeOsCoreInit *st, uint32_t slot) {
    if (slot >= CAFEOS_TLS_SLOTS) {
        return 0u;
    }
    return st->tls[slot];
}

void CafeOsExpHeapInit(CafeOsExpHeap *heap, uint32_t base, uint32_t size) {
    heap->base = base;
    heap->size = size;
    heap->head = base;
    heap->tail = base + size;
}

uint32_t CafeOsExpHeapAlloc(CafeOsExpHeap *heap, uint32_t size, int32_t align) {
    if (size == 0u || heap->head > heap->tail) {
        return 0u;
    }
    const bool from_tail = align < 0;
    uint32_t a = 4u;
    if (align > 0) {
        a = (uint32_t)align;
    } else if (align < 0) {
        if (align == INT32_MIN) {
            return 0u;
        }
        a = (uint32_t)(-align);
    }
    if ((a & (a - 1u)) != 0u) {
        return 0u;
    }
    if (!from_tail) {
        const uint32_t aligned = (heap->head + (a - 1u)) & ~(a - 1u);
        if (aligned < heap->head || aligned > heap->tail || size > heap->tail - aligned) {
            return 0u;
        }
        heap->head = aligned + size;
        return aligned;
    }
    if (size > heap->tail - heap->head) {
        return 0u;
    }
    const uint32_t raw = heap->tail - size;
    const uint32_t aligned = raw & ~(a - 1u);
    if (aligned < heap->head) {
        return 0u;
    }
    heap->tail = aligned;
    return aligned;
}

void CafeOsIpcReset(CafeOsIpcMailbox *ipc) {
    memset(ipc, 0, sizeof(*ipc));
}

void CafeOsIpcSend(CafeOsIpcMailbox *ipc, uint32_t msg) {
    ipc->ppc_msg = msg;
    ipc->arm_msg = 0xCAFE0000u | (msg & 0xFFFFu);
    ipc->ppc_ctrl = CAFEOS_IPC_CTRL_Y1 | CAFEOS_IPC_CTRL_Y2;
    ipc->intsr |= CAFEOS_IPC_INTSR_BIT;
}

bool CafeOsJudgeIpcReply(const CafeOsIpcMailbox *ipc, uint32_t sent_msg, char *why,
                         size_t why_size) {
    const uint32_t want_reply = 0xCAFE0000u | (sent_msg & 0xFFFFu);
    if (ipc->arm_msg != want_reply) {
        snprintf(why, why_size, "IPC reply was 0x%08X, expected 0x%08X", (unsigned)ipc->arm_msg, (unsigned)want_reply);
        return false;
    }
    if ((ipc->ppc_ctrl & (CAFEOS_IPC_CTRL_Y1 | CAFEOS_IPC_CTRL_Y2)) !=
        (CAFEOS_IPC_CTRL_Y1 | CAFEOS_IPC_CTRL_Y2)) {
        snprintf(why, why_size, "IPC ctrl flags 0x%02X missing Y1|Y2 (0x06)", (unsigned)ipc->ppc_ctrl);
        return false;
    }
    if ((ipc->intsr & CAFEOS_IPC_INTSR_BIT) == 0u) {
        snprintf(why, why_size, "IPC INTSR 0x%08X missing bit 30", (unsigned)ipc->intsr);
        return false;
    }
    return true;
}
