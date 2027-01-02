// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../lv2ref.h"
#include "../report.h"
#include "tests.h"

// The PS3 LV2 kernel specification reference and judges
// (source/lv2ref.c): error codes and PPC64 sign extension, syscall ABI
// table, mutex/cond/lwmutex/lwcond/semaphore/rwlock/event-queue/
// event-flag state machines, the 96-row PS3 4.92 mmapper page-fault
// notification matrix, SPU group lifecycle and chain/ring exit-status
// expectations, and PPU thread / TLS / timebase rules.

static const char *const SUITE = "reference";

static void CheckErrorsAndSyscalls(void) {
    char ok_buf[48], busy_buf[48], unk_buf[48];
    Lv2ErrorDescribe(LV2_OK, ok_buf, sizeof(ok_buf));
    Lv2ErrorDescribe(LV2_EBUSY, busy_buf, sizeof(busy_buf));
    Lv2ErrorDescribe(0x80019999u, unk_buf, sizeof(unk_buf));

    const bool errs =
        Lv2SignExtendReturn(LV2_OK) == 0 &&
        (uint64_t)Lv2SignExtendReturn(LV2_EBUSY) == 0xFFFFFFFF8001000Aull &&
        (uint64_t)Lv2SignExtendReturn(LV2_EINVAL) == 0xFFFFFFFF80010002ull &&
        strcmp(ok_buf, "CELL_OK") == 0 &&
        strcmp(busy_buf, "CELL_EBUSY (0x8001000a)") == 0 &&
        strcmp(unk_buf, "0x80019999") == 0 &&
        Lv2ErrorName(0x80019999u) == NULL;

    const Lv2SyscallDesc *const sc_m = Lv2SyscallByNumber(100u);
    const Lv2SyscallDesc *const sc_pf =
        Lv2SyscallByName("sys_mmapper_enable_page_fault_notification");
    const Lv2SyscallDesc *const sc_spu =
        Lv2SyscallByName("sys_spu_thread_initialize");
    const Lv2SyscallDesc *const sc_tb = Lv2SyscallByNumber(147u);

    const bool abi =
        Lv2SyscallCount() >= 80u && sc_m != NULL &&
        strcmp(sc_m->name, "sys_mutex_create") == 0 && sc_m->args == 2u &&
        sc_pf != NULL && sc_pf->number == 327u && sc_pf->args == 2u &&
        sc_spu != NULL && sc_spu->number == 172u && sc_spu->args == 6u &&
        sc_tb != NULL && sc_tb->args == 0u &&
        Lv2SyscallByNumber(999u) == NULL &&
        Lv2SyscallCheckReturn(100u, 2u, 0) == LV2_OK &&
        Lv2SyscallCheckReturn(100u, 2u, Lv2SignExtendReturn(LV2_EBUSY)) ==
            LV2_EBUSY &&
        Lv2SyscallCheckReturn(100u, 1u, 0) == LV2_EINVAL &&
        Lv2SyscallCheckReturn(100u, 2u, (int64_t)0x8001000Au) == LV2_EINVAL &&
        Lv2SyscallCheckReturn(999u, 0u, Lv2SignExtendReturn(LV2_ENOSYS)) ==
            LV2_OK;

    CHECK_TRUE(SUITE,
               "lv2: error codes, sign extension, and syscall ABI table "
               "match the console's kernel",
               CHECK_NONE, errs && abi, "errs=%d abi=%d count=%u",
               (int)errs, (int)abi, (unsigned)Lv2SyscallCount());
}

