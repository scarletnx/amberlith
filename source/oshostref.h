// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Reference judges for Win32 NT kernel HLE (NtAlertThreadByThreadId, NtYieldExecution, VM page
// rights / #PF / PE section protection, TEB & oversized TLS block placement) and Android runtime
// contracts (app state folder resolution and AInput key/touch tap coalescing). Pure C11 with no
// host OS calls.

#define W32_STATUS_SUCCESS 0x00000000u
#define W32_STATUS_INVALID_CID 0xC000000Bu

#define W32_THR_MAX 4u
#define W32_THR_RUN 0u
#define W32_THR_BLOCKED 1u

#define W32_PAGE_NOACCESS 0x01u
#define W32_PAGE_READONLY 0x02u
#define W32_PAGE_READWRITE 0x04u
#define W32_PAGE_EXECUTE_READ 0x20u
#define W32_PAGE_GUARD 0x100u

#define W32_VM_R 0x1u
#define W32_VM_W 0x2u
#define W32_VM_X 0x4u

#define W32_ACCESS_READ 0u
#define W32_ACCESS_WRITE 1u
#define W32_ACCESS_EXEC 8u

#define W32_VM_MAX_REGIONS 16u
#define W32_TEB_BLOCK_SIZE 0x10000u
#define W32_TLS_INLINE_OFF 0x3000u
#define W32_TLS_INLINE_CAP (W32_TEB_BLOCK_SIZE - W32_TLS_INLINE_OFF)

typedef struct {
    uint32_t count;
    uint32_t cur;
    uint32_t tid[W32_THR_MAX];
    uint32_t state[W32_THR_MAX];
    bool waiting_alert[W32_THR_MAX];
    bool alert_pending[W32_THR_MAX];
    bool switch_pending;
} Win32AlertState;

typedef struct {
    bool active;
    uint64_t base;
    uint32_t size;
    uint32_t protect;
} Win32VmRegion;

typedef struct {
    Win32VmRegion regions[W32_VM_MAX_REGIONS];
    uint64_t last_pf_addr;
    uint32_t last_pf_kind;
} Win32VmState;

typedef struct {
    uint64_t teb;
    uint64_t actctx_stack_ptr;
    uint64_t frame_flink;
    uint64_t frame_blink;
    uint64_t real_client_tid;
    uint64_t static_ustr_buf;
    uint64_t tls_base;
    bool tls_out_of_band;
} Win32TebLayout;

typedef enum {
    ANDROID_ST_DATA = 0,
    ANDROID_ST_LOG,
    ANDROID_ST_CONFIG,
    ANDROID_ST_CACHE,
    ANDROID_ST_RUNTIME,
} AndroidStateKind;

typedef enum {
    ANDROID_KEY_BACK = 4,
    ANDROID_KEY_VOLUME_UP = 24,
    ANDROID_KEY_ENTER = 66,
} AndroidKeyCode;

typedef enum {
    ANDROID_MOTION_DOWN = 0,
    ANDROID_MOTION_UP = 1,
    ANDROID_MOTION_MOVE = 2,
    ANDROID_MOTION_CANCEL = 3,
} AndroidMotionAction;

typedef struct {
    bool down;
    bool latched_tap;
    uint32_t x_q16;
    uint32_t y_q16;
} AndroidTouchState;

/// Win32 NtAlertThreadByThreadId & NtYieldExecution model.
void Win32AlertReset(Win32AlertState *st, uint32_t count);
uint32_t Win32AlertThreadById(Win32AlertState *st, uint32_t tid);
bool Win32AlertTake(Win32AlertState *st, uint32_t tid);
bool Win32YieldExecution(Win32AlertState *st);

/// Win32 VM page-rights & PE section protection model.
void Win32VmReset(Win32VmState *vm);
bool Win32VmAddRegion(Win32VmState *vm, uint64_t base, uint32_t size, uint32_t protect);
bool Win32VmProtect(Win32VmState *vm, uint64_t base, uint32_t size, uint32_t protect);
uint32_t Win32VmPeSectionRights(uint32_t characteristics);
bool Win32VmCheckAccess(Win32VmState *vm, uint64_t addr, uint32_t width, uint32_t access_kind);

/// Win32 TEB self-pointer and TLS block placement layout.
Win32TebLayout Win32ComputeTebLayout(uint64_t teb_addr, uint64_t tid, uint32_t tls_need,
                                     uint64_t oob_base);

/// Android app state folder resolution (internal/external fallback + buffer length check).
bool AndroidResolveStatePath(const char *internal_files, const char *external_files,
                             AndroidStateKind kind, char *out, size_t out_size);

/// Android AInput key routing: returns true if the app consumes the key, false if system keeps it.
bool AndroidKeyHandled(AndroidKeyCode key, bool back_leaves_app);

/// Android AInput touch pump coalescing (tap within one pump stays latched until read once).
void AndroidTouchReset(AndroidTouchState *st);
void AndroidTouchPush(AndroidTouchState *st, AndroidMotionAction action, uint32_t x, uint32_t y,
                      uint32_t width, uint32_t height);
bool AndroidTouchRead(AndroidTouchState *st, uint32_t *x_out, uint32_t *y_out);
