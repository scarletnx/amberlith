// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Reference judges for Orbis (PS4) kernel HLE contracts: direct-memory non-fixed and MAP_FIXED
// aliasing with unmap isolation, libSceUlt condition-variable two-phase wait & mutex retake, and
// libkernel fcntl / cpuset_getaffinity / process-counter rules. Pure C11 with no host OS calls.

#define ORBIS_DMEM_POOL_SIZE 0x40000u
#define ORBIS_DMEM_MAX_MAPS 16u
#define ORBIS_MAP_FIXED 0x10u

#define ORBIS_ULT_THREADS 3u
#define ORBIS_ULT_THR_RUN 0u
#define ORBIS_ULT_THR_BLOCKED 1u
#define ORBIS_ULT_WAIT_NONE 0u
#define ORBIS_ULT_WAIT_COND 1u
#define ORBIS_ULT_WAIT_MUTEX 2u

#define ORBIS_FCNTL_F_DUPFD 0
#define ORBIS_FCNTL_F_GETFD 1
#define ORBIS_FCNTL_F_SETFD 2
#define ORBIS_FCNTL_F_GETFL 3
#define ORBIS_FCNTL_F_SETFL 4

#define ORBIS_ERR_EBADF 9
#define ORBIS_ERR_EINVAL 22
#define ORBIS_ERR_ERANGE 34
#define ORBIS_ERR_ESRCH 3
#define ORBIS_ERR_ENOSYS 78

#define ORBIS_CPU_LEVEL_WHICH 3
#define ORBIS_CPU_WHICH_TID 1
#define ORBIS_CPU_WHICH_PID 2
#define ORBIS_CPU_MASK_7CORES 0x7Fu
#define ORBIS_PROC_TIME_FREQ_HZ 1600000000ULL

typedef struct {
    bool active;
    bool reserved_only;
    uint64_t va;
    uint32_t phys_off;
    uint32_t len;
} OrbisVma;

typedef struct {
    uint8_t dmem[ORBIS_DMEM_POOL_SIZE];
    uint32_t dmem_allocated;
    uint64_t next_va;
    OrbisVma maps[ORBIS_DMEM_MAX_MAPS];
} OrbisDmemState;

typedef struct {
    uint32_t state[ORBIS_ULT_THREADS];
    uint32_t phase[ORBIS_ULT_THREADS];
    uint32_t wait_kind[ORBIS_ULT_THREADS];
    uint32_t cur_thread;
    uint32_t mutex_owner; // 0 = free, 1..ORBIS_ULT_THREADS = thread index + 1
    uint32_t cond_waiters;
    uint32_t mutex_waiters;
} OrbisUltState;

typedef struct {
    int32_t ret;
    int32_t err;
    uint64_t mask_lo;
    uint64_t mask_hi;
} OrbisSysResult;

/// Initialises the Orbis direct-memory model.
void OrbisDmemReset(OrbisDmemState *st);

/// Allocates a direct-memory block; writes its physical offset to @p off_out.
int32_t OrbisDmemAlloc(OrbisDmemState *st, uint32_t len, uint32_t align, uint32_t *off_out);

/// Reserves a virtual address range; writes the base VA to @p va_out.
int32_t OrbisReserveVirtualRange(OrbisDmemState *st, uint32_t len, uint32_t align,
                                 uint64_t *va_out);

/// Maps [phys_off, phys_off + len) at a distinct VA (or at *va_inout if ORBIS_MAP_FIXED is set).
int32_t OrbisMapDirectMemory(OrbisDmemState *st, uint64_t *va_inout, uint32_t len, uint32_t flags,
                             uint32_t phys_off);

/// Unmaps a virtual mapping while leaving other aliases and backing direct memory intact.
int32_t OrbisMunmap(OrbisDmemState *st, uint64_t va, uint32_t len);

/// Releases an allocated direct-memory block.
int32_t OrbisReleaseDirectMemory(OrbisDmemState *st, uint32_t phys_off, uint32_t len);

/// Reads/writes a 32-bit word through a mapped virtual address; returns false if unmapped.
bool OrbisMemWrite32(OrbisDmemState *st, uint64_t va, uint32_t val);
bool OrbisMemRead32(const OrbisDmemState *st, uint64_t va, uint32_t *val_out);

/// Initialises the 3-thread libSceUlt condition-variable state machine.
void OrbisUltReset(OrbisUltState *st);

/// Acquires the mutex on @p tid (returns 0 on lock, -1 if already held by another thread).
int32_t OrbisUltMutexLock(OrbisUltState *st, uint32_t tid);

/// Releases the mutex held by @p tid and wakes one mutex waiter if present.
int32_t OrbisUltMutexUnlock(OrbisUltState *st, uint32_t tid);

/// Enters or resumes libSceUlt condvar wait on @p tid.
/// Returns 0 when the wait finishes with the mutex held, or 1 if the thread blocked (phase 1 or 2).
int32_t OrbisUltCondWait(OrbisUltState *st, uint32_t tid);

/// Signals all threads currently blocked on the condition variable (broadcast).
void OrbisUltCondSignalAll(OrbisUltState *st);

/// Evaluates libkernel fcntl contract on standard fds (0, 1, 2) and invalid descriptors.
OrbisSysResult OrbisFcntl(int32_t fd, int32_t cmd, int32_t arg);

/// Evaluates libkernel cpuset_getaffinity contract.
OrbisSysResult OrbisCpusetGetAffinity(int32_t level, int32_t which, int64_t id, uint32_t setsize);

/// Evaluates deterministic process time counter for @p insns instructions.
uint64_t OrbisProcessTimeCounter(uint64_t insns);