static void CheckMutex(void) {
    Lv2Mutex m = { 0 };
    const bool bad_attr =
        Lv2MutexCreate(&m, 99u, LV2_SYNC_NOT_RECURSIVE) == LV2_EINVAL &&
        Lv2MutexCreate(&m, LV2_SYNC_PRIORITY, 0x30u) == LV2_EINVAL;

    const bool nonrec =
        Lv2MutexCreate(&m, LV2_SYNC_PRIORITY, LV2_SYNC_NOT_RECURSIVE) ==
            LV2_OK &&
        Lv2MutexLock(&m, 1u, false) == LV2_OK &&
        Lv2MutexLock(&m, 1u, false) == LV2_EDEADLK &&
        Lv2MutexLock(&m, 1u, true) == LV2_EBUSY &&
        Lv2MutexLock(&m, 2u, true) == LV2_EBUSY &&
        Lv2MutexUnlock(&m, 2u) == LV2_EPERM &&
        Lv2MutexDestroy(&m) == LV2_EBUSY &&
        Lv2MutexUnlock(&m, 1u) == LV2_OK &&
        Lv2MutexUnlock(&m, 1u) == LV2_EPERM &&
        Lv2MutexDestroy(&m) == LV2_OK &&
        Lv2MutexLock(&m, 1u, false) == LV2_ESRCH;

    const bool rec =
        Lv2MutexCreate(&m, LV2_SYNC_PRIORITY_INHERIT, LV2_SYNC_RECURSIVE) ==
            LV2_OK &&
        Lv2MutexLock(&m, 7u, false) == LV2_OK &&
        Lv2MutexLock(&m, 7u, false) == LV2_OK && m.depth == 2u &&
        Lv2MutexUnlock(&m, 7u) == LV2_OK && m.depth == 1u &&
        Lv2MutexDestroy(&m) == LV2_EBUSY &&
        Lv2MutexUnlock(&m, 7u) == LV2_OK && m.depth == 0u &&
        Lv2MutexDestroy(&m) == LV2_OK;

    CHECK_TRUE(SUITE,
               "lv2: mutex lock, recursion, deadlock, permission, and busy "
               "rules hold",
               CHECK_NONE, bad_attr && nonrec && rec,
               "bad_attr=%d nonrec=%d rec=%d", (int)bad_attr, (int)nonrec,
               (int)rec);
}

static void CheckCond(void) {
    Lv2Mutex m = { 0 };
    Lv2Cond c = { 0 };
    const bool ok =
        Lv2MutexCreate(&m, LV2_SYNC_PRIORITY, LV2_SYNC_NOT_RECURSIVE) ==
            LV2_OK &&
        Lv2CondCreate(&c, &m) == LV2_OK &&
        Lv2CondWait(&c, 1u, false) == LV2_EPERM &&
        Lv2MutexLock(&m, 1u, false) == LV2_OK &&
        Lv2CondWait(&c, 2u, false) == LV2_EPERM &&
        Lv2CondWait(&c, 1u, true) == LV2_ETIMEDOUT &&
        m.owner == 1u && m.depth == 1u &&
        Lv2CondSignal(&c, false) == LV2_OK &&
        Lv2CondWait(&c, 1u, true) == LV2_OK &&
        m.owner == 1u && m.depth == 1u &&
        Lv2MutexUnlock(&m, 1u) == LV2_OK &&
        Lv2CondDestroy(&c) == LV2_OK &&
        Lv2CondSignal(&c, false) == LV2_ESRCH &&
        Lv2MutexDestroy(&m) == LV2_OK;

    CHECK_TRUE(SUITE,
               "lv2: cond wait releases the mutex, times out holding it, "
               "and orders handoffs",
               CHECK_NONE, ok, "ok=%d", (int)ok);
}

