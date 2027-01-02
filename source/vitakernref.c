// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "vitakernref.h"

#include <string.h>

static void VitaSwitchNext(VitaKernState *st) {
    for (uint32_t step = 1u; step <= VITAKERN_THREADS; ++step) {
        const uint32_t next = (st->cur_thread + step) % VITAKERN_THREADS;
        if (st->state[next] == VITAKERN_THR_RUN) {
            st->cur_thread = next;
            return;
        }
    }
}

void VitaKernReset(VitaKernState *st) {
    memset(st, 0, sizeof(*st));
}

int32_t VitaKernWaitOnce(VitaKernState *st, uint32_t tid, VitaKernWaitKind kind, uint64_t ticks) {
    if (tid >= VITAKERN_THREADS || kind == VITAKERN_WAIT_NONE) {
        return -1;
    }
    st->cur_thread = tid;
    if (st->phase[tid] == 0u) {
        // Record phase 1 on the *calling* thread before switching away to another runnable thread.
        st->phase[tid] = 1u;
        st->state[tid] = VITAKERN_THR_BLOCKED;
        st->wait_kind[tid] = kind;
        st->wake_at[tid] = st->clock_insns + ticks;
        VitaSwitchNext(st);
        return 1;
    }
    st->phase[tid] = 0u;
    st->wait_kind[tid] = VITAKERN_WAIT_NONE;
    st->wake_at[tid] = 0ULL;
    return 0;
}

void VitaKernWakeSleepers(VitaKernState *st) {
    uint64_t max_wake = st->clock_insns;
    for (uint32_t i = 0; i < VITAKERN_THREADS; ++i) {
        if (st->state[i] == VITAKERN_THR_BLOCKED && st->wake_at[i] > max_wake) {
            max_wake = st->wake_at[i];
        }
    }
    st->clock_insns = max_wake;
    for (uint32_t i = 0; i < VITAKERN_THREADS; ++i) {
        if (st->state[i] == VITAKERN_THR_BLOCKED &&
            (st->wait_kind[i] == VITAKERN_WAIT_DELAY || st->wait_kind[i] == VITAKERN_WAIT_VBLANK ||
             st->wait_kind[i] == VITAKERN_WAIT_PAD || st->wait_kind[i] == VITAKERN_WAIT_TOUCH) &&
            st->clock_insns >= st->wake_at[i]) {
            st->state[i] = VITAKERN_THR_RUN;
            st->wait_kind[i] = VITAKERN_WAIT_NONE;
        }
    }
}

int32_t VitaKernLwMutexLock(VitaKernState *st, uint32_t tid) {
    if (tid >= VITAKERN_THREADS) {
        return -1;
    }
    if (st->lwmutex_owner == 0u || st->lwmutex_owner == tid + 1u) {
        st->lwmutex_owner = tid + 1u;
        return 0;
    }
    return -1;
}

int32_t VitaKernLwMutexUnlock(VitaKernState *st, uint32_t tid) {
    if (tid >= VITAKERN_THREADS || st->lwmutex_owner != tid + 1u) {
        return -1;
    }
    st->lwmutex_owner = 0u;
    for (uint32_t i = 0; i < VITAKERN_THREADS; ++i) {
        if (st->state[i] == VITAKERN_THR_BLOCKED && st->wait_kind[i] == VITAKERN_WAIT_LWMUTEX) {
            st->state[i] = VITAKERN_THR_RUN;
            st->wait_kind[i] = VITAKERN_WAIT_NONE;
            break;
        }
    }
    return 0;
}

int32_t VitaKernLwCondWait(VitaKernState *st, uint32_t tid) {
    if (tid >= VITAKERN_THREADS) {
        return -1;
    }
    st->cur_thread = tid;
    if (st->phase[tid] == 0u) {
        if (st->lwmutex_owner != tid + 1u) {
            return -1;
        }
        st->lwmutex_owner = 0u;
        st->phase[tid] = 1u;
        st->state[tid] = VITAKERN_THR_BLOCKED;
        st->wait_kind[tid] = VITAKERN_WAIT_LWCOND;
        VitaSwitchNext(st);
        return 1;
    }
    if (st->lwmutex_owner == 0u) {
        st->lwmutex_owner = tid + 1u;
        st->phase[tid] = 0u;
        st->wait_kind[tid] = VITAKERN_WAIT_NONE;
        return 0;
    }
    st->phase[tid] = 2u;
    st->state[tid] = VITAKERN_THR_BLOCKED;
    st->wait_kind[tid] = VITAKERN_WAIT_LWMUTEX;
    VitaSwitchNext(st);
    return 1;
}

void VitaKernLwCondBroadcast(VitaKernState *st) {
    for (uint32_t i = 0; i < VITAKERN_THREADS; ++i) {
        if (st->state[i] == VITAKERN_THR_BLOCKED && st->wait_kind[i] == VITAKERN_WAIT_LWCOND) {
            st->state[i] = VITAKERN_THR_RUN;
            st->wait_kind[i] = VITAKERN_WAIT_NONE;
        }
    }
}
