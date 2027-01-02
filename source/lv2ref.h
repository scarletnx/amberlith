// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Portable PS3 LV2 kernel specification reference and judges: error
/// codes and PPC64 sign extension, syscall ABI table, synchronization
/// primitives (mutex, cond, lwmutex, lwcond, semaphore, rwlock, event
/// queue/port, event flag), memory/mmapper page-fault notification
/// rules, SPU thread group / raw-SPU lifecycle and local-store handoff
/// expectations, and PPU thread / TLS / timebase rules.
///
/// Pure C11 with no OS or hardware calls, pinned by the reference
/// suite on host and target builds alike.

/// Core LV2 / CELL error codes (32-bit unsigned; sign-extended to 64
/// bits in PPC64 r3 on return from a syscall).
#define LV2_OK 0x00000000u
#define LV2_EAGAIN 0x80010001u
#define LV2_EINVAL 0x80010002u
#define LV2_ENOSYS 0x80010003u
#define LV2_ENOMEM 0x80010004u
#define LV2_ESRCH 0x80010005u
#define LV2_ENOENT 0x80010006u
#define LV2_ENOEXEC 0x80010007u
#define LV2_EDEADLK 0x80010008u
#define LV2_EPERM 0x80010009u
#define LV2_EBUSY 0x8001000Au
#define LV2_ETIMEDOUT 0x8001000Bu
#define LV2_EABORT 0x8001000Cu
#define LV2_EFAULT 0x8001000Du
#define LV2_ENOCHILD 0x8001000Eu
#define LV2_ESTAT 0x8001000Fu
#define LV2_EALIGN 0x80010010u
#define LV2_EKRESOURCE 0x80010011u
#define LV2_ECANCELED 0x80010013u
#define LV2_EEXIST 0x80010014u
#define LV2_EISCONN 0x80010015u
#define LV2_ENOTCONN 0x80010016u

/// Synchronization protocol and recursion flags.
#define LV2_SYNC_FIFO 1u
#define LV2_SYNC_PRIORITY 2u
#define LV2_SYNC_PRIORITY_INHERIT 3u
#define LV2_SYNC_RECURSIVE 0x10u
#define LV2_SYNC_NOT_RECURSIVE 0x20u

/// Lightweight mutex lock-word sentinel values.
#define LV2_LWMUTEX_FREE 0xFFFFFFFFu
#define LV2_LWMUTEX_DEAD 0xFFFFFFFEu
#define LV2_LWMUTEX_RESERVED 0xFFFFFFFDu

/// Event queue types and limits.
#define LV2_EQUEUE_PPU 1u
#define LV2_EQUEUE_SPU 2u
#define LV2_EQUEUE_SIZE_MAX 127u
#define LV2_EQUEUE_DESTROY_FORCE 1u

/// Event flag wait mode bits.
#define LV2_EFLAG_WAIT_AND 0x01u
#define LV2_EFLAG_WAIT_OR 0x02u
#define LV2_EFLAG_WAIT_CLEAR 0x10u
#define LV2_EFLAG_WAIT_CLEAR_ALL 0x20u

/// Memory and mmapper constants.
#define LV2_PAGE_SIZE_64K 0x200u
#define LV2_PAGE_SIZE_1M 0x400u
#define LV2_ACCESS_RIGHT_NONE 0x0u
#define LV2_ACCESS_RIGHT_PPU_THR 0x8u
#define LV2_ACCESS_RIGHT_PPU_BOTH 0xCu
#define LV2_ACCESS_RIGHT_ANY 0xFu
#define LV2_PF_SPU_ALLOW 0x10000u
#define LV2_PROT_READ_WRITE 0x40000u
#define LV2_PROT_READ_ONLY 0x80000u
#define LV2_AREA_UNIT 0x10000000u
#define LV2_NO_SHM_KEY 0xFFFF000000000000ull
#define LV2_PF_EVENT_KEY 0xFFFE000000000000ull
#define LV2_PF_CAUSE_NON_MAPPED 2u
#define LV2_PF_TYPE_PPU_THREAD 0u

