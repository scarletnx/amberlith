// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../oshostref.h"
#include "../report.h"
#include "tests.h"

// Reference checks for Win32 NT kernel HLE and Android runtime contracts (source/oshostref.c).

static const char *const SUITE = "reference";

static void CheckWin32AlertYield(void) {
    Win32AlertState st;
    Win32AlertReset(&st, 2u);
    st.state[1] = W32_THR_BLOCKED;
    st.waiting_alert[1] = true;

    const uint32_t r_wake = Win32AlertThreadById(&st, 0x18u);
    const bool t1_runnable = st.state[1] == W32_THR_RUN;
    const bool t1_alert_kept = Win32AlertTake(&st, 0x18u) && !Win32AlertTake(&st, 0x18u);
    const uint32_t r_bad = Win32AlertThreadById(&st, 0x40u);

    const bool y1 = Win32YieldExecution(&st) && st.switch_pending;
    st.state[1] = W32_THR_BLOCKED;
    const bool y2 = !Win32YieldExecution(&st) && !st.switch_pending;

    const bool ok = r_wake == W32_STATUS_SUCCESS && t1_runnable && t1_alert_kept &&
                    r_bad == W32_STATUS_INVALID_CID && y1 && y2;
    CHECK_TRUE(SUITE, "oshost: Win32 NtAlertThreadByThreadId wake, invalid CID and NtYieldExecution",
               CHECK_NONE, ok, "Win32 thread alert or yield contract disagreed");
}

static void CheckWin32VmPageRights(void) {
    Win32VmState vm;
    Win32VmReset(&vm);
    const uint64_t rw = 0x40000000ULL;
    const uint64_t ro = 0x40010000ULL;
    const uint64_t code = 0x40020000ULL;
    const uint64_t guard = 0x40030000ULL;

    const bool added = Win32VmAddRegion(&vm, rw, 0x2000u, W32_PAGE_READWRITE) &&
                       Win32VmAddRegion(&vm, ro, 0x1000u, W32_PAGE_READONLY) &&
                       Win32VmAddRegion(&vm, code, 0x1000u, W32_PAGE_EXECUTE_READ) &&
                       Win32VmAddRegion(&vm, guard, 0x1000u, W32_PAGE_READWRITE | W32_PAGE_GUARD);

    const bool c_rw_read = Win32VmCheckAccess(&vm, rw, 8u, W32_ACCESS_READ);
    const bool c_null_pf = !Win32VmCheckAccess(&vm, 0ULL, 8u, W32_ACCESS_READ) &&
                           vm.last_pf_addr == 0ULL && vm.last_pf_kind == W32_ACCESS_READ;
    const bool c_ro_write = !Win32VmCheckAccess(&vm, ro + 8ULL, 8u, W32_ACCESS_WRITE) &&
                            vm.last_pf_addr == ro + 8ULL && vm.last_pf_kind == W32_ACCESS_WRITE;
    const bool c_rw_exec = !Win32VmCheckAccess(&vm, rw + 0x100ULL, 1u, W32_ACCESS_EXEC) &&
                           vm.last_pf_addr == rw + 0x100ULL && vm.last_pf_kind == W32_ACCESS_EXEC;
    const bool c_cross = !Win32VmCheckAccess(&vm, rw + 0x1FFCULL, 8u, W32_ACCESS_READ) &&
                         vm.last_pf_addr == rw + 0x2000ULL;
    const bool c_guard = !Win32VmCheckAccess(&vm, guard, 8u, W32_ACCESS_READ);
    const bool c_prot = Win32VmProtect(&vm, ro, 0x1000u, W32_PAGE_READWRITE) &&
                        Win32VmCheckAccess(&vm, ro + 8ULL, 8u, W32_ACCESS_WRITE);
    const bool c_pe = Win32VmPeSectionRights(0x60000020u) == (W32_VM_R | W32_VM_X) &&
                      Win32VmPeSectionRights(0xC0000040u) == (W32_VM_R | W32_VM_W);

    CHECK_TRUE(SUITE, "oshost: Win32 VM page rights, guard/cross-page faults and PE section protection",
               CHECK_NONE,
               added && c_rw_read && c_null_pf && c_ro_write && c_rw_exec && c_cross && c_guard &&
                   c_prot && c_pe,
               "Win32 VM page rights or PE section protection disagreed");
}

