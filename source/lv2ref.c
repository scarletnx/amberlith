// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdio.h>
#include <string.h>

#include "lv2ref.h"

int64_t Lv2SignExtendReturn(uint32_t code) {
    return (int64_t)(int32_t)code;
}

static const struct {
    uint32_t code;
    const char *name;
} ERROR_NAMES[] = {
    { LV2_OK, "CELL_OK" },
    { LV2_EAGAIN, "CELL_EAGAIN" },
    { LV2_EINVAL, "CELL_EINVAL" },
    { LV2_ENOSYS, "CELL_ENOSYS" },
    { LV2_ENOMEM, "CELL_ENOMEM" },
    { LV2_ESRCH, "CELL_ESRCH" },
    { LV2_ENOENT, "CELL_ENOENT" },
    { LV2_ENOEXEC, "CELL_ENOEXEC" },
    { LV2_EDEADLK, "CELL_EDEADLK" },
    { LV2_EPERM, "CELL_EPERM" },
    { LV2_EBUSY, "CELL_EBUSY" },
    { LV2_ETIMEDOUT, "CELL_ETIMEDOUT" },
    { LV2_EABORT, "CELL_EABORT" },
    { LV2_EFAULT, "CELL_EFAULT" },
    { LV2_ENOCHILD, "CELL_ENOCHILD" },
    { LV2_ESTAT, "CELL_ESTAT" },
    { LV2_EALIGN, "CELL_EALIGN" },
    { LV2_EKRESOURCE, "CELL_EKRESOURCE" },
    { LV2_ECANCELED, "CELL_ECANCELED" },
    { LV2_EEXIST, "CELL_EEXIST" },
    { LV2_EISCONN, "CELL_EISCONN" },
    { LV2_ENOTCONN, "CELL_ENOTCONN" },
};

const char *Lv2ErrorName(uint32_t code) {
    for (size_t i = 0; i < sizeof(ERROR_NAMES) / sizeof(ERROR_NAMES[0]);
         ++i) {
        if (ERROR_NAMES[i].code == code) {
            return ERROR_NAMES[i].name;
        }
    }
    return NULL;
}

void Lv2ErrorDescribe(uint32_t code, char *out, uint32_t size) {
    const char *const name = Lv2ErrorName(code);
    if (name == NULL) {
        snprintf(out, size, "0x%08x", (unsigned)code);
    } else if (code == LV2_OK) {
        snprintf(out, size, "%s", name);
    } else {
        snprintf(out, size, "%s (0x%08x)", name, (unsigned)code);
    }
}