static void CheckLwSync(void) {
    Lv2LwMutex lm = { 0 };
    Lv2LwCond lc = { 0 };
    const bool ok =
        Lv2LwMutexCreate(&lm, LV2_SYNC_PRIORITY_INHERIT,
                         LV2_SYNC_NOT_RECURSIVE) == LV2_EINVAL &&
        Lv2LwMutexCreate(&lm, LV2_SYNC_PRIORITY, LV2_SYNC_NOT_RECURSIVE) ==
            LV2_OK &&
        lm.owner == LV2_LWMUTEX_FREE &&
        Lv2LwMutexLock(&lm, LV2_LWMUTEX_FREE, false) == LV2_EINVAL &&
        Lv2LwMutexLock(&lm, 10u, false) == LV2_OK &&
        Lv2LwMutexLock(&lm, 10u, false) == LV2_EDEADLK &&
        Lv2LwMutexLock(&lm, 11u, true) == LV2_EBUSY &&
        Lv2LwMutexUnlock(&lm, 11u) == LV2_EPERM &&
        Lv2LwMutexDestroy(&lm) == LV2_EBUSY &&
        Lv2LwCondCreate(&lc, &lm) == LV2_OK &&
        Lv2LwCondWait(&lc, 11u, false) == LV2_EPERM &&
        Lv2LwCondWait(&lc, 10u, true) == LV2_ETIMEDOUT &&
        lm.owner == 10u &&
        Lv2LwCondSignal(&lc, true) == LV2_OK &&
        Lv2LwCondWait(&lc, 10u, true) == LV2_OK &&
        Lv2LwMutexUnlock(&lm, 10u) == LV2_OK &&
        lm.owner == LV2_LWMUTEX_FREE &&
        Lv2LwCondDestroy(&lc) == LV2_OK &&
        Lv2LwMutexDestroy(&lm) == LV2_OK &&
        lm.owner == LV2_LWMUTEX_DEAD &&
        Lv2LwMutexLock(&lm, 10u, false) == LV2_ESRCH;

    CHECK_TRUE(SUITE,
               "lv2: lwmutex sentinels, ownership, and lwcond wait and "
               "signal rules hold",
               CHECK_NONE, ok, "ok=%d owner=0x%08x", (int)ok,
               (unsigned)lm.owner);
}

static void CheckSemaphore(void) {
    Lv2Semaphore s = { 0 };
    int32_t val = -1;
    const bool ok =
        Lv2SemaphoreCreate(&s, 2, 1) == LV2_EINVAL &&
        Lv2SemaphoreCreate(&s, -1, 4) == LV2_EINVAL &&
        Lv2SemaphoreCreate(&s, 0, 0) == LV2_EINVAL &&
        Lv2SemaphoreCreate(&s, 1, 3) == LV2_OK &&
        Lv2SemaphoreGetValue(&s, &val) == LV2_OK && val == 1 &&
        Lv2SemaphorePost(&s, 0) == LV2_EINVAL &&
        Lv2SemaphorePost(&s, 3) == LV2_EBUSY &&
        Lv2SemaphorePost(&s, 2) == LV2_OK &&
        Lv2SemaphoreGetValue(&s, &val) == LV2_OK && val == 3 &&
        Lv2SemaphoreWait(&s, true, false) == LV2_OK &&
        Lv2SemaphoreWait(&s, true, false) == LV2_OK &&
        Lv2SemaphoreWait(&s, true, false) == LV2_OK &&
        Lv2SemaphoreWait(&s, true, false) == LV2_EBUSY &&
        Lv2SemaphoreWait(&s, false, true) == LV2_ETIMEDOUT &&
        Lv2SemaphoreDestroy(&s) == LV2_OK &&
        Lv2SemaphoreGetValue(&s, &val) == LV2_ESRCH;

    CHECK_TRUE(SUITE,
               "lv2: semaphore counts, bounds, trywait, and destroy checks "
               "hold",
               CHECK_NONE, ok, "ok=%d val=%d", (int)ok, (int)val);
}

static void CheckRwLock(void) {
    Lv2RwLock rw = { 0 };
    const bool ok =
        Lv2RwLockCreate(&rw, LV2_SYNC_PRIORITY_INHERIT) == LV2_EINVAL &&
        Lv2RwLockCreate(&rw, LV2_SYNC_FIFO) == LV2_OK &&
        Lv2RwLockRLock(&rw, 1u, false) == LV2_OK &&
        Lv2RwLockRLock(&rw, 2u, false) == LV2_OK && rw.readers == 2u &&
        Lv2RwLockWLock(&rw, 3u, true) == LV2_EBUSY &&
        Lv2RwLockDestroy(&rw) == LV2_EBUSY &&
        Lv2RwLockRUnlock(&rw, 1u) == LV2_OK &&
        Lv2RwLockRUnlock(&rw, 2u) == LV2_OK &&
        Lv2RwLockRUnlock(&rw, 2u) == LV2_EPERM &&
        Lv2RwLockWLock(&rw, 3u, false) == LV2_OK &&
        Lv2RwLockWLock(&rw, 3u, false) == LV2_EDEADLK &&
        Lv2RwLockRLock(&rw, 3u, false) == LV2_EDEADLK &&
        Lv2RwLockRLock(&rw, 4u, true) == LV2_EBUSY &&
        Lv2RwLockWUnlock(&rw, 4u) == LV2_EPERM &&
        Lv2RwLockWUnlock(&rw, 3u) == LV2_OK &&
        Lv2RwLockDestroy(&rw) == LV2_OK;

    CHECK_TRUE(SUITE,
               "lv2: rwlock shared readers, exclusive writers, deadlock, "
               "and unlock rules hold",
               CHECK_NONE, ok, "ok=%d", (int)ok);
}

