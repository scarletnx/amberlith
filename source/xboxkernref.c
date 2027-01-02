// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xboxkernref.h"

#include <string.h>

static uint32_t ReadBe32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t ReadBe16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

uint32_t XboxKernKpcrAddr(uint32_t tid) {
    if (tid >= XBOXKERN_HW_THREADS) {
        return 0u;
    }
    return XBOXKERN_KPCR_BASE + tid * XBOXKERN_KPCR_STRIDE;
}

bool XboxKernTranslatePhys(uint32_t va, uint32_t *phys_out) {
    if (va >= 0xA0000000u && va < 0xA0000000u + XBOXKERN_PHYS_SIZE) {
        *phys_out = va - 0xA0000000u;
        return true;
    }
    if (va >= 0xC0000000u && va < 0xC0000000u + XBOXKERN_PHYS_SIZE) {
        *phys_out = va - 0xC0000000u;
        return true;
    }
    return false;
}

void XboxTlsReset(XboxTlsTable *tbl) {
    memset(tbl, 0, sizeof(*tbl));
}

int32_t XboxTlsAlloc(XboxTlsTable *tbl) {
    for (uint32_t i = 0; i < XBOXKERN_TLS_SLOTS; ++i) {
        if (!tbl->used[i]) {
            tbl->used[i] = true;
            tbl->values[i] = 0u;
            return (int32_t)i;
        }
    }
    return -1;
}

bool XboxTlsSet(XboxTlsTable *tbl, uint32_t slot, uint32_t val) {
    if (slot >= XBOXKERN_TLS_SLOTS || !tbl->used[slot]) {
        return false;
    }
    tbl->values[slot] = val;
    return true;
}

bool XboxTlsGet(const XboxTlsTable *tbl, uint32_t slot, uint32_t *val_out) {
    if (slot >= XBOXKERN_TLS_SLOTS || !tbl->used[slot]) {
        return false;
    }
    *val_out = tbl->values[slot];
    return true;
}

bool XboxTlsFree(XboxTlsTable *tbl, uint32_t slot) {
    if (slot >= XBOXKERN_TLS_SLOTS || !tbl->used[slot]) {
        return false;
    }
    tbl->used[slot] = false;
    tbl->values[slot] = 0u;
    return true;
}

XboxXexResult XboxValidateXex2Header(const uint8_t *buf, size_t len) {
    if (buf == NULL || len < 24u) {
        return XBOXKERN_XEX_ERR_BAD_HEADER;
    }
    if (ReadBe32(buf) != XBOXKERN_XEX2_MAGIC) {
        return XBOXKERN_XEX_ERR_BAD_HEADER;
    }
    const uint32_t hdr_count = ReadBe32(buf + 20u);
    if (hdr_count > 64u || 24u + (size_t)hdr_count * 8u > len) {
        return XBOXKERN_XEX_ERR_BAD_HEADER;
    }
    for (uint32_t i = 0; i < hdr_count; ++i) {
        const size_t entry = 24u + (size_t)i * 8u;
        const uint32_t key = ReadBe32(buf + entry);
        const uint32_t val = ReadBe32(buf + entry + 4u);
        if (key == XBOXKERN_XEX2_HDR_FILE_FORMAT) {
            if ((size_t)val + 8u > len) {
                return XBOXKERN_XEX_ERR_BAD_HEADER;
            }
            const uint16_t enc = ReadBe16(buf + val + 4u);
            const uint16_t comp = ReadBe16(buf + val + 6u);
            if (enc != 0u) {
                return XBOXKERN_XEX_ERR_ENCRYPTED;
            }
            if (comp == 2u) {
                return XBOXKERN_XEX_ERR_LZX;
            }
        }
    }
    return XBOXKERN_XEX_OK;
}

void XboxKernelRunReset(XboxKernelRun *run) {
    memset(run, 0, sizeof(*run));
}

bool XboxKernelQueueDpc(XboxKernelRun *run, uint32_t tag) {
    if (run->halted || run->dpc_tail - run->dpc_head >= XBOXKERN_DPC_CAP) {
        return false;
    }
    run->dpc_queued[run->dpc_tail % XBOXKERN_DPC_CAP] = tag;
    ++run->dpc_tail;
    return true;
}

uint32_t XboxKernelDrainDpcs(XboxKernelRun *run) {
    uint32_t ran = 0u;
    while (run->dpc_head < run->dpc_tail) {
        ++run->dpc_head;
        ++run->dpc_run_count;
        ++ran;
    }
    return ran;
}

void XboxKernelSignalVblankIrq(XboxKernelRun *run) {
    if (!run->halted) {
        ++run->irq_run_count;
    }
}

bool XboxKernelReturnToFirmware(XboxKernelRun *run, uint32_t reason) {
    if (run->halted || reason > 3u) {
        return false;
    }
    run->halted = true;
    run->firmware_reason = reason;
    return true;
}