static const Lv2SyscallDesc SYSCALLS[] = {
    { 22u, "_sys_process_exit", 3u },
    { 41u, "_sys_ppu_thread_exit", 1u },
    { 44u, "sys_ppu_thread_join", 2u },
    { 49u, "sys_ppu_thread_get_stack_information", 1u },
    { 52u, "_sys_ppu_thread_create", 8u },
    { 53u, "sys_ppu_thread_start", 1u },
    { 57u, "sys_ppu_thread_recover_page_fault", 1u },
    { 58u, "sys_ppu_thread_get_page_fault_context", 2u },
    { 82u, "sys_event_flag_create", 3u },
    { 83u, "sys_event_flag_destroy", 1u },
    { 85u, "sys_event_flag_wait", 5u },
    { 86u, "sys_event_flag_trywait", 4u },
    { 87u, "sys_event_flag_set", 2u },
    { 90u, "sys_semaphore_create", 4u },
    { 91u, "sys_semaphore_destroy", 1u },
    { 92u, "sys_semaphore_wait", 2u },
    { 93u, "sys_semaphore_trywait", 1u },
    { 94u, "sys_semaphore_post", 2u },
    { 95u, "_sys_lwmutex_create", 5u },
    { 96u, "_sys_lwmutex_destroy", 1u },
    { 97u, "_sys_lwmutex_lock", 2u },
    { 98u, "_sys_lwmutex_unlock", 1u },
    { 99u, "_sys_lwmutex_trylock", 1u },
    { 100u, "sys_mutex_create", 2u },
    { 101u, "sys_mutex_destroy", 1u },
    { 102u, "sys_mutex_lock", 2u },
    { 103u, "sys_mutex_trylock", 1u },
    { 104u, "sys_mutex_unlock", 1u },
    { 105u, "sys_cond_create", 3u },
    { 106u, "sys_cond_destroy", 1u },
    { 107u, "sys_cond_wait", 2u },
    { 108u, "sys_cond_signal", 1u },
    { 109u, "sys_cond_signal_all", 1u },
    { 110u, "sys_cond_signal_to", 2u },
    { 111u, "_sys_lwcond_create", 4u },
    { 112u, "_sys_lwcond_destroy", 1u },
    { 113u, "_sys_lwcond_queue_wait", 3u },
    { 114u, "sys_semaphore_get_value", 2u },
    { 115u, "_sys_lwcond_signal", 4u },
    { 116u, "_sys_lwcond_signal_all", 2u },
    { 117u, "_sys_lwmutex_unlock2", 1u },
    { 118u, "sys_event_flag_clear", 2u },
    { 120u, "sys_rwlock_create", 2u },
    { 121u, "sys_rwlock_destroy", 1u },
    { 122u, "sys_rwlock_rlock", 2u },
    { 123u, "sys_rwlock_tryrlock", 1u },
    { 124u, "sys_rwlock_runlock", 1u },
    { 125u, "sys_rwlock_wlock", 2u },
    { 126u, "sys_rwlock_trywlock", 1u },
    { 127u, "sys_rwlock_wunlock", 1u },
    { 128u, "sys_event_queue_create", 4u },
    { 129u, "sys_event_queue_destroy", 2u },
    { 130u, "sys_event_queue_receive", 3u },
    { 132u, "sys_event_flag_cancel", 2u },
    { 134u, "sys_event_port_create", 3u },
    { 136u, "sys_event_port_connect_local", 2u },
    { 138u, "sys_event_port_send", 4u },
    { 139u, "sys_event_flag_get", 2u },
    { 141u, "sys_timer_usleep", 1u },
    { 144u, "sys_time_get_timezone", 2u },
    { 145u, "sys_time_get_current_time", 2u },
    { 147u, "sys_time_get_timebase_frequency", 0u },
    { 148u, "_sys_rwlock_trywlock", 1u },
    { 165u, "sys_spu_thread_get_exit_status", 2u },
    { 169u, "sys_spu_initialize", 2u },
    { 170u, "sys_spu_thread_group_create", 4u },
    { 171u, "sys_spu_thread_group_destroy", 1u },
    { 172u, "sys_spu_thread_initialize", 6u },
    { 173u, "sys_spu_thread_group_start", 1u },
    { 177u, "sys_spu_thread_group_terminate", 2u },
    { 178u, "sys_spu_thread_group_join", 3u },
    { 184u, "sys_spu_thread_write_snr", 3u },
    { 190u, "sys_spu_thread_write_spu_mb", 2u },
    { 327u, "sys_mmapper_enable_page_fault_notification", 2u },
    { 329u, "sys_mmapper_free_shared_memory", 1u },
    { 330u, "sys_mmapper_allocate_address", 4u },
    { 331u, "sys_mmapper_free_address", 1u },
    { 332u, "sys_mmapper_allocate_shared_memory", 4u },
    { 334u, "sys_mmapper_map_shared_memory", 3u },
    { 335u, "sys_mmapper_unmap_shared_memory", 2u },
    { 337u, "sys_mmapper_search_and_map", 4u },
    { 348u, "sys_memory_allocate", 3u },
    { 349u, "sys_memory_free", 1u },
    { 351u, "sys_memory_get_page_attribute", 2u },
    { 352u, "sys_memory_get_user_memory_size", 1u },
};

const Lv2SyscallDesc *Lv2SyscallByNumber(uint32_t number) {
    for (size_t i = 0; i < sizeof(SYSCALLS) / sizeof(SYSCALLS[0]); ++i) {
        if (SYSCALLS[i].number == number) {
            return &SYSCALLS[i];
        }
    }
    return NULL;
}

const Lv2SyscallDesc *Lv2SyscallByName(const char *name) {
    if (name == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < sizeof(SYSCALLS) / sizeof(SYSCALLS[0]); ++i) {
        if (strcmp(SYSCALLS[i].name, name) == 0) {
            return &SYSCALLS[i];
        }
    }
    return NULL;
}

uint32_t Lv2SyscallCount(void) {
    return (uint32_t)(sizeof(SYSCALLS) / sizeof(SYSCALLS[0]));
}

uint32_t Lv2SyscallCheckReturn(uint32_t number, uint8_t args,
                               int64_t raw_r3) {
    const Lv2SyscallDesc *const desc = Lv2SyscallByNumber(number);
    if (desc == NULL) {
        return raw_r3 == Lv2SignExtendReturn(LV2_ENOSYS) ? LV2_OK
                                                         : LV2_EINVAL;
    }
    if (args != desc->args) {
        return LV2_EINVAL;
    }
    const uint32_t low = (uint32_t)raw_r3;
    if (raw_r3 != Lv2SignExtendReturn(low)) {
        return LV2_EINVAL;
    }
    return low;
}

static bool SyncProtocolValid(uint32_t protocol, bool allow_inherit) {
    if (protocol == LV2_SYNC_FIFO || protocol == LV2_SYNC_PRIORITY) {
        return true;
    }
    return allow_inherit && protocol == LV2_SYNC_PRIORITY_INHERIT;
}

