// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Reference judges for Xbox / Xbox 360 / Xbox One kernel contracts: Xenon 6-thread KPCR layout,
// 512 MiB physical window translation, TLS slot lifecycle, XEX2 encryption/compression refusal,
// and Xbox kernel DPC / HalReturnToFirmware accounting. Pure C11 with no host OS calls.

#define XBOXKERN_HW_THREADS 6u
#define XBOXKERN_KPCR_BASE 0x80000000u
#define XBOXKERN_KPCR_STRIDE 0x00001000u
#define XBOXKERN_KPCR_TID_OFF 0x00000100u
#define XBOXKERN_PHYS_SIZE 0x20000000u
#define XBOXKERN_TLS_SLOTS 64u
#define XBOXKERN_DPC_CAP 16u

#define XBOXKERN_XEX2_MAGIC 0x58455832u
#define XBOXKERN_XEX2_HDR_FILE_FORMAT 0x000003FFu

typedef enum {
    XBOXKERN_XEX_OK = 0,
    XBOXKERN_XEX_ERR_ENCRYPTED = 1,
    XBOXKERN_XEX_ERR_LZX = 2,
    XBOXKERN_XEX_ERR_BAD_HEADER = 3,
} XboxXexResult;

typedef struct {
    bool used[XBOXKERN_TLS_SLOTS];
    uint32_t values[XBOXKERN_TLS_SLOTS];
} XboxTlsTable;

typedef struct {
    uint32_t dpc_queued[XBOXKERN_DPC_CAP];
    uint32_t dpc_head;
    uint32_t dpc_tail;
    uint32_t dpc_run_count;
    uint32_t irq_run_count;
    bool halted;
    uint32_t firmware_reason;
} XboxKernelRun;

/// Returns the KPCR virtual base address for Xenon hardware thread @p tid (0..5), or 0 if invalid.
uint32_t XboxKernKpcrAddr(uint32_t tid);

/// Translates an Xbox 360 cached (0xC0000000+) or uncached (0xA0000000+) window address to
/// 512 MiB physical space. Returns false for addresses outside those windows.
bool XboxKernTranslatePhys(uint32_t va, uint32_t *phys_out);

/// Kernel TLS slot lifecycle (alloc, set, get, free).
void XboxTlsReset(XboxTlsTable *tbl);
int32_t XboxTlsAlloc(XboxTlsTable *tbl);
bool XboxTlsSet(XboxTlsTable *tbl, uint32_t slot, uint32_t val);
bool XboxTlsGet(const XboxTlsTable *tbl, uint32_t slot, uint32_t *val_out);
bool XboxTlsFree(XboxTlsTable *tbl, uint32_t slot);

/// Validates a big-endian XEX2 header image for magic, bounds, encryption and compression.
XboxXexResult XboxValidateXex2Header(const uint8_t *buf, size_t len);

/// Xbox kernel DPC queue, vblank interrupt counter and HalReturnToFirmware exit contract.
void XboxKernelRunReset(XboxKernelRun *run);
bool XboxKernelQueueDpc(XboxKernelRun *run, uint32_t tag);
uint32_t XboxKernelDrainDpcs(XboxKernelRun *run);
void XboxKernelSignalVblankIrq(XboxKernelRun *run);
bool XboxKernelReturnToFirmware(XboxKernelRun *run, uint32_t reason);
