// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The PS3's lv2 suite (docs/families/Kernel.md, docs/PS3.md "Its cores"): lv2's synchronisation
// objects between the PPU's two hardware threads, through its own calls, not PSL1GHT's pthreads
// over them. A mutex keeps both threads' increments whole and says busy to a try while the other
// holds it; a condition variable hands each of a producer's items to its consumer in order; a
// semaphore counts the posts a waiter takes; an event queue brings each of the other thread's
// events, its data whole, in the order they were sent. Each case runs its two threads through
// CoresRun, and the mode word deterministic, one thread of one core, skips them all: their
// question is the second thread. Every lv2 wait has a time limit, so a machine that never runs
// the other thread fails, never hangs; an lv2 call that refuses is said with its code.

#include <ppu-lv2.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/cond.h>
#include <sys/event_queue.h>
#include <sys/mutex.h>
#include <sys/sem.h>
#include <sys/systime.h>
#include <sys/thread.h>

#include "check.h"
#include "cores.h"
#include "lv2.h"
#include "ps3lv2ref.h"
#include "report.h"
#include "reservation.h"

static const char *const SUITE = "lv2";

/// The increments each thread adds under the mutex, the items the condition variable, the
/// semaphore and the event queue carry, and the most an lv2 wait waits, in microseconds.
#define LV2_ADDS 20000u
#define LV2_ITEMS 2000u
#define LV2_WAIT_US 2000000ull
/// lv2's busy (CELL_EBUSY): a try on a mutex another thread holds, a semaphore at nought, a send
/// to a full queue
#define LV2_EBUSY 0x8001000Au

/// The lv2 calls the cases make, by what a refusal names
typedef enum {
    LV2_NONE,
    LV2_MUTEX_CREATE,
    LV2_MUTEX_LOCK,
    LV2_MUTEX_UNLOCK,
    LV2_MUTEX_DESTROY,
    LV2_COND_CREATE,
    LV2_COND_WAIT,
    LV2_COND_SIGNAL,
    LV2_COND_DESTROY,
    LV2_SEM_CREATE,
    LV2_SEM_POST,
    LV2_SEM_WAIT,
    LV2_SEM_GET_VALUE,
    LV2_SEM_DESTROY,
    LV2_QUEUE_CREATE,
    LV2_PORT_CREATE,
    LV2_PORT_CONNECT,
    LV2_PORT_SEND,
    LV2_QUEUE_RECEIVE,
    LV2_PORT_DISCONNECT,
    LV2_PORT_DESTROY,
    LV2_QUEUE_DESTROY,
    LV2_CALLS,
} Lv2Call;

static const char *const CALL_NAMES[LV2_CALLS] = {
    "calls",
    "sys_mutex_create",
    "sys_mutex_lock",
    "sys_mutex_unlock",
    "sys_mutex_destroy",
    "sys_cond_create",
    "sys_cond_wait",
    "sys_cond_signal",
    "sys_cond_destroy",
    "sys_semaphore_create",
    "sys_semaphore_post",
    "sys_semaphore_wait",
    "sys_semaphore_get_value",
    "sys_semaphore_destroy",
    "sys_event_queue_create",
    "sys_event_port_create",
    "sys_event_port_connect_local",
    "sys_event_port_send",
    "sys_event_queue_receive",
    "sys_event_port_disconnect",
    "sys_event_port_destroy",
    "sys_event_queue_destroy",
};

static struct {
    sys_mutex_t mutex;
    sys_cond_t cond;
    sys_sem_t sem;
    sys_event_queue_t queue;
    sys_event_port_t port;
    /// What the threads share, under the mutex where they change it after they start
    volatile uint32_t counter;
    volatile uint32_t slot;
    volatile uint32_t full;
    volatile uint32_t step;
    /// The first lv2 call that refused, and what it said, one a thread
    Lv2Call refused[2];
    uint32_t code[2];
    uint32_t wrong[2];
    uint32_t busy;
    /// Whether each thread's wait for the other came, in the mutex's try
    uint32_t waited[2];
    /// The increments each thread made, in the mutex's count
    uint32_t made[2];
    /// The time base's ticks in the wait's limit, from lv2 before a case's threads start
    uint64_t wait_ticks;
} g_lv2;