uint32_t Lv2MutexCreate(Lv2Mutex *m, uint32_t protocol,
                        uint32_t recursive_flag) {
    if (m == NULL) {
        return LV2_EFAULT;
    }
    if (!SyncProtocolValid(protocol, true) ||
        (recursive_flag != LV2_SYNC_RECURSIVE &&
         recursive_flag != LV2_SYNC_NOT_RECURSIVE)) {
        return LV2_EINVAL;
    }
    m->alive = true;
    m->protocol = protocol;
    m->recursive = (recursive_flag == LV2_SYNC_RECURSIVE);
    m->owner = 0u;
    m->depth = 0u;
    return LV2_OK;
}

uint32_t Lv2MutexLock(Lv2Mutex *m, uint32_t tid, bool trylock) {
    if (m == NULL || !m->alive) {
        return LV2_ESRCH;
    }
    if (tid == 0u) {
        return LV2_EINVAL;
    }
    if (m->depth == 0u) {
        m->owner = tid;
        m->depth = 1u;
        return LV2_OK;
    }
    if (m->owner == tid) {
        if (!m->recursive) {
            return trylock ? LV2_EBUSY : LV2_EDEADLK;
        }
        m->depth++;
        return LV2_OK;
    }
    return LV2_EBUSY;
}

uint32_t Lv2MutexUnlock(Lv2Mutex *m, uint32_t tid) {
    if (m == NULL || !m->alive) {
        return LV2_ESRCH;
    }
    if (m->depth == 0u || m->owner != tid) {
        return LV2_EPERM;
    }
    m->depth--;
    if (m->depth == 0u) {
        m->owner = 0u;
    }
    return LV2_OK;
}

uint32_t Lv2MutexDestroy(Lv2Mutex *m) {
    if (m == NULL || !m->alive) {
        return LV2_ESRCH;
    }
    if (m->depth != 0u) {
        return LV2_EBUSY;
    }
    m->alive = false;
    return LV2_OK;
}

uint32_t Lv2CondCreate(Lv2Cond *c, Lv2Mutex *m) {
    if (c == NULL) {
        return LV2_EFAULT;
    }
    if (m == NULL || !m->alive) {
        return LV2_ESRCH;
    }
    c->alive = true;
    c->mutex = m;
    c->waiters = 0u;
    c->signaled = 0u;
    return LV2_OK;
}

uint32_t Lv2CondWait(Lv2Cond *c, uint32_t tid, bool timed_out) {
    if (c == NULL || !c->alive || c->mutex == NULL || !c->mutex->alive) {
        return LV2_ESRCH;
    }
    if (c->mutex->depth == 0u || c->mutex->owner != tid) {
        return LV2_EPERM;
    }
    const uint32_t saved_depth = c->mutex->depth;
    c->mutex->owner = 0u;
    c->mutex->depth = 0u;
    c->waiters++;
    uint32_t res = LV2_OK;
    if (c->signaled > 0u) {
        c->signaled--;
    } else if (timed_out) {
        res = LV2_ETIMEDOUT;
    }
    c->waiters--;
    c->mutex->owner = tid;
    c->mutex->depth = saved_depth;
    return res;
}

uint32_t Lv2CondSignal(Lv2Cond *c, bool all) {
    if (c == NULL || !c->alive) {
        return LV2_ESRCH;
    }
    if (all) {
        c->signaled = c->waiters > 0u ? c->waiters : 1u;
    } else {
        c->signaled++;
    }
    return LV2_OK;
}

uint32_t Lv2CondDestroy(Lv2Cond *c) {
    if (c == NULL || !c->alive) {
        return LV2_ESRCH;
    }
    if (c->waiters != 0u) {
        return LV2_EBUSY;
    }
    c->alive = false;
    c->mutex = NULL;
    return LV2_OK;
}

uint32_t Lv2LwMutexCreate(Lv2LwMutex *m, uint32_t protocol,
                          uint32_t recursive_flag) {
    if (m == NULL) {
        return LV2_EFAULT;
    }
    if (!SyncProtocolValid(protocol, false) ||
        (recursive_flag != LV2_SYNC_RECURSIVE &&
         recursive_flag != LV2_SYNC_NOT_RECURSIVE)) {
        return LV2_EINVAL;
    }
    m->alive = true;
    m->protocol = protocol;
    m->recursive = (recursive_flag == LV2_SYNC_RECURSIVE);
    m->owner = LV2_LWMUTEX_FREE;
    m->depth = 0u;
    m->waiters = 0u;
    return LV2_OK;
}

