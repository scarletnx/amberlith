// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The 3DS's ctr-svc suite (docs/families/Kernel.md, docs/3DS.md): the ARM11 kernel's own calls that tell
// a program about a handle, a thread and its process, and the process's data cache calls, as libctru
// names them and Azahar's kernel answers them (svc.cpp at c9e1e946a0, its errors.h for the codes).
// Each case asks with a handle of the kind the call takes and with one of another kind, so a kernel
// that answers every handle alike fails it.

#include <3ds.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "ctrsvc.h"
#include "report.h"

static const char *const SUITE = "ctr-svc";

/// The kernel's answers to a handle of another kind than the call takes, and to a value it has no
/// meaning for
#define CTR_BAD_HANDLE 0xD8E007F7u
#define CTR_BAD_ENUM 0xD8E007EDu

/// An event of the kernel's for a handle of another kind than a thread or a process -> 0 when none came.
static Handle Event(void) {
    Handle event = 0;
    return R_SUCCEEDED(svcCreateEvent(&event, RESET_ONESHOT)) ? event : 0;
}

static void ProcessIdOfThread(void) {
    static const char *const NAME =
        "GetProcessIdOfThread gives this thread's process its id, and refuses a handle that is no thread";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    u32 process = 0xFFFFFFFFu;
    u32 of_thread = 0xFFFFFFFFu;
    u32 of_event = 0xFFFFFFFFu;
    const Result asked = svcGetProcessId(&process, CUR_PROCESS_HANDLE);
    const Result thread = svcGetProcessIdOfThread(&of_thread, CUR_THREAD_HANDLE);
    const Handle event = Event();
    const Result other = event != 0 ? svcGetProcessIdOfThread(&of_event, event) : 0;
    if (event != 0) {
        svcCloseHandle(event);
    }
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               asked == 0 && thread == 0 && of_thread == process && event != 0 &&
                   (uint32_t)other == CTR_BAD_HANDLE,
               "GetProcessId returned 0x%08lx (id %lu); of this thread 0x%08lx (id %lu); of an event "
               "0x%08lx, not 0x%08lx%s",
               (unsigned long)asked, (unsigned long)process, (unsigned long)thread,
               (unsigned long)of_thread, (unsigned long)other, (unsigned long)CTR_BAD_HANDLE,
               event != 0 ? "" : " (no event was made)");
}

static void ThreadInfo(void) {
    static const char *const NAME =
        "GetThreadInfo refuses its type 0 on a thread as a bad value and on an event as a bad handle";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    s64 value = 0;
    const Result thread = svcGetThreadInfo(&value, CUR_THREAD_HANDLE, (ThreadInfoType)0);
    const Handle event = Event();
    const Result other = event != 0 ? svcGetThreadInfo(&value, event, (ThreadInfoType)0) : 0;
    if (event != 0) {
        svcCloseHandle(event);
    }
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               (uint32_t)thread == CTR_BAD_ENUM && event != 0 && (uint32_t)other == CTR_BAD_HANDLE,
               "on this thread 0x%08lx, not 0x%08lx; on an event 0x%08lx, not 0x%08lx%s",
               (unsigned long)thread, (unsigned long)CTR_BAD_ENUM, (unsigned long)other,
               (unsigned long)CTR_BAD_HANDLE, event != 0 ? "" : " (no event was made)");
}

static void HandleInfo(void) {
    static const char *const NAME =
        "GetHandleInfo 0 gives this process's creation tick, still and not after the system tick; 1 answers; "
        "3 and handle 0 are refused";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    s64 before = -1;
    s64 after = -1;
    s64 references = -1;
    s64 other = 0;
    const Result first = svcGetHandleInfo(&before, CUR_PROCESS_HANDLE, 0u);
    svcSleepThread(2000000ll);
    const Result second = svcGetHandleInfo(&after, CUR_PROCESS_HANDLE, 0u);
    const u64 now = svcGetSystemTick();
    const Result counted = svcGetHandleInfo(&references, CUR_PROCESS_HANDLE, 1u);
    const Result type = svcGetHandleInfo(&other, CUR_PROCESS_HANDLE, 3u);
    const Result none = svcGetHandleInfo(&other, 0u, 0u);
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               first == 0 && second == 0 && before >= 0 && after == before && (u64)before <= now &&
                   counted == 0 && references >= 0 && (uint32_t)type == CTR_BAD_ENUM &&
                   (uint32_t)none == CTR_BAD_HANDLE,
               "0x%08lx and 0x%08lx, tick %lld then %lld across a sleep of 2 ms, the system tick %llu after; "
               "type 1 0x%08lx (%lld); type 3 0x%08lx, not 0x%08lx; handle 0 0x%08lx, not 0x%08lx",
               (unsigned long)first, (unsigned long)second, (long long)before, (long long)after,
               (unsigned long long)now, (unsigned long)counted, (long long)references, (unsigned long)type,
               (unsigned long)CTR_BAD_ENUM, (unsigned long)none, (unsigned long)CTR_BAD_HANDLE);
}

static void DataCache(void) {
    static const char *const NAME =
        "the data cache calls take this process and refuse a thread and an event as bad handles";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    static alignas(4096) uint8_t block[4096];
    const u32 at = (u32)(uintptr_t)block;
    const Result flush = svcFlushProcessDataCache(CUR_PROCESS_HANDLE, at, sizeof(block));
    const Result store = svcStoreProcessDataCache(CUR_PROCESS_HANDLE, at, sizeof(block));
    const Result drop = svcInvalidateProcessDataCache(CUR_PROCESS_HANDLE, at, sizeof(block));
    const Result thread = svcFlushProcessDataCache(CUR_THREAD_HANDLE, at, sizeof(block));
    const Handle event = Event();
    const Result other = event != 0 ? svcStoreProcessDataCache(event, at, sizeof(block)) : 0;
    if (event != 0) {
        svcCloseHandle(event);
    }
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT,
               flush == 0 && store == 0 && drop == 0 && (uint32_t)thread == CTR_BAD_HANDLE &&
                   event != 0 && (uint32_t)other == CTR_BAD_HANDLE,
               "flush 0x%08lx, store 0x%08lx, invalidate 0x%08lx on this process; flush on this thread "
               "0x%08lx, store on an event 0x%08lx, each not 0x%08lx%s",
               (unsigned long)flush, (unsigned long)store, (unsigned long)drop, (unsigned long)thread,
               (unsigned long)other, (unsigned long)CTR_BAD_HANDLE,
               event != 0 ? "" : " (no event was made)");
}

void RunCtrSvc(void) {
    ProcessIdOfThread();
    ThreadInfo();
    HandleInfo();
    DataCache();
}