/// lv2's answer @p code to @p call on thread @p part, kept when it is the thread's first refusal
/// -> whether it took (0).
static bool Took(uint32_t part, Lv2Call call, s32 code) {
    if (code != 0 && g_lv2.refused[part] == LV2_NONE) {
        g_lv2.refused[part] = call;
        g_lv2.code[part] = (uint32_t)code;
    }
    return code == 0;
}

static void Clear(void) {
    g_lv2.counter = g_lv2.slot = g_lv2.full = g_lv2.step = 0;
    g_lv2.refused[0] = g_lv2.refused[1] = LV2_NONE;
    g_lv2.code[0] = g_lv2.code[1] = 0;
    g_lv2.wrong[0] = g_lv2.wrong[1] = 0;
    g_lv2.busy = 0;
    g_lv2.waited[0] = g_lv2.waited[1] = 0;
    g_lv2.made[0] = g_lv2.made[1] = 0;
}

/// What the threads' refusals were, for a line's detail: "none", or each call and its code.
static const char *Refusals(char *out, size_t size) {
    if (g_lv2.refused[0] == LV2_NONE && g_lv2.refused[1] == LV2_NONE) {
        return "no lv2 call refused";
    }
    snprintf(out, size, "thread 0's %s returned 0x%08x, thread 1's %s returned 0x%08x",
             CALL_NAMES[g_lv2.refused[0]], (unsigned)g_lv2.code[0], CALL_NAMES[g_lv2.refused[1]],
             (unsigned)g_lv2.code[1]);
    return out;
}

static bool Clean(void) {
    return g_lv2.refused[0] == LV2_NONE && g_lv2.refused[1] == LV2_NONE;
}

/// Waits until the step is @p step, the wait's limit at most -> whether it came.
static bool WaitStep(uint32_t step) {
    const uint64_t start = Ps3TimeBase();
    while (g_lv2.step != step) {
        if (Ps3TimeBase() - start > g_lv2.wait_ticks) {
            return false;
        }
    }
    return true;
}

/// Whether the run has the two threads a case asks for: under deterministic it has one, and the
/// case says so as asked.
static bool TwoThreads(const char *name) {
    if (CoresCount() >= 2u) {
        Clear();
        g_lv2.wait_ticks = sysGetTimebaseFrequency() * (LV2_WAIT_US / 1000000u);
        return true;
    }
    ReportSkip(SUITE, name, REPORT_REASON_ASKED,
               CoresDeterministic()
                   ? "the mode word deterministic asks for one thread of one core, and this case's "
                     "question is the PPU's second hardware thread"
                   : "this run spreads no work over a second thread, and this case's question is "
                     "the PPU's second hardware thread");
    return false;
}

static bool MakeMutex(void) {
    sys_mutex_attr_t attr = { 0 };
    attr.attr_protocol = SYS_MUTEX_PROTOCOL_FIFO;
    attr.attr_recursive = SYS_MUTEX_ATTR_NOT_RECURSIVE;
    attr.attr_pshared = SYS_MUTEX_ATTR_NOT_PSHARED;
    attr.attr_adaptive = SYS_MUTEX_ATTR_NOT_ADAPTIVE;
    memcpy(attr.name, "ambrmtx", 8u);
    return Took(0u, LV2_MUTEX_CREATE, sysMutexCreate(&g_lv2.mutex, &attr));
}

/// Each thread adds LV2_ADDS to the counter under the mutex, counting its own.
static void MutexAdds(uint32_t part, [[maybe_unused]] void *context) {
    for (uint32_t i = 0; i < LV2_ADDS; ++i) {
        if (!Took(part, LV2_MUTEX_LOCK, sysMutexLock(g_lv2.mutex, LV2_WAIT_US))) {
            return;
        }
        g_lv2.counter = g_lv2.counter + 1u;
        g_lv2.made[part] += 1u;
        if (!Took(part, LV2_MUTEX_UNLOCK, sysMutexUnlock(g_lv2.mutex))) {
            return;
        }
    }
}

