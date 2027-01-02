// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Reference judges for Wii U Espresso memory mirrors, coreinit kernel state and Latte IPC
// mailbox handshakes. Pure C11 state models with no hardware or host OS dependency.

#define CAFEOS_CORE_COUNT 3u
#define CAFEOS_DEFAULT_CORE 1u
#define CAFEOS_TLS_SLOTS 16u

#define CAFEOS_BUS_CLOCK_HZ 248625000u
#define CAFEOS_CORE_CLOCK_HZ 1243125000u
#define CAFEOS_THREAD_TAG 0x74487244u

#define CAFEOS_MEM1_PHYS_BASE 0x00000000u
#define CAFEOS_MEM1_VIRT_BASE 0xF4000000u
#define CAFEOS_MEM1_SIZE 0x02000000u

#define CAFEOS_MEM0_PHYS_BASE 0x08000000u
#define CAFEOS_MEM0_VIRT_BASE 0xF8000000u
#define CAFEOS_MEM0_SIZE 0x00040000u

#define CAFEOS_LC_BASE 0xE0000000u
#define CAFEOS_LC_MIRROR_BASE 0xFFC00000u
#define CAFEOS_LC_SIZE 0x00004000u

#define CAFEOS_IPC_CTRL_X1 0x01u
#define CAFEOS_IPC_CTRL_Y1 0x02u
#define CAFEOS_IPC_CTRL_Y2 0x04u
#define CAFEOS_IPC_INTSR_BIT (1u << 30)

typedef enum {
    CAFEOS_REGION_NONE = 0,
    CAFEOS_REGION_MEM1,
    CAFEOS_REGION_MEM0,
    CAFEOS_REGION_LOCKED_CACHE,
} CafeOsRegion;

typedef struct {
    CafeOsRegion region;
    uint32_t phys_offset;
    bool valid;
} CafeOsAddr;

typedef struct {
    uint32_t bus_clock_hz;
    uint32_t core_clock_hz;
    uint32_t mem1_addr;
    uint32_t mem1_size;
    uint32_t thread_tag;
    uint32_t tls[CAFEOS_TLS_SLOTS];
} CafeOsCoreInit;

typedef struct {
    uint32_t base;
    uint32_t size;
    uint32_t head;
    uint32_t tail;
} CafeOsExpHeap;

typedef struct {
    uint32_t ppc_msg;
    uint32_t ppc_ctrl;
    uint32_t arm_msg;
    uint32_t intsr;
} CafeOsIpcMailbox;

/// Translates a Wii U virtual or physical address into its canonical backing region and offset.
CafeOsAddr CafeOsTranslateAddr(uint32_t addr, uint32_t width);

/// Initialises the coreinit system info and thread state to architectural defaults.
void CafeOsCoreInitReset(CafeOsCoreInit *st);

/// Writes a thread-specific storage slot; returns false if slot >= CAFEOS_TLS_SLOTS.
bool CafeOsSetThreadSpecific(CafeOsCoreInit *st, uint32_t slot, uint32_t value);

/// Reads a thread-specific storage slot; returns 0 for out-of-range slots.
uint32_t CafeOsGetThreadSpecific(const CafeOsCoreInit *st, uint32_t slot);

/// Initialises an expanded heap over [base, base + size).
void CafeOsExpHeapInit(CafeOsExpHeap *heap, uint32_t base, uint32_t size);

/// Allocates @p size bytes with @p align (positive: from head; negative: from tail; 0: default 4).
/// Returns 0 on invalid alignment, zero size, or exhaustion.
uint32_t CafeOsExpHeapAlloc(CafeOsExpHeap *heap, uint32_t size, int32_t align);

/// Resets the Hollywood/Latte IPC mailbox.
void CafeOsIpcReset(CafeOsIpcMailbox *ipc);

/// Sends a PPC->ARM mailbox word with X1 set, producing the deterministic reply and status bits.
void CafeOsIpcSend(CafeOsIpcMailbox *ipc, uint32_t msg);

/// Judges a mailbox reply against the expected Latte ping/reply handshake.
bool CafeOsJudgeIpcReply(const CafeOsIpcMailbox *ipc, uint32_t sent_msg, char *why,
                         size_t why_size);
