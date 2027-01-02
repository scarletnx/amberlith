// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stdint.h>

// Reference judges for PS Vita SceKernel HLE wait-phase isolation (delay, vblank, pad, touch)
// and lightweight mutex / lightweight condition-variable two-phase waits. Pure C11 with no
// hardware or host OS dependency.

#define VITAKERN_THREADS 3u
#define VITAKERN_THR_RUN 0u
#define VITAKERN_THR_BLOCKED 1u

typedef enum {
    VITAKERN_WAIT_NONE = 0,
    VITAKERN_WAIT_DELAY,
    VITAKERN_WAIT_VBLANK,
    VITAKERN_WAIT_PAD,
    VITAKERN_WAIT_TOUCH,
    VITAKERN_WAIT_LWMUTEX,
    VITAKERN_WAIT_LWCOND,
} VitaKernWaitKind;

typedef struct {
    uint32_t state[VITAKERN_THREADS];
    uint32_t phase[VITAKERN_THREADS];
    VitaKernWaitKind wait_kind[VITAKERN_THREADS];
    uint64_t wake_at[VITAKERN_THREADS];
    uint64_t clock_insns;
    uint32_t cur_thread;
    uint32_t lwmutex_owner; // 0 = free, 1..VITAKERN_THREADS = tid + 1
} VitaKernState;

/// Resets the 3-thread SceKernel state (thread 2 remains runnable as the idle peer).
void VitaKernReset(VitaKernState *st);

/// Enters or resumes a single-step blocking wait (delay, vblank, pad, touch) on @p tid.
/// Returns 1 while blocked in phase 1, or 0 once woken and completed (phase reset to 0).
int32_t VitaKernWaitOnce(VitaKernState *st, uint32_t tid, VitaKernWaitKind kind, uint64_t ticks);

/// Advances clock to wake all sleeping threads blocked on single-step waits.
void VitaKernWakeSleepers(VitaKernState *st);

/// Acquires the lightweight mutex on @p tid; returns 0 on success, -1 if held by another thread.
int32_t VitaKernLwMutexLock(VitaKernState *st, uint32_t tid);

/// Releases the lightweight mutex held by @p tid and wakes one lwmutex waiter if present.
int32_t VitaKernLwMutexUnlock(VitaKernState *st, uint32_t tid);

/// Enters or resumes a lightweight condition-variable wait on @p tid.
/// Returns 1 if blocked (phase 1 on lwcond, or phase 2 retaking lwmutex), 0 when complete.
int32_t VitaKernLwCondWait(VitaKernState *st, uint32_t tid);

/// Wakes all threads currently waiting on the lightweight condition variable.
void VitaKernLwCondBroadcast(VitaKernState *st);