/// Thread 1 locks the mutex and says so (step 1), then holds it until thread 0 has tried it (step
/// 2); thread 0 tries it once thread 1 holds it, and lets go of it should the try take it.
static void MutexTry(uint32_t part, [[maybe_unused]] void *context) {
    if (part == 1u) {
        if (!Took(1u, LV2_MUTEX_LOCK, sysMutexLock(g_lv2.mutex, LV2_WAIT_US))) {
            return;
        }
        g_lv2.step = 1;
        g_lv2.waited[1] = WaitStep(2u) ? 1u : 0u;
        (void)Took(1u, LV2_MUTEX_UNLOCK, sysMutexUnlock(g_lv2.mutex));
    } else {
        g_lv2.waited[0] = WaitStep(1u) ? 1u : 0u;
        if (g_lv2.waited[0] != 0u) {
            g_lv2.busy = (uint32_t)sysMutexTryLock(g_lv2.mutex);
            if (g_lv2.busy == 0u) {
                (void)Took(0u, LV2_MUTEX_UNLOCK, sysMutexUnlock(g_lv2.mutex));
            }
        }
        g_lv2.step = 2;
    }
}

static void Mutex(void) {
    static const char *const NAME =
        "a mutex keeps both threads' increments whole, and a try while the other holds it is busy";
    if (!ReportStart(SUITE, NAME) || !TwoThreads(NAME)) {
        return;
    }
    if (MakeMutex()) {
        (void)CoresRun(2u, MutexAdds, nullptr);
        (void)CoresRun(2u, MutexTry, nullptr);
        (void)Took(0u, LV2_MUTEX_DESTROY, sysMutexDestroy(g_lv2.mutex));
    }
    char said[200];
    const bool waited = g_lv2.waited[0] != 0u && g_lv2.waited[1] != 0u;
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               Clean() && waited && g_lv2.counter == 2u * LV2_ADDS && g_lv2.busy == LV2_EBUSY,
               "the counter is %u, of the %u two threads' %u increments make (thread 0 made %u, thread "
               "1 %u); %s 0x%08x, EBUSY being 0x%08x; %s",
               (unsigned)g_lv2.counter, (unsigned)(2u * LV2_ADDS), (unsigned)LV2_ADDS,
               (unsigned)g_lv2.made[0], (unsigned)g_lv2.made[1],
               waited ? "the try while the other held the mutex returned"
                      : "a thread waited past 2 s for the other, which never answered; the try returned",
               (unsigned)g_lv2.busy, LV2_EBUSY, Refusals(said, sizeof(said)));
}

/// Thread 0 puts items 1 to LV2_ITEMS in a one-item slot, each when the slot is empty; thread 1
/// takes each when it is full. Both wait on the one condition variable, under the mutex.
static void Handoff(uint32_t part, [[maybe_unused]] void *context) {
    for (uint32_t item = 1; item <= LV2_ITEMS; ++item) {
        if (!Took(part, LV2_MUTEX_LOCK, sysMutexLock(g_lv2.mutex, LV2_WAIT_US))) {
            return;
        }
        const uint32_t wanted = part == 0u ? 0u : 1u;
        while (g_lv2.full != wanted) {
            if (!Took(part, LV2_COND_WAIT, sysCondWait(g_lv2.cond, LV2_WAIT_US))) {
                (void)sysMutexUnlock(g_lv2.mutex);
                return;
            }
        }
        if (part == 0u) {
            g_lv2.slot = item;
            g_lv2.full = 1;
        } else {
            g_lv2.wrong[1] += g_lv2.slot != item ? 1u : 0u;
            g_lv2.full = 0;
        }
        (void)Took(part, LV2_COND_SIGNAL, sysCondSignal(g_lv2.cond));
        if (!Took(part, LV2_MUTEX_UNLOCK, sysMutexUnlock(g_lv2.mutex))) {
            return;
        }
    }
}

static void Condition(void) {
    static const char *const NAME =
        "a condition variable hands each of a producer's items to its consumer, in order";
    if (!ReportStart(SUITE, NAME) || !TwoThreads(NAME)) {
        return;
    }
    if (MakeMutex()) {
        sys_cond_attr_t attr = { 0 };
        attr.attr_pshared = SYS_COND_ATTR_PSHARED;
        memcpy(attr.name, "ambrcnd", 8u);
        if (Took(0u, LV2_COND_CREATE, sysCondCreate(&g_lv2.cond, g_lv2.mutex, &attr))) {
            (void)CoresRun(2u, Handoff, nullptr);
            (void)Took(0u, LV2_COND_DESTROY, sysCondDestroy(g_lv2.cond));
        }
        (void)Took(0u, LV2_MUTEX_DESTROY, sysMutexDestroy(g_lv2.mutex));
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               Clean() && g_lv2.wrong[1] == 0u,
               "of %u items the consumer took %u that were not the next; %s", (unsigned)LV2_ITEMS,
               (unsigned)g_lv2.wrong[1], Refusals(said, sizeof(said)));
}