static void CheckEventQueue(void) {
    Lv2EventQueue q = { 0 };
    Lv2EventPort p = { 0 };
    Lv2Event ev = { 0 };

    const bool bad =
        Lv2EventQueueCreate(&q, LV2_SYNC_FIFO, LV2_EQUEUE_PPU, 0u) ==
            LV2_EINVAL &&
        Lv2EventQueueCreate(&q, LV2_SYNC_FIFO, LV2_EQUEUE_PPU, 128u) ==
            LV2_EINVAL &&
        Lv2EventQueueCreate(&q, LV2_SYNC_FIFO, 9u, 4u) == LV2_EINVAL;

    const bool flow =
        Lv2EventQueueCreate(&q, LV2_SYNC_PRIORITY, LV2_EQUEUE_PPU, 2u) ==
            LV2_OK &&
        Lv2EventPortCreate(&p, 0xCAFEu) == LV2_OK &&
        Lv2EventPortSend(&p, 1u, 2u, 3u) == LV2_ENOTCONN &&
        Lv2EventPortConnect(&p, &q) == LV2_OK &&
        Lv2EventPortConnect(&p, &q) == LV2_EISCONN &&
        Lv2EventPortSend(&p, 10u, 20u, 30u) == LV2_OK &&
        Lv2EventPortSend(&p, 40u, 50u, 60u) == LV2_OK &&
        Lv2EventPortSend(&p, 70u, 80u, 90u) == LV2_EBUSY &&
        Lv2EventQueueReceive(&q, &ev) == LV2_OK &&
        ev.source == 0xCAFEu && ev.data1 == 10u && ev.data2 == 20u &&
        ev.data3 == 30u &&
        Lv2EventQueueReceive(&q, &ev) == LV2_OK &&
        ev.data1 == 40u && ev.data2 == 50u && ev.data3 == 60u &&
        Lv2EventQueueReceive(&q, &ev) == LV2_ETIMEDOUT &&
        Lv2EventQueueDestroy(&q, 0u) == LV2_EBUSY &&
        Lv2EventPortDestroy(&p) == LV2_EISCONN &&
        Lv2EventPortDisconnect(&p) == LV2_OK &&
        Lv2EventPortDestroy(&p) == LV2_OK &&
        Lv2EventQueueDestroy(&q, 0u) == LV2_OK;

    Lv2EventQueue q2 = { 0 };
    Lv2EventPort p2 = { 0 };
    const bool force_destroy =
        Lv2EventQueueCreate(&q2, LV2_SYNC_FIFO, LV2_EQUEUE_SPU, 4u) ==
            LV2_OK &&
        Lv2EventPortCreate(&p2, 1u) == LV2_OK &&
        Lv2EventPortConnect(&p2, &q2) == LV2_OK &&
        Lv2EventPortSend(&p2, 1u, 0u, 0u) == LV2_OK &&
        Lv2EventQueueDestroy(&q2, LV2_EQUEUE_DESTROY_FORCE) == LV2_OK &&
        Lv2EventPortSend(&p2, 2u, 0u, 0u) == LV2_ENOTCONN;

    CHECK_TRUE(SUITE,
               "lv2: event queue order, full send, port connection, and "
               "force destroy hold",
               CHECK_NONE, bad && flow && force_destroy,
               "bad=%d flow=%d force=%d", (int)bad, (int)flow,
               (int)force_destroy);
}

