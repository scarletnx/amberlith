// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orbisref.h"

#include <string.h>

void OrbisDmemReset(OrbisDmemState *st) {
    memset(st, 0, sizeof(*st));
    st->next_va = 0x200000000ULL;
}

int32_t OrbisDmemAlloc(OrbisDmemState *st, uint32_t len, uint32_t align, uint32_t *off_out) {
    if (len == 0u || align == 0u || (align & (align - 1u)) != 0u) {
        return -ORBIS_ERR_EINVAL;
    }
    const uint32_t aligned = (st->dmem_allocated + (align - 1u)) & ~(align - 1u);
    if (aligned > ORBIS_DMEM_POOL_SIZE || len > ORBIS_DMEM_POOL_SIZE - aligned) {
        return -ORBIS_ERR_EINVAL;
    }
    st->dmem_allocated = aligned + len;
    *off_out = aligned;
    return 0;
}

static uint64_t AlignUp64(uint64_t v, uint64_t a) {
    return (v + (a - 1ULL)) & ~(a - 1ULL);
}

int32_t OrbisReserveVirtualRange(OrbisDmemState *st, uint32_t len, uint32_t align,
                                 uint64_t *va_out) {
    if (len == 0u || align == 0u || (align & (align - 1u)) != 0u) {
        return -ORBIS_ERR_EINVAL;
    }
    for (uint32_t i = 0; i < ORBIS_DMEM_MAX_MAPS; ++i) {
        if (!st->maps[i].active) {
            const uint64_t va = AlignUp64(st->next_va, align);
            st->next_va = va + len;
            st->maps[i].active = true;
            st->maps[i].reserved_only = true;
            st->maps[i].va = va;
            st->maps[i].phys_off = 0u;
            st->maps[i].len = len;
            *va_out = va;
            return 0;
        }
    }
    return -ORBIS_ERR_EINVAL;
}

int32_t OrbisMapDirectMemory(OrbisDmemState *st, uint64_t *va_inout, uint32_t len, uint32_t flags,
                             uint32_t phys_off) {
    if (len == 0u || phys_off > ORBIS_DMEM_POOL_SIZE || len > ORBIS_DMEM_POOL_SIZE - phys_off) {
        return -ORBIS_ERR_EINVAL;
    }
    if ((flags & ORBIS_MAP_FIXED) != 0u) {
        const uint64_t target = *va_inout;
        for (uint32_t i = 0; i < ORBIS_DMEM_MAX_MAPS; ++i) {
            if (st->maps[i].active && st->maps[i].reserved_only && st->maps[i].va == target &&
                st->maps[i].len == len) {
                st->maps[i].reserved_only = false;
                st->maps[i].phys_off = phys_off;
                return 0;
            }
        }
        return -ORBIS_ERR_EINVAL;
    }
    for (uint32_t i = 0; i < ORBIS_DMEM_MAX_MAPS; ++i) {
        if (!st->maps[i].active) {
            const uint64_t va = AlignUp64(st->next_va, 0x4000u);
            st->next_va = va + len;
            st->maps[i].active = true;
            st->maps[i].reserved_only = false;
            st->maps[i].va = va;
            st->maps[i].phys_off = phys_off;
            st->maps[i].len = len;
            *va_inout = va;
            return 0;
        }
    }
    return -ORBIS_ERR_EINVAL;
}

int32_t OrbisMunmap(OrbisDmemState *st, uint64_t va, uint32_t len) {
    for (uint32_t i = 0; i < ORBIS_DMEM_MAX_MAPS; ++i) {
        if (st->maps[i].active && st->maps[i].va == va && st->maps[i].len == len) {
            st->maps[i].active = false;
            st->maps[i].reserved_only = false;
            return 0;
        }
    }
    return -ORBIS_ERR_EINVAL;
}