/// Thread 0 posts the semaphore LV2_ITEMS times; thread 1 waits on it as many times.
static void Posts(uint32_t part, [[maybe_unused]] void *context) {
    for (uint32_t item = 0; item < LV2_ITEMS; ++item) {
        if (part == 0u) {
            if (!Took(0u, LV2_SEM_POST, sysSemPost(g_lv2.sem, 1))) {
                return;
            }
        } else {
            if (!Took(1u, LV2_SEM_WAIT, sysSemWait(g_lv2.sem, LV2_WAIT_US))) {
                return;
            }
            g_lv2.counter = g_lv2.counter + 1u;
        }
    }
}

static void Semaphore(void) {
    static const char *const NAME =
        "a semaphore counts the other thread's posts, a wait takes one, and a try at nought is busy";
    if (!ReportStart(SUITE, NAME) || !TwoThreads(NAME)) {
        return;
    }
    sys_sem_attr_t attr = { 0 };
    attr.attr_protocol = SYS_SEM_ATTR_PROTOCOL;
    attr.attr_pshared = SYS_SEM_ATTR_PSHARED;
    memcpy(attr.name, "ambrsem", 8u);
    s32 value = -1;
    if (Took(0u, LV2_SEM_CREATE, sysSemCreate(&g_lv2.sem, &attr, 0, (s32)LV2_ITEMS))) {
        (void)CoresRun(2u, Posts, nullptr);
        (void)Took(0u, LV2_SEM_GET_VALUE, sysSemGetValue(g_lv2.sem, &value));
        g_lv2.busy = (uint32_t)sysSemTryWait(g_lv2.sem);
        (void)Took(0u, LV2_SEM_DESTROY, sysSemDestroy(g_lv2.sem));
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               Clean() &&
                   g_lv2.counter == LV2_ITEMS && value == 0 && g_lv2.busy == LV2_EBUSY,
               "the waiter took %u of %u posts, the value after is %d (nought wanted), a try then "
               "returned 0x%08x, EBUSY being 0x%08x; %s",
               (unsigned)g_lv2.counter, (unsigned)LV2_ITEMS, (int)value, (unsigned)g_lv2.busy,
               LV2_EBUSY, Refusals(said, sizeof(said)));
}

/// Thread 0 sends LV2_ITEMS events through its port, each with data that names it three ways;
/// thread 1 receives them from the queue.
static void Events(uint32_t part, [[maybe_unused]] void *context) {
    for (uint32_t item = 1; item <= LV2_ITEMS; ++item) {
        if (part == 0u) {
            // A full queue says busy: the send is tried again while the receiver takes, up to the
            // wait's limit
            const uint64_t start = Ps3TimeBase();
            s32 sent;
            while ((uint32_t)(sent = sysEventPortSend(g_lv2.port, item, ~(u64)item,
                                                      (u64)item * 0x10001ull)) == LV2_EBUSY &&
                   Ps3TimeBase() - start <= g_lv2.wait_ticks) {
                (void)sysThreadYield();
            }
            if (!Took(0u, LV2_PORT_SEND, sent)) {
                return;
            }
        } else {
            sys_event_t event = { 0 };
            if (!Took(1u, LV2_QUEUE_RECEIVE,
                      sysEventQueueReceive(g_lv2.queue, &event, LV2_WAIT_US))) {
                return;
            }
            const bool whole = event.data_1 == item && event.data_2 == ~(u64)item &&
                               event.data_3 == (u64)item * 0x10001ull;
            g_lv2.wrong[1] += whole ? 0u : 1u;
            g_lv2.counter = g_lv2.counter + 1u;
        }
    }
}

