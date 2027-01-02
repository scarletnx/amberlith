// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Judges for the POSIX system cases in the libc family (signals, sigsuspend, SA_RESTART / EINTR,
/// file/device syscalls, and condition variable waits). Pure C11 with no OS calls, so the
/// reference suite pins every verdict on the host.

typedef struct {
    int kill_rc;
    uint32_t siginfo_count;
    int siginfo_sig;
    int expected_sig;
    int64_t siginfo_pid;
    int64_t expected_pid;
    bool pending_while_blocked;
    bool ran_while_blocked;
    bool ran_after_unblock;
    bool unblock_order_ok;
    bool resethand_ran;
    bool resethand_reset_to_dfl;
    int thread_kill_rc;
    bool thread_handler_on_target;
} PosixSignalsSeen;

typedef struct {
    int suspend_rc;
    bool suspend_eintr;
    uint32_t handled;
    bool mask_restored;
    int poll_rc;
    int poll_revents;
} PosixSigSuspendSeen;

typedef struct {
    uint32_t restart_handled;
    int64_t restart_read_rc;
    bool restart_byte_ok;
    uint32_t eintr_handled;
    int64_t eintr_read_rc;
    bool eintr_errno_eintr;
    uint32_t sleep_handled;
    int sleep_rc;
    bool sleep_errno_eintr;
    int64_t sleep_req_ns;
    int64_t sleep_rem_ns;
} PosixRestartSeen;

typedef struct {
    bool pid_positive;
    int64_t payload_len;
    int64_t write_rc;
    int64_t lseek_rc;
    int64_t read_rc;
    bool payload_match;
    int64_t fstat_size;
    int64_t stat_size;
    int unlink_rc;
    int64_t zero_expected;
    int64_t zero_read_rc;
    bool zero_all_zero;
    int64_t null_write_rc;
    int64_t null_read_rc;
} PosixFsSeen;

typedef struct {
    bool timedwait_etimedout;
    int broadcast_rc;
    uint32_t expected_waiters;
    uint32_t woken;
} PosixCondSeen;

bool PosixJudgeSignals(const PosixSignalsSeen *seen, char *out, size_t out_size);
bool PosixJudgeSigSuspend(const PosixSigSuspendSeen *seen, char *out, size_t out_size);
bool PosixJudgeRestart(const PosixRestartSeen *seen, char *out, size_t out_size);
bool PosixJudgeFs(const PosixFsSeen *seen, char *out, size_t out_size);
bool PosixJudgeCond(const PosixCondSeen *seen, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