static void CheckWin32TebTlsLayout(void) {
    const uint64_t teb1 = 0x10010000ULL;
    const uint64_t oob = 0x20000000ULL;
    const Win32TebLayout big = Win32ComputeTebLayout(teb1, 0x18ULL, 0xD040u, oob);
    const bool big_ok = big.tls_out_of_band && big.tls_base == oob &&
                        (big.tls_base < teb1 || big.tls_base >= teb1 + W32_TEB_BLOCK_SIZE);

    const uint64_t teb3 = 0x10030000ULL;
    const Win32TebLayout small = Win32ComputeTebLayout(teb3, 0x1CULL, 0x140u, oob);
    const bool small_ok = !small.tls_out_of_band && small.tls_base == teb3 + W32_TLS_INLINE_OFF &&
                          small.actctx_stack_ptr == teb3 + 0x290ULL &&
                          small.frame_flink == teb3 + 0x298ULL &&
                          small.frame_blink == teb3 + 0x298ULL && small.real_client_tid == 0x1CULL &&
                          small.static_ustr_buf == teb3 + 0x1268ULL;

    CHECK_TRUE(SUITE, "oshost: Win32 TEB layout and oversized TLS block out-of-band placement",
               CHECK_NONE, big_ok && small_ok,
               "Win32 TEB self-pointers or oversized TLS placement disagreed");
}

static void CheckAndroidStateAndInput(void) {
    char buf[128];
    char tiny[8];
    const char *in = "/app/internal/files";
    const char *ext = "/app/external/files";

    const bool st_ext = AndroidResolveStatePath(in, ext, ANDROID_ST_DATA, buf, sizeof(buf)) &&
                        strcmp(buf, ext) == 0 &&
                        AndroidResolveStatePath(in, ext, ANDROID_ST_CONFIG, buf, sizeof(buf)) &&
                        strcmp(buf, in) == 0 &&
                        AndroidResolveStatePath(in, ext, ANDROID_ST_CACHE, buf, sizeof(buf)) &&
                        strcmp(buf, "/app/external/cache") == 0 &&
                        AndroidResolveStatePath(in, ext, ANDROID_ST_RUNTIME, buf, sizeof(buf)) &&
                        strcmp(buf, "/app/internal/cache") == 0 &&
                        !AndroidResolveStatePath(in, ext, ANDROID_ST_DATA, tiny, sizeof(tiny));

    const bool st_noext = AndroidResolveStatePath(in, NULL, ANDROID_ST_DATA, buf, sizeof(buf)) &&
                          strcmp(buf, in) == 0 &&
                          AndroidResolveStatePath(in, NULL, ANDROID_ST_CACHE, buf, sizeof(buf)) &&
                          strcmp(buf, "/app/internal/cache") == 0;

    const bool keys_ok = AndroidKeyHandled(ANDROID_KEY_BACK, false) &&
                         !AndroidKeyHandled(ANDROID_KEY_BACK, true) &&
                         !AndroidKeyHandled(ANDROID_KEY_VOLUME_UP, false) &&
                         AndroidKeyHandled(ANDROID_KEY_ENTER, true);

    AndroidTouchState touch;
    AndroidTouchReset(&touch);
    uint32_t tx = 0u, ty = 0u;
    // Tap (DOWN + UP in one pump) stays latched for one read, then clears.
    AndroidTouchPush(&touch, ANDROID_MOTION_DOWN, 500u, 500u, 1000u, 2000u);
    AndroidTouchPush(&touch, ANDROID_MOTION_UP, 500u, 500u, 1000u, 2000u);
    const bool tap_read1 = AndroidTouchRead(&touch, &tx, &ty) && tx == 0x80u && ty == 0x40u;
    const bool tap_read2 = !AndroidTouchRead(&touch, &tx, &ty);
    // Cancel clears immediately even before read.
    AndroidTouchPush(&touch, ANDROID_MOTION_DOWN, 500u, 500u, 1000u, 2000u);
    AndroidTouchPush(&touch, ANDROID_MOTION_CANCEL, 500u, 500u, 1000u, 2000u);
    const bool cancel_ok = !AndroidTouchRead(&touch, &tx, &ty);

    CHECK_TRUE(SUITE, "oshost: Android app folder fallback and AInput key/touch tap coalescing",
               CHECK_NONE, st_ext && st_noext && keys_ok && tap_read1 && tap_read2 && cancel_ok,
               "Android state folder resolution or AInput key/touch coalescing disagreed");
}

void RunReferenceOsHost(void) {
    CheckWin32AlertYield();
    CheckWin32VmPageRights();
    CheckWin32TebTlsLayout();
    CheckAndroidStateAndInput();
}