static void EventQueue(void) {
    static const char *const NAME =
        "an event queue brings each of the other thread's events, its data whole, in order";
    if (!ReportStart(SUITE, NAME) || !TwoThreads(NAME)) {
        return;
    }
    sys_event_queue_attr_t attr = { 0 };
    attr.attr_protocol = SYS_EVENT_QUEUE_FIFO;
    attr.type = SYS_EVENT_QUEUE_PPU;
    memcpy(attr.name, "ambrevq", 8u);
    if (Took(0u, LV2_QUEUE_CREATE,
             sysEventQueueCreate(&g_lv2.queue, &attr, SYS_EVENT_QUEUE_KEY_LOCAL, 127))) {
        if (Took(0u, LV2_PORT_CREATE,
                 sysEventPortCreate(&g_lv2.port, SYS_EVENT_PORT_LOCAL, SYS_EVENT_PORT_NO_NAME))) {
            if (Took(0u, LV2_PORT_CONNECT,
                     sysEventPortConnectLocal(g_lv2.port, g_lv2.queue))) {
                (void)CoresRun(2u, Events, nullptr);
                (void)Took(0u, LV2_PORT_DISCONNECT, sysEventPortDisconnect(g_lv2.port));
            }
            (void)Took(0u, LV2_PORT_DESTROY, sysEventPortDestroy(g_lv2.port));
        }
        (void)Took(0u, LV2_QUEUE_DESTROY, sysEventQueueDestroy(g_lv2.queue, 0));
    }
    char said[200];
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               Clean() &&
                   g_lv2.counter == LV2_ITEMS && g_lv2.wrong[1] == 0u,
               "the receiver took %u of %u events, %u of them not the next or not whole; %s",
               (unsigned)g_lv2.counter, (unsigned)LV2_ITEMS, (unsigned)g_lv2.wrong[1],
               Refusals(said, sizeof(said)));
}

// PSL1GHT's lv2syscall macros declare the registers they use, so each call has a function to itself.
static void MemStats(void *stats) {
    lv2syscall1(352, (u64)(uintptr_t)stats);
}

static uint32_t MemAllocate(u64 size, u64 flags, u32 *address) {
    lv2syscall3(348, size, flags, (u64)(uintptr_t)address);
    return_to_user_prog(uint32_t);
}

static uint32_t MemFree(u32 address) {
    lv2syscall1(349, address);
    return_to_user_prog(uint32_t);
}

static uint64_t TimebaseHz(void) {
    lv2syscall0(147);
    return_to_user_prog(uint64_t);
}

static void MemoryBudgetAndErrors(void) {
    static const char *const NAME =
        "sys_memory_allocate enforces page alignment and flags, tracks user memory budget, and refuses double free";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    struct {
        u32 total;
        u32 available;
    } info_before = { 0 }, info_after_alloc = { 0 }, info_after_free = { 0 };
    u32 addr_1m = 0u;
    u32 addr_64k = 0u;
    u32 addr_err = 0u;
    Ps3Lv2MemObserved obs = { 0 };

    MemStats(&info_before);
    obs.avail_before = info_before.available;
    obs.alloc_1m_res = MemAllocate(PS3_LV2_ALLOC_1M, 0x400u, &addr_1m);
    obs.alloc_64k_res = MemAllocate(PS3_LV2_ALLOC_64K, 0x200u, &addr_64k);
    obs.alloc_misaligned_res =
        MemAllocate(PS3_LV2_ALLOC_64K, 0x400u, &addr_err);
    obs.alloc_bad_flags_res =
        MemAllocate(PS3_LV2_ALLOC_1M, 0x800u, &addr_err);
    MemStats(&info_after_alloc);
    obs.avail_after_alloc = info_after_alloc.available;

    obs.free_1m_res = obs.alloc_1m_res == PS3_LV2_OK ? MemFree(addr_1m) : PS3_LV2_EINVAL;
    obs.double_free_res =
        obs.alloc_1m_res == PS3_LV2_OK ? MemFree(addr_1m) : PS3_LV2_OK;
    obs.free_64k_res = obs.alloc_64k_res == PS3_LV2_OK ? MemFree(addr_64k) : PS3_LV2_EINVAL;
    MemStats(&info_after_free);
    obs.avail_after_free = info_after_free.available;
    obs.timebase_hz = TimebaseHz();

    char said[160];
    const bool ok = Ps3JudgeLv2Mem(&obs, said, sizeof(said));
    CHECK_TRUE_FROM(SUITE, NAME, CHECK_EXACT, REPORT_FROM_SPEC, ok, "%s", said);
}

void RunPs3Lv2(void) {
    Mutex();
    Condition();
    Semaphore();
    EventQueue();
    MemoryBudgetAndErrors();
}