/// SPU thread group and raw-SPU constants.
#define LV2_SPU_MAX_USABLE 6u
#define LV2_SPU_MAX_RAW 5u
#define LV2_SPU_GROUP_ID_BASE 0x04000100u
#define LV2_SPU_GROUP_PRIO_MIN 16u
#define LV2_SPU_GROUP_PRIO_MAX 255u
#define LV2_SPU_LS_MMIO_BASE 0xF0000000u
#define LV2_SPU_LS_MMIO_STRIDE 0x00100000u

/// PPU thread and timebase constants.
#define LV2_PPU_PRIO_MAX 3071u
#define LV2_PPU_STACK_MIN 0x1000u
#define LV2_PPU_STACK_MAX 0x100000u
#define LV2_PPU_THREAD_JOINABLE 1u
#define LV2_PPU_TLS_TP_BIAS 0x7030u
#define LV2_PPU_TLS_ERRNO_OFF 0x2Cu
#define LV2_TIMEBASE_HZ 79800000u
#define LV2_SLEEP_SLACK_US 20000u

/// Syscall ABI descriptor.
typedef struct {
    uint32_t number;
    const char *name;
    uint8_t args;
} Lv2SyscallDesc;

/// Sign-extend a 32-bit LV2 error code to 64-bit r3 as PPC64 LV2 does.
int64_t Lv2SignExtendReturn(uint32_t code);

/// Name of an LV2 error code ("CELL_OK" for 0, NULL if unknown).
const char *Lv2ErrorName(uint32_t code);

/// Format an LV2 error code as "CELL_EBUSY (0x8001000a)" or "0x<code>".
void Lv2ErrorDescribe(uint32_t code, char *out, uint32_t size);

/// Look up a syscall descriptor by number or by name (NULL if unknown).
const Lv2SyscallDesc *Lv2SyscallByNumber(uint32_t number);
const Lv2SyscallDesc *Lv2SyscallByName(const char *name);
uint32_t Lv2SyscallCount(void);

/// Judge an LV2 syscall invocation ABI (number, arg count, r3 return).
uint32_t Lv2SyscallCheckReturn(uint32_t number, uint8_t args,
                               int64_t raw_r3);

/// Mutex model.
typedef struct {
    bool alive;
    uint32_t protocol;
    bool recursive;
    uint32_t owner;
    uint32_t depth;
} Lv2Mutex;

uint32_t Lv2MutexCreate(Lv2Mutex *m, uint32_t protocol,
                        uint32_t recursive_flag);
uint32_t Lv2MutexLock(Lv2Mutex *m, uint32_t tid, bool trylock);
uint32_t Lv2MutexUnlock(Lv2Mutex *m, uint32_t tid);
uint32_t Lv2MutexDestroy(Lv2Mutex *m);

/// Condition variable model.
typedef struct {
    bool alive;
    Lv2Mutex *mutex;
    uint32_t waiters;
    uint32_t signaled;
} Lv2Cond;

uint32_t Lv2CondCreate(Lv2Cond *c, Lv2Mutex *m);
uint32_t Lv2CondWait(Lv2Cond *c, uint32_t tid, bool timed_out);
uint32_t Lv2CondSignal(Lv2Cond *c, bool all);
uint32_t Lv2CondDestroy(Lv2Cond *c);

/// Lightweight mutex & lightweight condition variable models.
typedef struct {
    bool alive;
    uint32_t protocol;
    bool recursive;
    uint32_t owner;
    uint32_t depth;
    uint32_t waiters;
} Lv2LwMutex;

typedef struct {
    bool alive;
    Lv2LwMutex *mutex;
    uint32_t waiters;
    uint32_t signaled;
} Lv2LwCond;

uint32_t Lv2LwMutexCreate(Lv2LwMutex *m, uint32_t protocol,
                          uint32_t recursive_flag);
uint32_t Lv2LwMutexLock(Lv2LwMutex *m, uint32_t tid, bool trylock);
uint32_t Lv2LwMutexUnlock(Lv2LwMutex *m, uint32_t tid);
uint32_t Lv2LwMutexDestroy(Lv2LwMutex *m);