static void CheckEventFlag(void) {
    Lv2EventFlag f = { 0 };
    uint64_t got = 0ull, cur = 0ull;
    const bool ok =
        Lv2EventFlagCreate(&f, 0x05ull) == LV2_OK &&
        Lv2EventFlagTryWait(&f, 0x03ull, LV2_EFLAG_WAIT_AND, &got) ==
            LV2_EBUSY &&
        Lv2EventFlagTryWait(&f, 0x03ull,
                            LV2_EFLAG_WAIT_AND | LV2_EFLAG_WAIT_OR,
                            &got) == LV2_EINVAL &&
        Lv2EventFlagTryWait(&f, 0x03ull,
                            LV2_EFLAG_WAIT_OR | LV2_EFLAG_WAIT_CLEAR,
                            &got) == LV2_OK &&
        got == 0x05ull &&
        Lv2EventFlagGet(&f, &cur) == LV2_OK && cur == 0x04ull &&
        Lv2EventFlagSet(&f, 0x12ull) == LV2_OK &&
        Lv2EventFlagTryWait(&f, 0x16ull,
                            LV2_EFLAG_WAIT_AND | LV2_EFLAG_WAIT_CLEAR_ALL,
                            &got) == LV2_OK &&
        got == 0x16ull &&
        Lv2EventFlagGet(&f, &cur) == LV2_OK && cur == 0ull &&
        Lv2EventFlagSet(&f, 0xFFull) == LV2_OK &&
        Lv2EventFlagClear(&f, 0x0Full) == LV2_OK &&
        Lv2EventFlagGet(&f, &cur) == LV2_OK && cur == 0x0Full &&
        Lv2EventFlagDestroy(&f) == LV2_OK;

    CHECK_TRUE(SUITE,
               "lv2: event flag AND/OR matching and clear modes hold",
               CHECK_NONE, ok, "ok=%d cur=0x%llx", (int)ok,
               (unsigned long long)cur);
}

static void CheckMmapperPageFault(void) {
    static const uint32_t PAGES[2] = { LV2_PAGE_SIZE_1M, LV2_PAGE_SIZE_64K };
    static const uint32_t RIGHTS[4] = {
        LV2_ACCESS_RIGHT_ANY,
        LV2_ACCESS_RIGHT_PPU_BOTH,
        LV2_ACCESS_RIGHT_PPU_THR,
        LV2_ACCESS_RIGHT_NONE,
    };

    /* Sweep the exact 96-request PS3 4.92 console table from fault.c:
       36 accepted, 36 rejected at allocate_address, 24 rejected at 327. */
    uint32_t taken = 0u, before_fail = 0u, enable_fail = 0u;
    bool matrix_ok = true;
    for (uint32_t n = 0u; n < 96u; ++n) {
        Lv2FaultRequest req = { 0 };
        req.queue_kind = n % 3u;
        req.mapped = ((n / 3u) % 2u) == 0u;
        req.spu_allow = ((n / 6u) % 2u) != 0u;
        req.rights = RIGHTS[(n / 12u) % 4u];
        req.page = PAGES[n / 48u];

        bool failed_before = false;
        const uint32_t r = Lv2MmapperFaultSpec(&req, &failed_before);
        if (r == LV2_OK) {
            taken++;
            const bool want_ok =
                (req.rights == LV2_ACCESS_RIGHT_ANY && req.spu_allow) ||
                ((req.rights == LV2_ACCESS_RIGHT_PPU_BOTH ||
                  req.rights == LV2_ACCESS_RIGHT_PPU_THR) &&
                 !req.spu_allow);
            matrix_ok = matrix_ok && want_ok && !failed_before;
        } else if (failed_before) {
            before_fail++;
            matrix_ok = matrix_ok && r == LV2_EINVAL && req.spu_allow &&
                        req.rights != LV2_ACCESS_RIGHT_ANY;
        } else {
            enable_fail++;
            matrix_ok = matrix_ok && r == LV2_EINVAL && !req.spu_allow &&
                        (req.rights == LV2_ACCESS_RIGHT_ANY ||
                         req.rights == LV2_ACCESS_RIGHT_NONE);
        }
    }

    const bool edges =
        Lv2MmapperFaultEdge(0x30000000u, 0x30000000u, false, false) ==
            LV2_ESRCH &&
        Lv2MmapperFaultEdge(0x30000000u, 0x30010000u, true, false) ==
            LV2_EINVAL &&
        Lv2MmapperFaultEdge(0x30000000u, 0x30000000u, true, true) ==
            LV2_EBUSY &&
        Lv2MmapperFaultEdge(0x30000000u, 0x30000000u, true, false) ==
            LV2_OK &&
        Lv2PageFaultContextCheck(false, true, 0x1000u) == LV2_ESRCH &&
        Lv2PageFaultContextCheck(true, false, 0x1000u) == LV2_EINVAL &&
        Lv2PageFaultContextCheck(true, true, 0u) == LV2_EFAULT &&
        Lv2PageFaultContextCheck(true, true, 0x1000u) == LV2_OK &&
        Lv2PageFaultRecoverCheck(false, true) == LV2_ESRCH &&
        Lv2PageFaultRecoverCheck(true, false) == LV2_EINVAL &&
        Lv2PageFaultRecoverCheck(true, true) == LV2_OK &&
        Lv2LazyAccountingOk(200u * 0x100000u, 199u * 0x100000u, 12u,
                            0x10000u) &&
        !Lv2LazyAccountingOk(200u * 0x100000u, 190u * 0x100000u, 12u,
                             0x10000u);

    CHECK_TRUE(SUITE,
               "lv2: mmapper page-fault notification matches the 96-row "
               "console table and fault recovery",
               CHECK_NONE,
               matrix_ok && taken == 36u && before_fail == 36u &&
                   enable_fail == 24u && edges,
               "taken=%u before=%u enable=%u matrix=%d edges=%d",
               (unsigned)taken, (unsigned)before_fail,
               (unsigned)enable_fail, (int)matrix_ok, (int)edges);
}