int32_t OrbisReleaseDirectMemory(OrbisDmemState *st, uint32_t phys_off, uint32_t len) {
    if (len == 0u || phys_off > ORBIS_DMEM_POOL_SIZE || len > ORBIS_DMEM_POOL_SIZE - phys_off) {
        return -ORBIS_ERR_EINVAL;
    }
    memset(&st->dmem[phys_off], 0, len);
    return 0;
}

static bool ResolveDmem(const OrbisDmemState *st, uint64_t va, uint32_t width, uint32_t *off_out) {
    for (uint32_t i = 0; i < ORBIS_DMEM_MAX_MAPS; ++i) {
        const OrbisVma *m = &st->maps[i];
        if (!m->active || m->reserved_only) {
            continue;
        }
        if (va >= m->va && va - m->va < m->len && width <= m->len - (uint32_t)(va - m->va)) {
            *off_out = m->phys_off + (uint32_t)(va - m->va);
            return true;
        }
    }
    return false;
}

bool OrbisMemWrite32(OrbisDmemState *st, uint64_t va, uint32_t val) {
    uint32_t off = 0u;
    if (!ResolveDmem(st, va, 4u, &off)) {
        return false;
    }
    st->dmem[off + 0u] = (uint8_t)(val & 0xFFu);
    st->dmem[off + 1u] = (uint8_t)((val >> 8) & 0xFFu);
    st->dmem[off + 2u] = (uint8_t)((val >> 16) & 0xFFu);
    st->dmem[off + 3u] = (uint8_t)((val >> 24) & 0xFFu);
    return true;
}

bool OrbisMemRead32(const OrbisDmemState *st, uint64_t va, uint32_t *val_out) {
    uint32_t off = 0u;
    if (!ResolveDmem(st, va, 4u, &off)) {
        return false;
    }
    *val_out = (uint32_t)st->dmem[off + 0u] | ((uint32_t)st->dmem[off + 1u] << 8) |
               ((uint32_t)st->dmem[off + 2u] << 16) | ((uint32_t)st->dmem[off + 3u] << 24);
    return true;
}

void OrbisUltReset(OrbisUltState *st) {
    memset(st, 0, sizeof(*st));
}

int32_t OrbisUltMutexLock(OrbisUltState *st, uint32_t tid) {
    if (tid >= ORBIS_ULT_THREADS) {
        return -ORBIS_ERR_EINVAL;
    }
    if (st->mutex_owner == 0u || st->mutex_owner == tid + 1u) {
        st->mutex_owner = tid + 1u;
        return 0;
    }
    return -1;
}

int32_t OrbisUltMutexUnlock(OrbisUltState *st, uint32_t tid) {
    if (tid >= ORBIS_ULT_THREADS || st->mutex_owner != tid + 1u) {
        return -ORBIS_ERR_EINVAL;
    }
    st->mutex_owner = 0u;
    for (uint32_t i = 0; i < ORBIS_ULT_THREADS; ++i) {
        if (st->state[i] == ORBIS_ULT_THR_BLOCKED && st->wait_kind[i] == ORBIS_ULT_WAIT_MUTEX) {
            st->state[i] = ORBIS_ULT_THR_RUN;
            st->wait_kind[i] = ORBIS_ULT_WAIT_NONE;
            if (st->mutex_waiters > 0u) {
                --st->mutex_waiters;
            }
            break;
        }
    }
    return 0;
}

static void UltSwitchNext(OrbisUltState *st) {
    for (uint32_t step = 1u; step <= ORBIS_ULT_THREADS; ++step) {
        const uint32_t next = (st->cur_thread + step) % ORBIS_ULT_THREADS;
        if (st->state[next] == ORBIS_ULT_THR_RUN) {
            st->cur_thread = next;
            return;
        }
    }
}