uint32_t Lv2LwMutexLock(Lv2LwMutex *m, uint32_t tid, bool trylock) {
    if (m == NULL || !m->alive || m->owner == LV2_LWMUTEX_DEAD) {
        return LV2_ESRCH;
    }
    if (tid == LV2_LWMUTEX_FREE || tid == LV2_LWMUTEX_DEAD ||
        tid == LV2_LWMUTEX_RESERVED) {
        return LV2_EINVAL;
    }
    if (m->owner == LV2_LWMUTEX_FREE) {
        m->owner = tid;
        m->depth = 1u;
        return LV2_OK;
    }
    if (m->owner == tid) {
        if (!m->recursive) {
            return trylock ? LV2_EBUSY : LV2_EDEADLK;
        }
        m->depth++;
        return LV2_OK;
    }
    return LV2_EBUSY;
}

uint32_t Lv2LwMutexUnlock(Lv2LwMutex *m, uint32_t tid) {
    if (m == NULL || !m->alive || m->owner == LV2_LWMUTEX_DEAD) {
        return LV2_ESRCH;
    }
    if (m->owner != tid || m->depth == 0u) {
        return LV2_EPERM;
    }
    m->depth--;
    if (m->depth == 0u) {
        m->owner = LV2_LWMUTEX_FREE;
    }
    return LV2_OK;
}

uint32_t Lv2LwMutexDestroy(Lv2LwMutex *m) {
    if (m == NULL || !m->alive) {
        return LV2_ESRCH;
    }
    if (m->owner != LV2_LWMUTEX_FREE || m->waiters != 0u) {
        return LV2_EBUSY;
    }
    m->alive = false;
    m->owner = LV2_LWMUTEX_DEAD;
    return LV2_OK;
}

uint32_t Lv2LwCondCreate(Lv2LwCond *c, Lv2LwMutex *m) {
    if (c == NULL) {
        return LV2_EFAULT;
    }
    if (m == NULL || !m->alive) {
        return LV2_ESRCH;
    }
    c->alive = true;
    c->mutex = m;
    c->waiters = 0u;
    c->signaled = 0u;
    return LV2_OK;
}

uint32_t Lv2LwCondWait(Lv2LwCond *c, uint32_t tid, bool timed_out) {
    if (c == NULL || !c->alive || c->mutex == NULL || !c->mutex->alive) {
        return LV2_ESRCH;
    }
    if (c->mutex->owner != tid || c->mutex->depth == 0u) {
        return LV2_EPERM;
    }
    const uint32_t saved_depth = c->mutex->depth;
    c->mutex->owner = LV2_LWMUTEX_FREE;
    c->mutex->depth = 0u;
    c->waiters++;
    uint32_t res = LV2_OK;
    if (c->signaled > 0u) {
        c->signaled--;
    } else if (timed_out) {
        res = LV2_ETIMEDOUT;
    }
    c->waiters--;
    c->mutex->owner = tid;
    c->mutex->depth = saved_depth;
    return res;
}

uint32_t Lv2LwCondSignal(Lv2LwCond *c, bool all) {
    if (c == NULL || !c->alive) {
        return LV2_ESRCH;
    }
    if (all) {
        c->signaled = c->waiters > 0u ? c->waiters : 1u;
    } else {
        c->signaled++;
    }
    return LV2_OK;
}

uint32_t Lv2LwCondDestroy(Lv2LwCond *c) {
    if (c == NULL || !c->alive) {
        return LV2_ESRCH;
    }
    if (c->waiters != 0u) {
        return LV2_EBUSY;
    }
    c->alive = false;
    c->mutex = NULL;
    return LV2_OK;
}

uint32_t Lv2SemaphoreCreate(Lv2Semaphore *s, int32_t initial,
                            int32_t max_value) {
    if (s == NULL) {
        return LV2_EFAULT;
    }
    if (max_value <= 0 || initial < 0 || initial > max_value) {
        return LV2_EINVAL;
    }
    s->alive = true;
    s->value = initial;
    s->max_value = max_value;
    s->waiters = 0u;
    return LV2_OK;
}

uint32_t Lv2SemaphoreWait(Lv2Semaphore *s, bool trywait,
                          bool timed_out) {
    if (s == NULL || !s->alive) {
        return LV2_ESRCH;
    }
    if (s->value > 0) {
        s->value--;
        return LV2_OK;
    }
    if (trywait) {
        return LV2_EBUSY;
    }
    return timed_out ? LV2_ETIMEDOUT : LV2_EBUSY;
}

uint32_t Lv2SemaphorePost(Lv2Semaphore *s, int32_t count) {
    if (s == NULL || !s->alive) {
        return LV2_ESRCH;
    }
    if (count <= 0) {
        return LV2_EINVAL;
    }
    if ((int64_t)s->value + (int64_t)count > (int64_t)s->max_value) {
        return LV2_EBUSY;
    }
    s->value += count;
    return LV2_OK;
}