uint32_t Lv2LwCondCreate(Lv2LwCond *c, Lv2LwMutex *m);
uint32_t Lv2LwCondWait(Lv2LwCond *c, uint32_t tid, bool timed_out);
uint32_t Lv2LwCondSignal(Lv2LwCond *c, bool all);
uint32_t Lv2LwCondDestroy(Lv2LwCond *c);

/// Semaphore model.
typedef struct {
    bool alive;
    int32_t value;
    int32_t max_value;
    uint32_t waiters;
} Lv2Semaphore;

uint32_t Lv2SemaphoreCreate(Lv2Semaphore *s, int32_t initial,
                            int32_t max_value);
uint32_t Lv2SemaphoreWait(Lv2Semaphore *s, bool trywait,
                          bool timed_out);
uint32_t Lv2SemaphorePost(Lv2Semaphore *s, int32_t count);
uint32_t Lv2SemaphoreGetValue(const Lv2Semaphore *s, int32_t *out);
uint32_t Lv2SemaphoreDestroy(Lv2Semaphore *s);

/// Reader-writer lock model.
typedef struct {
    bool alive;
    uint32_t readers;
    uint32_t writer;
} Lv2RwLock;

uint32_t Lv2RwLockCreate(Lv2RwLock *rw, uint32_t protocol);
uint32_t Lv2RwLockRLock(Lv2RwLock *rw, uint32_t tid, bool trylock);
uint32_t Lv2RwLockRUnlock(Lv2RwLock *rw, uint32_t tid);
uint32_t Lv2RwLockWLock(Lv2RwLock *rw, uint32_t tid, bool trylock);
uint32_t Lv2RwLockWUnlock(Lv2RwLock *rw, uint32_t tid);
uint32_t Lv2RwLockDestroy(Lv2RwLock *rw);

/// Event queue & event port models.
typedef struct {
    uint64_t source;
    uint64_t data1;
    uint64_t data2;
    uint64_t data3;
} Lv2Event;

typedef struct {
    bool alive;
    uint32_t protocol;
    uint32_t type;
    uint32_t capacity;
    uint32_t head;
    uint32_t count;
    uint32_t connected_ports;
    Lv2Event items[LV2_EQUEUE_SIZE_MAX];
} Lv2EventQueue;

typedef struct {
    bool alive;
    uint64_t name;
    Lv2EventQueue *queue;
} Lv2EventPort;

uint32_t Lv2EventQueueCreate(Lv2EventQueue *q, uint32_t protocol,
                             uint32_t type, uint32_t size);
uint32_t Lv2EventQueueReceive(Lv2EventQueue *q, Lv2Event *out);
uint32_t Lv2EventQueueDestroy(Lv2EventQueue *q, uint32_t mode);

uint32_t Lv2EventPortCreate(Lv2EventPort *p, uint64_t name);
uint32_t Lv2EventPortConnect(Lv2EventPort *p, Lv2EventQueue *q);
uint32_t Lv2EventPortDisconnect(Lv2EventPort *p);
uint32_t Lv2EventPortSend(Lv2EventPort *p, uint64_t d1, uint64_t d2,
                          uint64_t d3);
uint32_t Lv2EventPortDestroy(Lv2EventPort *p);

/// Event flag model.
typedef struct {
    bool alive;
    uint64_t bits;
} Lv2EventFlag;

uint32_t Lv2EventFlagCreate(Lv2EventFlag *f, uint64_t init);
uint32_t Lv2EventFlagSet(Lv2EventFlag *f, uint64_t bitptn);
uint32_t Lv2EventFlagClear(Lv2EventFlag *f, uint64_t bitptn);
uint32_t Lv2EventFlagTryWait(Lv2EventFlag *f, uint64_t bitptn,
                             uint32_t mode, uint64_t *result);
uint32_t Lv2EventFlagGet(const Lv2EventFlag *f, uint64_t *out);
uint32_t Lv2EventFlagDestroy(Lv2EventFlag *f);