static void CheckSpuGroupAndStatuses(void) {
    const bool init_ok =
        Lv2SpuInitializeCheck(6u, 0u) == LV2_OK &&
        Lv2SpuInitializeCheck(1u, 5u) == LV2_OK &&
        Lv2SpuInitializeCheck(0u, 6u) == LV2_EINVAL &&
        Lv2SpuInitializeCheck(5u, 2u) == LV2_EINVAL;

    Lv2SpuGroup g = { 0 };
    const bool lifecycle =
        Lv2SpuGroupCreate(&g, 0u, 0u, 100u) == LV2_EINVAL &&
        Lv2SpuGroupCreate(&g, 0u, 7u, 100u) == LV2_EINVAL &&
        Lv2SpuGroupCreate(&g, 0u, 2u, 10u) == LV2_EINVAL &&
        Lv2SpuGroupCreate(&g, 1u, 2u, 100u) == LV2_OK &&
        g.id == LV2_SPU_GROUP_ID_BASE + 0x100u &&
        Lv2SpuGroupStart(&g) == LV2_ESTAT &&
        Lv2SpuThreadInit(&g, 0u) == LV2_OK &&
        Lv2SpuThreadInit(&g, 0u) == LV2_EBUSY &&
        Lv2SpuThreadInit(&g, 2u) == LV2_EINVAL &&
        Lv2SpuThreadInit(&g, 1u) == LV2_OK &&
        g.state == LV2_SPUG_INITIALIZED &&
        Lv2SpuGroupStart(&g) == LV2_OK &&
        Lv2SpuGroupDestroy(&g) == LV2_EBUSY &&
        Lv2SpuGroupTerminate(&g) == LV2_OK &&
        Lv2SpuGroupJoin(&g) == LV2_OK &&
        Lv2SpuGroupDestroy(&g) == LV2_OK &&
        Lv2SpuGroupDestroy(&g) == LV2_ESRCH;

    /* Chain of 6 SPUs and ring of 3 SPUs (from spus.c). */
    const uint32_t chain_ok[6] = { 1u, 63u, 61u, 57u, 49u, 33u };
    const uint32_t chain_bad[6] = { 1u, 63u, 61u, 56u, 49u, 33u };
    const uint32_t ring_ok[3] = { 5u, 3u, 6u };
    const uint32_t ring_bad[3] = { 5u, 2u, 6u };
    uint32_t bad_idx = 99u;
    const bool chain_match =
        Lv2JudgeSpuStatuses(chain_ok, 6u, false, &bad_idx) &&
        !Lv2JudgeSpuStatuses(chain_bad, 6u, false, &bad_idx) &&
        bad_idx == 3u;
    const bool ring_match =
        Lv2JudgeSpuStatuses(ring_ok, 3u, true, &bad_idx) &&
        !Lv2JudgeSpuStatuses(ring_bad, 3u, true, &bad_idx) &&
        bad_idx == 1u;
    const bool addrs =
        Lv2SpuTargetAddr(0u, 6u, false) == 0xF0500000u &&
        Lv2SpuTargetAddr(1u, 6u, false) == 0u &&
        Lv2SpuTargetAddr(2u, 3u, true) == 0xF0000000u;

    CHECK_TRUE(SUITE,
               "lv2: SPU group lifecycle, raw SPU limits, and chain and "
               "ring exit statuses hold",
               CHECK_NONE,
               init_ok && lifecycle && chain_match && ring_match && addrs,
               "init=%d life=%d chain=%d ring=%d addrs=%d", (int)init_ok,
               (int)lifecycle, (int)chain_match, (int)ring_match,
               (int)addrs);
}