uint32_t Lv2SemaphoreGetValue(const Lv2Semaphore *s, int32_t *out) {
    if (s == NULL || !s->alive) {
        return LV2_ESRCH;
    }
    if (out == NULL) {
        return LV2_EFAULT;
    }
    *out = s->value;
    return LV2_OK;
}

uint32_t Lv2SemaphoreDestroy(Lv2Semaphore *s) {
    if (s == NULL || !s->alive) {
        return LV2_ESRCH;
    }
    if (s->waiters != 0u) {
        return LV2_EBUSY;
    }
    s->alive = false;
    return LV2_OK;
}

uint32_t Lv2RwLockCreate(Lv2RwLock *rw, uint32_t protocol) {
    if (rw == NULL) {
        return LV2_EFAULT;
    }
    if (!SyncProtocolValid(protocol, false)) {
        return LV2_EINVAL;
    }
    rw->alive = true;
    rw->readers = 0u;
    rw->writer = 0u;
    return LV2_OK;
}

uint32_t Lv2RwLockRLock(Lv2RwLock *rw, uint32_t tid, bool trylock) {
    if (rw == NULL || !rw->alive) {
        return LV2_ESRCH;
    }
    if (tid == 0u) {
        return LV2_EINVAL;
    }
    if (rw->writer != 0u) {
        if (rw->writer == tid && !trylock) {
            return LV2_EDEADLK;
        }
        return LV2_EBUSY;
    }
    rw->readers++;
    return LV2_OK;
}

uint32_t Lv2RwLockRUnlock(Lv2RwLock *rw, uint32_t tid) {
    if (rw == NULL || !rw->alive) {
        return LV2_ESRCH;
    }
    if (tid == 0u || rw->readers == 0u) {
        return LV2_EPERM;
    }
    rw->readers--;
    return LV2_OK;
}

uint32_t Lv2RwLockWLock(Lv2RwLock *rw, uint32_t tid, bool trylock) {
    if (rw == NULL || !rw->alive) {
        return LV2_ESRCH;
    }
    if (tid == 0u) {
        return LV2_EINVAL;
    }
    if (rw->writer == tid) {
        return trylock ? LV2_EBUSY : LV2_EDEADLK;
    }
    if (rw->writer != 0u || rw->readers != 0u) {
        return LV2_EBUSY;
    }
    rw->writer = tid;
    return LV2_OK;
}

uint32_t Lv2RwLockWUnlock(Lv2RwLock *rw, uint32_t tid) {
    if (rw == NULL || !rw->alive) {
        return LV2_ESRCH;
    }
    if (rw->writer == 0u || rw->writer != tid) {
        return LV2_EPERM;
    }
    rw->writer = 0u;
    return LV2_OK;
}

uint32_t Lv2RwLockDestroy(Lv2RwLock *rw) {
    if (rw == NULL || !rw->alive) {
        return LV2_ESRCH;
    }
    if (rw->readers != 0u || rw->writer != 0u) {
        return LV2_EBUSY;
    }
    rw->alive = false;
    return LV2_OK;
}

uint32_t Lv2EventQueueCreate(Lv2EventQueue *q, uint32_t protocol,
                             uint32_t type, uint32_t size) {
    if (q == NULL) {
        return LV2_EFAULT;
    }
    if (!SyncProtocolValid(protocol, false) ||
        (type != LV2_EQUEUE_PPU && type != LV2_EQUEUE_SPU) ||
        size == 0u || size > LV2_EQUEUE_SIZE_MAX) {
        return LV2_EINVAL;
    }
    q->alive = true;
    q->protocol = protocol;
    q->type = type;
    q->capacity = size;
    q->head = 0u;
    q->count = 0u;
    q->connected_ports = 0u;
    return LV2_OK;
}

uint32_t Lv2EventQueueReceive(Lv2EventQueue *q, Lv2Event *out) {
    if (q == NULL || !q->alive) {
        return LV2_ESRCH;
    }
    if (out == NULL) {
        return LV2_EFAULT;
    }
    if (q->count == 0u) {
        return LV2_ETIMEDOUT;
    }
    *out = q->items[q->head];
    q->head = (q->head + 1u) % q->capacity;
    q->count--;
    return LV2_OK;
}

uint32_t Lv2EventQueueDestroy(Lv2EventQueue *q, uint32_t mode) {
    if (q == NULL || !q->alive) {
        return LV2_ESRCH;
    }
    if (mode != 0u && mode != LV2_EQUEUE_DESTROY_FORCE) {
        return LV2_EINVAL;
    }
    if (mode == 0u && (q->count != 0u || q->connected_ports != 0u)) {
        return LV2_EBUSY;
    }
    q->alive = false;
    return LV2_OK;
}