/// Mmapper page-fault notification request (PS3 4.92 hardware table).
typedef struct {
    uint32_t page;
    uint32_t rights;
    bool spu_allow;
    bool mapped;
    uint32_t queue_kind;
} Lv2FaultRequest;

/// Evaluate sys_mmapper_allocate_address +
/// sys_mmapper_enable_page_fault_notification per the PS3 4.92 table.
/// Sets *failed_before if allocate_address itself rejects the flags.
uint32_t Lv2MmapperFaultSpec(const Lv2FaultRequest *req,
                             bool *failed_before);

/// Evaluate sys_mmapper_enable_page_fault_notification edge checks:
/// base alignment, queue validity, and duplicate registration.
uint32_t Lv2MmapperFaultEdge(uint32_t area_base, uint32_t start_addr,
                             bool queue_valid, bool already_watched);

/// Evaluate sys_ppu_thread_get_page_fault_context / recover_page_fault.
uint32_t Lv2PageFaultContextCheck(bool thread_exists, bool faulted,
                                  uint32_t ctxt_addr);
uint32_t Lv2PageFaultRecoverCheck(bool thread_exists, bool faulted);

/// Validate lazy on-demand memory page accounting (touched <= 2*pages).
bool Lv2LazyAccountingOk(uint32_t free_before, uint32_t free_after,
                         uint32_t touches, uint32_t page_bytes);

/// SPU initialization, group lifecycle, and chain/ring exit-status specs.
typedef enum {
    LV2_SPUG_FREE = 0,
    LV2_SPUG_NOT_INITIALIZED = 1,
    LV2_SPUG_INITIALIZED = 2,
    LV2_SPUG_RUNNING = 3,
} Lv2SpuGroupState;

typedef struct {
    uint32_t id;
    Lv2SpuGroupState state;
    uint32_t num;
    uint32_t initialized_mask;
    uint32_t prio;
} Lv2SpuGroup;

uint32_t Lv2SpuInitializeCheck(uint32_t max_usable, uint32_t max_raw);
uint32_t Lv2SpuGroupCreate(Lv2SpuGroup *g, uint32_t slot, uint32_t num,
                           uint32_t prio);
uint32_t Lv2SpuThreadInit(Lv2SpuGroup *g, uint32_t spu_num);
uint32_t Lv2SpuGroupStart(Lv2SpuGroup *g);
uint32_t Lv2SpuGroupTerminate(Lv2SpuGroup *g);
uint32_t Lv2SpuGroupJoin(Lv2SpuGroup *g);
uint32_t Lv2SpuGroupDestroy(Lv2SpuGroup *g);

/// Expected local-store target address and exit status for SPU thread
/// @p index in a group of @p count SPUs (ring or chain topology).
uint32_t Lv2SpuTargetAddr(uint32_t index, uint32_t count, bool ring);
uint32_t Lv2SpuExpectedExitStatus(uint32_t index, uint32_t count,
                                  bool ring);

/// Judge an array of @p count SPU exit statuses against the chain or
/// ring expectation. Returns true when all match; sets *first_bad on
/// mismatch.
bool Lv2JudgeSpuStatuses(const uint32_t *got, uint32_t count, bool ring,
                         uint32_t *first_bad);

/// PPU thread creation, join, TLS layout, and timebase judges.
typedef struct {
    bool alive;
    bool joinable;
    bool joined;
    bool exited;
    uint32_t prio;
    uint32_t stack_size;
    uint64_t exit_code;
} Lv2PpuThread;

uint32_t Lv2PpuThreadCreate(Lv2PpuThread *t, uint32_t prio,
                            uint32_t stack_size, uint64_t flags);
uint32_t Lv2PpuThreadJoin(Lv2PpuThread *t, uint64_t *exit_code);
uint32_t Lv2PpuTlsErrnoAddr(uint32_t r13);
bool Lv2TimebaseMonotonic(const uint64_t *samples, uint32_t count);
bool Lv2SleepWithinBound(uint64_t requested_us, uint64_t elapsed_us);

#ifdef __cplusplus
}
#endif