static void CheckPpuThreadAndClock(void) {
    Lv2PpuThread t = { 0 };
    uint64_t code = 0ull;
    const bool thr =
        Lv2PpuThreadCreate(&t, 3072u, 0x10000u, LV2_PPU_THREAD_JOINABLE) ==
            LV2_EINVAL &&
        Lv2PpuThreadCreate(&t, 1000u, 0x800u, LV2_PPU_THREAD_JOINABLE) ==
            LV2_EINVAL &&
        Lv2PpuThreadCreate(&t, 1000u, 0x10001u, LV2_PPU_THREAD_JOINABLE) ==
            LV2_EINVAL &&
        Lv2PpuThreadCreate(&t, 1000u, 0x10000u, 0ull) == LV2_OK &&
        Lv2PpuThreadJoin(&t, &code) == LV2_EINVAL &&
        Lv2PpuThreadCreate(&t, 1000u, 0x10000u, LV2_PPU_THREAD_JOINABLE) ==
            LV2_OK &&
        (t.exit_code = 42ull,
         Lv2PpuThreadJoin(&t, &code) == LV2_OK && code == 42ull) &&
        Lv2PpuThreadJoin(&t, &code) == LV2_EINVAL &&
        Lv2PpuTlsErrnoAddr(0x20007030u) == 0x2000002Cu;

    const uint64_t mono_ok[4] = { 100ull, 100ull, 150ull, 300ull };
    const uint64_t mono_bad[4] = { 100ull, 150ull, 149ull, 300ull };
    const bool clk =
        LV2_TIMEBASE_HZ == 79800000u &&
        Lv2TimebaseMonotonic(mono_ok, 4u) &&
        !Lv2TimebaseMonotonic(mono_bad, 4u) &&
        Lv2SleepWithinBound(5000ull, 5000ull) &&
        Lv2SleepWithinBound(5000ull, 24999ull) &&
        !Lv2SleepWithinBound(5000ull, 4999ull) &&
        !Lv2SleepWithinBound(5000ull, 25000ull);

    CHECK_TRUE(SUITE,
               "lv2: PPU thread limits, joinable flags, TLS isolation, and "
               "79.8 MHz timebase rules hold",
               CHECK_NONE, thr && clk, "thr=%d clk=%d", (int)thr, (int)clk);
}

void RunReferenceLv2(void) {
    CheckErrorsAndSyscalls();
    CheckMutex();
    CheckCond();
    CheckLwSync();
    CheckSemaphore();
    CheckRwLock();
    CheckEventQueue();
    CheckEventFlag();
    CheckMmapperPageFault();
    CheckSpuGroupAndStatuses();
    CheckPpuThreadAndClock();
}