uint32_t Lv2EventPortCreate(Lv2EventPort *p, uint64_t name) {
    if (p == NULL) {
        return LV2_EFAULT;
    }
    p->alive = true;
    p->name = name;
    p->queue = NULL;
    return LV2_OK;
}

uint32_t Lv2EventPortConnect(Lv2EventPort *p, Lv2EventQueue *q) {
    if (p == NULL || !p->alive || q == NULL || !q->alive) {
        return LV2_ESRCH;
    }
    if (p->queue != NULL) {
        return LV2_EISCONN;
    }
    p->queue = q;
    q->connected_ports++;
    return LV2_OK;
}

uint32_t Lv2EventPortDisconnect(Lv2EventPort *p) {
    if (p == NULL || !p->alive) {
        return LV2_ESRCH;
    }
    if (p->queue == NULL) {
        return LV2_ENOTCONN;
    }
    if (p->queue->connected_ports > 0u) {
        p->queue->connected_ports--;
    }
    p->queue = NULL;
    return LV2_OK;
}

uint32_t Lv2EventPortSend(Lv2EventPort *p, uint64_t d1, uint64_t d2,
                          uint64_t d3) {
    if (p == NULL || !p->alive) {
        return LV2_ESRCH;
    }
    if (p->queue == NULL || !p->queue->alive) {
        return LV2_ENOTCONN;
    }
    Lv2EventQueue *const q = p->queue;
    if (q->count >= q->capacity) {
        return LV2_EBUSY;
    }
    const uint32_t tail = (q->head + q->count) % q->capacity;
    q->items[tail].source = p->name;
    q->items[tail].data1 = d1;
    q->items[tail].data2 = d2;
    q->items[tail].data3 = d3;
    q->count++;
    return LV2_OK;
}

uint32_t Lv2EventPortDestroy(Lv2EventPort *p) {
    if (p == NULL || !p->alive) {
        return LV2_ESRCH;
    }
    if (p->queue != NULL) {
        return LV2_EISCONN;
    }
    p->alive = false;
    return LV2_OK;
}

uint32_t Lv2EventFlagCreate(Lv2EventFlag *f, uint64_t init) {
    if (f == NULL) {
        return LV2_EFAULT;
    }
    f->alive = true;
    f->bits = init;
    return LV2_OK;
}

uint32_t Lv2EventFlagSet(Lv2EventFlag *f, uint64_t bitptn) {
    if (f == NULL || !f->alive) {
        return LV2_ESRCH;
    }
    f->bits |= bitptn;
    return LV2_OK;
}

uint32_t Lv2EventFlagClear(Lv2EventFlag *f, uint64_t bitptn) {
    if (f == NULL || !f->alive) {
        return LV2_ESRCH;
    }
    f->bits &= bitptn;
    return LV2_OK;
}

uint32_t Lv2EventFlagTryWait(Lv2EventFlag *f, uint64_t bitptn,
                             uint32_t mode, uint64_t *result) {
    if (f == NULL || !f->alive) {
        return LV2_ESRCH;
    }
    const uint32_t match_mode =
        mode & (LV2_EFLAG_WAIT_AND | LV2_EFLAG_WAIT_OR);
    const uint32_t clear_mode =
        mode & (LV2_EFLAG_WAIT_CLEAR | LV2_EFLAG_WAIT_CLEAR_ALL);
    if ((match_mode != LV2_EFLAG_WAIT_AND &&
         match_mode != LV2_EFLAG_WAIT_OR) ||
        clear_mode == (LV2_EFLAG_WAIT_CLEAR | LV2_EFLAG_WAIT_CLEAR_ALL)) {
        return LV2_EINVAL;
    }
    const bool matched = match_mode == LV2_EFLAG_WAIT_AND
                             ? (f->bits & bitptn) == bitptn
                             : (f->bits & bitptn) != 0ull;
    if (!matched) {
        return LV2_EBUSY;
    }
    if (result != NULL) {
        *result = f->bits;
    }
    if (clear_mode == LV2_EFLAG_WAIT_CLEAR) {
        f->bits &= ~bitptn;
    } else if (clear_mode == LV2_EFLAG_WAIT_CLEAR_ALL) {
        f->bits = 0ull;
    }
    return LV2_OK;
}

uint32_t Lv2EventFlagGet(const Lv2EventFlag *f, uint64_t *out) {
    if (f == NULL || !f->alive) {
        return LV2_ESRCH;
    }
    if (out == NULL) {
        return LV2_EFAULT;
    }
    *out = f->bits;
    return LV2_OK;
}

uint32_t Lv2EventFlagDestroy(Lv2EventFlag *f) {
    if (f == NULL || !f->alive) {
        return LV2_ESRCH;
    }
    f->alive = false;
    return LV2_OK;
}