int32_t OrbisUltCondWait(OrbisUltState *st, uint32_t tid) {
    if (tid >= ORBIS_ULT_THREADS) {
        return -ORBIS_ERR_EINVAL;
    }
    st->cur_thread = tid;
    if (st->phase[tid] == 0u) {
        // Phase 0 -> 1: release mutex, mark *caller* tid in phase 1, block on condvar, then switch.
        if (st->mutex_owner != tid + 1u) {
            return -ORBIS_ERR_EINVAL;
        }
        st->mutex_owner = 0u;
        st->phase[tid] = 1u;
        st->state[tid] = ORBIS_ULT_THR_BLOCKED;
        st->wait_kind[tid] = ORBIS_ULT_WAIT_COND;
        ++st->cond_waiters;
        UltSwitchNext(st);
        return 1;
    }
    // Phase 1 or 2 resume: try to retake mutex; if held, mark *caller* tid in phase 2 and block.
    if (st->mutex_owner == 0u) {
        st->mutex_owner = tid + 1u;
        st->phase[tid] = 0u;
        st->wait_kind[tid] = ORBIS_ULT_WAIT_NONE;
        return 0;
    }
    st->phase[tid] = 2u;
    st->state[tid] = ORBIS_ULT_THR_BLOCKED;
    st->wait_kind[tid] = ORBIS_ULT_WAIT_MUTEX;
    ++st->mutex_waiters;
    UltSwitchNext(st);
    return 1;
}

void OrbisUltCondSignalAll(OrbisUltState *st) {
    for (uint32_t i = 0; i < ORBIS_ULT_THREADS; ++i) {
        if (st->state[i] == ORBIS_ULT_THR_BLOCKED && st->wait_kind[i] == ORBIS_ULT_WAIT_COND) {
            st->state[i] = ORBIS_ULT_THR_RUN;
            st->wait_kind[i] = ORBIS_ULT_WAIT_NONE;
            if (st->cond_waiters > 0u) {
                --st->cond_waiters;
            }
        }
    }
}

OrbisSysResult OrbisFcntl(int32_t fd, int32_t cmd, int32_t arg) {
    OrbisSysResult r = { -1, ORBIS_ERR_EINVAL, 0ULL, 0ULL };
    (void)arg;
    if (fd < 0 || fd > 2) {
        r.err = ORBIS_ERR_EBADF;
        return r;
    }
    switch (cmd) {
    case ORBIS_FCNTL_F_GETFD:
    case ORBIS_FCNTL_F_SETFD:
    case ORBIS_FCNTL_F_SETFL:
        r.ret = 0;
        r.err = 0;
        return r;
    case ORBIS_FCNTL_F_GETFL:
        r.ret = (fd == 0) ? 0 : 1; // O_RDONLY on stdin, O_WRONLY on stdout/stderr
        r.err = 0;
        return r;
    case ORBIS_FCNTL_F_DUPFD:
        r.ret = -1;
        r.err = ORBIS_ERR_ENOSYS;
        return r;
    default:
        r.ret = -1;
        r.err = ORBIS_ERR_EINVAL;
        return r;
    }
}

OrbisSysResult OrbisCpusetGetAffinity(int32_t level, int32_t which, int64_t id, uint32_t setsize) {
    OrbisSysResult r = { -1, ORBIS_ERR_EINVAL, 0ULL, 0ULL };
    if (level != ORBIS_CPU_LEVEL_WHICH) {
        r.err = ORBIS_ERR_EINVAL;
        return r;
    }
    if (which != ORBIS_CPU_WHICH_PID && which != ORBIS_CPU_WHICH_TID) {
        r.err = ORBIS_ERR_EINVAL;
        return r;
    }
    if (id != -1) {
        r.err = ORBIS_ERR_ESRCH;
        return r;
    }
    if (setsize != 16u) {
        r.err = (setsize < 16u) ? ORBIS_ERR_ERANGE : ORBIS_ERR_EINVAL;
        return r;
    }
    r.ret = 0;
    r.err = 0;
    r.mask_lo = ORBIS_CPU_MASK_7CORES;
    r.mask_hi = 0ULL;
    return r;
}

uint64_t OrbisProcessTimeCounter(uint64_t insns) {
    // 1.6 GHz counter, 1000 ticks per 1000 instructions in deterministic step mode.
    return insns;
}