uint32_t Lv2MmapperFaultSpec(const Lv2FaultRequest *req,
                             bool *failed_before) {
    if (failed_before != NULL) {
        *failed_before = false;
    }
    if (req == NULL) {
        return LV2_EINVAL;
    }
    if (req->page != LV2_PAGE_SIZE_1M && req->page != LV2_PAGE_SIZE_64K) {
        if (failed_before != NULL) {
            *failed_before = true;
        }
        return LV2_EINVAL;
    }
    /* On PS3 4.92, sys_mmapper_allocate_address rejects SPU fault-allow
       unless the low two SPU access-right bits are non-zero. */
    if (req->spu_allow && (req->rights & 3u) == 0u) {
        if (failed_before != NULL) {
            *failed_before = true;
        }
        return LV2_EINVAL;
    }
    /* sys_mmapper_enable_page_fault_notification rejects an area that
       SPUs can enter (low 2 bits set, or rights==0 meaning any) unless
       LV2_PF_SPU_ALLOW (0x10000) was set on allocate_address. */
    if (((req->rights & 3u) != 0u || (req->rights & 0xFFu) == 0u) &&
        !req->spu_allow) {
        return LV2_EINVAL;
    }
    return LV2_OK;
}

uint32_t Lv2MmapperFaultEdge(uint32_t area_base, uint32_t start_addr,
                             bool queue_valid, bool already_watched) {
    if (area_base == 0u || start_addr != area_base ||
        (area_base & (LV2_AREA_UNIT - 1u)) != 0u) {
        return LV2_EINVAL;
    }
    if (!queue_valid) {
        return LV2_ESRCH;
    }
    if (already_watched) {
        return LV2_EBUSY;
    }
    return LV2_OK;
}

uint32_t Lv2PageFaultContextCheck(bool thread_exists, bool faulted,
                                  uint32_t ctxt_addr) {
    if (!thread_exists) {
        return LV2_ESRCH;
    }
    if (!faulted) {
        return LV2_EINVAL;
    }
    if (ctxt_addr == 0u) {
        return LV2_EFAULT;
    }
    return LV2_OK;
}

uint32_t Lv2PageFaultRecoverCheck(bool thread_exists, bool faulted) {
    if (!thread_exists) {
        return LV2_ESRCH;
    }
    if (!faulted) {
        return LV2_EINVAL;
    }
    return LV2_OK;
}

bool Lv2LazyAccountingOk(uint32_t free_before, uint32_t free_after,
                         uint32_t touches, uint32_t page_bytes) {
    if (free_after > free_before || page_bytes == 0u) {
        return false;
    }
    const uint64_t used = (uint64_t)(free_before - free_after);
    const uint64_t limit = (uint64_t)touches * 2ull * (uint64_t)page_bytes;
    return used <= limit;
}

uint32_t Lv2SpuInitializeCheck(uint32_t max_usable, uint32_t max_raw) {
    if (max_raw > LV2_SPU_MAX_RAW ||
        max_usable + max_raw > LV2_SPU_MAX_USABLE) {
        return LV2_EINVAL;
    }
    return LV2_OK;
}

uint32_t Lv2SpuGroupCreate(Lv2SpuGroup *g, uint32_t slot, uint32_t num,
                           uint32_t prio) {
    if (g == NULL) {
        return LV2_EFAULT;
    }
    if (num == 0u || num > LV2_SPU_MAX_USABLE ||
        prio < LV2_SPU_GROUP_PRIO_MIN || prio > LV2_SPU_GROUP_PRIO_MAX) {
        return LV2_EINVAL;
    }
    g->id = LV2_SPU_GROUP_ID_BASE + slot * 0x100u;
    g->state = LV2_SPUG_NOT_INITIALIZED;
    g->num = num;
    g->initialized_mask = 0u;
    g->prio = prio;
    return LV2_OK;
}

uint32_t Lv2SpuThreadInit(Lv2SpuGroup *g, uint32_t spu_num) {
    if (g == NULL || g->state == LV2_SPUG_FREE) {
        return LV2_ESRCH;
    }
    if (spu_num >= g->num) {
        return LV2_EINVAL;
    }
    if (g->state == LV2_SPUG_RUNNING) {
        return LV2_EBUSY;
    }
    const uint32_t bit = 1u << spu_num;
    if ((g->initialized_mask & bit) != 0u) {
        return LV2_EBUSY;
    }
    g->initialized_mask |= bit;
    const uint32_t all = (1u << g->num) - 1u;
    if (g->initialized_mask == all) {
        g->state = LV2_SPUG_INITIALIZED;
    }
    return LV2_OK;
}

uint32_t Lv2SpuGroupStart(Lv2SpuGroup *g) {
    if (g == NULL || g->state == LV2_SPUG_FREE) {
        return LV2_ESRCH;
    }
    if (g->state != LV2_SPUG_INITIALIZED) {
        return LV2_ESTAT;
    }
    g->state = LV2_SPUG_RUNNING;
    return LV2_OK;
}

uint32_t Lv2SpuGroupTerminate(Lv2SpuGroup *g) {
    if (g == NULL || g->state == LV2_SPUG_FREE) {
        return LV2_ESRCH;
    }
    if (g->state != LV2_SPUG_RUNNING) {
        return LV2_ESTAT;
    }
    g->state = LV2_SPUG_INITIALIZED;
    return LV2_OK;
}

uint32_t Lv2SpuGroupJoin(Lv2SpuGroup *g) {
    if (g == NULL || g->state == LV2_SPUG_FREE) {
        return LV2_ESRCH;
    }
    if (g->state == LV2_SPUG_NOT_INITIALIZED) {
        return LV2_ESTAT;
    }
    g->state = LV2_SPUG_INITIALIZED;
    return LV2_OK;
}

uint32_t Lv2SpuGroupDestroy(Lv2SpuGroup *g) {
    if (g == NULL || g->state == LV2_SPUG_FREE) {
        return LV2_ESRCH;
    }
    if (g->state == LV2_SPUG_RUNNING) {
        return LV2_EBUSY;
    }
    g->state = LV2_SPUG_FREE;
    return LV2_OK;
}

uint32_t Lv2SpuTargetAddr(uint32_t index, uint32_t count, bool ring) {
    if (count == 0u || index >= count) {
        return 0u;
    }
    const uint32_t next =
        ring ? (index + 1u) % count : (index == 0u ? count - 1u : index - 1u);
    if (!ring && next == 0u) {
        return 0u;
    }
    return LV2_SPU_LS_MMIO_BASE + next * LV2_SPU_LS_MMIO_STRIDE;
}

uint32_t Lv2SpuExpectedExitStatus(uint32_t index, uint32_t count,
                                  bool ring) {
    if (count == 0u || index >= count) {
        return 0u;
    }
    if (ring) {
        return (1u << index) + (1u << ((index + count - 1u) % count));
    }
    uint32_t want = 1u;
    if (index > 0u) {
        for (uint32_t k = index; k < count; ++k) {
            want += 1u << k;
        }
    }
    return want;
}

bool Lv2JudgeSpuStatuses(const uint32_t *got, uint32_t count, bool ring,
                         uint32_t *first_bad) {
    if (got == NULL || count == 0u || count > LV2_SPU_MAX_USABLE) {
        if (first_bad != NULL) {
            *first_bad = 0u;
        }
        return false;
    }
    for (uint32_t i = 0u; i < count; ++i) {
        if (got[i] != Lv2SpuExpectedExitStatus(i, count, ring)) {
            if (first_bad != NULL) {
                *first_bad = i;
            }
            return false;
        }
    }
    return true;
}

uint32_t Lv2PpuThreadCreate(Lv2PpuThread *t, uint32_t prio,
                            uint32_t stack_size, uint64_t flags) {
    if (t == NULL) {
        return LV2_EFAULT;
    }
    if (prio > LV2_PPU_PRIO_MAX || stack_size < LV2_PPU_STACK_MIN ||
        stack_size > LV2_PPU_STACK_MAX || (stack_size & 0xFFFu) != 0u) {
        return LV2_EINVAL;
    }
    t->alive = true;
    t->joinable = (flags & LV2_PPU_THREAD_JOINABLE) != 0ull;
    t->joined = false;
    t->exited = false;
    t->prio = prio;
    t->stack_size = stack_size;
    t->exit_code = 0ull;
    return LV2_OK;
}

uint32_t Lv2PpuThreadJoin(Lv2PpuThread *t, uint64_t *exit_code) {
    if (t == NULL || !t->alive) {
        return LV2_ESRCH;
    }
    if (!t->joinable || t->joined) {
        return LV2_EINVAL;
    }
    t->joined = true;
    t->exited = true;
    if (exit_code != NULL) {
        *exit_code = t->exit_code;
    }
    return LV2_OK;
}

uint32_t Lv2PpuTlsErrnoAddr(uint32_t r13) {
    return r13 - LV2_PPU_TLS_TP_BIAS + LV2_PPU_TLS_ERRNO_OFF;
}

bool Lv2TimebaseMonotonic(const uint64_t *samples, uint32_t count) {
    if (samples == NULL || count == 0u) {
        return false;
    }
    for (uint32_t i = 1u; i < count; ++i) {
        if (samples[i] < samples[i - 1u]) {
            return false;
        }
    }
    return true;
}

bool Lv2SleepWithinBound(uint64_t requested_us, uint64_t elapsed_us) {
    return elapsed_us >= requested_us &&
           elapsed_us < requested_us + LV2_SLEEP_SLACK_US;
}
