// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../posixref.h"
#include "../report.h"
#include "tests.h"

// The POSIX system judges against observations worked out by hand from POSIX.1-2008: every valid
// observation passes and each wrong errno, mask, signal target, size or wake count is refused.

static const char *const SUITE = "reference";

static void CheckPosixSignalsJudge(void) {
    char said[192];
    const PosixSignalsSeen good = {
        .kill_rc = 0,
        .siginfo_count = 1u,
        .siginfo_sig = 10,
        .expected_sig = 10,
        .siginfo_pid = 4242,
        .expected_pid = 4242,
        .pending_while_blocked = true,
        .ran_while_blocked = false,
        .ran_after_unblock = true,
        .unblock_order_ok = true,
        .resethand_ran = true,
        .resethand_reset_to_dfl = true,
        .thread_kill_rc = 0,
        .thread_handler_on_target = true,
    };
    const bool ok = PosixJudgeSignals(&good, said, sizeof(said)) &&
                    strstr(said, "SA_SIGINFO, sigprocmask/sigpending") == said;

    PosixSignalsSeen bad_pid = good;
    bad_pid.siginfo_pid = 0;
    const bool no_pid = !PosixJudgeSignals(&bad_pid, said, sizeof(said)) &&
                        strstr(said, "SA_SIGINFO delivery wrong:") == said;

    PosixSignalsSeen leaked = good;
    leaked.ran_while_blocked = true;
    const bool no_mask = !PosixJudgeSignals(&leaked, said, sizeof(said)) &&
                         strstr(said, "sigprocmask/sigpending wrong:") == said;

    PosixSignalsSeen sticky = good;
    sticky.resethand_reset_to_dfl = false;
    const bool no_reset = !PosixJudgeSignals(&sticky, said, sizeof(said)) &&
                          strstr(said, "SA_RESETHAND wrong:") == said;

    PosixSignalsSeen wrong_tid = good;
    wrong_tid.thread_handler_on_target = false;
    const bool no_tid = !PosixJudgeSignals(&wrong_tid, said, sizeof(said)) &&
                        strstr(said, "pthread_kill wrong:") == said;

    CHECK_TRUE(SUITE,
               "posix: signals judge accepts valid delivery and refuses wrong siginfo, mask, "
               "resethand or target thread",
               CHECK_NONE, ok && no_pid && no_mask && no_reset && no_tid,
               "ok %d no_pid %d no_mask %d no_reset %d no_tid %d; last \"%s\"", ok, no_pid,
               no_mask, no_reset, no_tid, said);
}

static void CheckPosixSigSuspendAndRestartJudges(void) {
    char said[192];
    const PosixSigSuspendSeen susp_good = {
        .suspend_rc = -1,
        .suspend_eintr = true,
        .handled = 1u,
        .mask_restored = true,
        .poll_rc = 0,
        .poll_revents = 0,
    };
    const bool susp_ok = PosixJudgeSigSuspend(&susp_good, said, sizeof(said)) &&
                         strstr(said, "sigsuspend returned EINTR") == said;

    PosixSigSuspendSeen susp_mask = susp_good;
    susp_mask.mask_restored = false;
    const bool susp_bad_mask = !PosixJudgeSigSuspend(&susp_mask, said, sizeof(said)) &&
                               strstr(said, "sigsuspend wrong:") == said;

    PosixSigSuspendSeen susp_poll = susp_good;
    susp_poll.poll_rc = 1;
    susp_poll.poll_revents = 1;
    const bool susp_bad_poll = !PosixJudgeSigSuspend(&susp_poll, said, sizeof(said)) &&
                               strstr(said, "poll after sigsuspend wrong:") == said;

    const PosixRestartSeen rest_good = {
        .restart_handled = 1u,
        .restart_read_rc = 1,
        .restart_byte_ok = true,
        .eintr_handled = 1u,
        .eintr_read_rc = -1,
        .eintr_errno_eintr = true,
        .sleep_handled = 1u,
        .sleep_rc = -1,
        .sleep_errno_eintr = true,
        .sleep_req_ns = 2000000000LL,
        .sleep_rem_ns = 1500000000LL,
    };
    const bool rest_ok = PosixJudgeRestart(&rest_good, said, sizeof(said)) &&
                         strstr(said, "SA_RESTART restarted pipe read") == said;

    PosixRestartSeen rest_no_restart = rest_good;
    rest_no_restart.restart_read_rc = -1;
    const bool rest_bad_sa = !PosixJudgeRestart(&rest_no_restart, said, sizeof(said)) &&
                             strstr(said, "SA_RESTART pipe read wrong:") == said;

    PosixRestartSeen rest_no_eintr = rest_good;
    rest_no_eintr.eintr_errno_eintr = false;
    const bool rest_bad_eintr = !PosixJudgeRestart(&rest_no_eintr, said, sizeof(said)) &&
                                strstr(said, "interruptible pipe read wrong:") == said;

    PosixRestartSeen rest_no_rem = rest_good;
    rest_no_rem.sleep_rem_ns = 0;
    const bool rest_bad_sleep = !PosixJudgeRestart(&rest_no_rem, said, sizeof(said)) &&
                                strstr(said, "nanosleep EINTR wrong:") == said;

    CHECK_TRUE(SUITE,
               "posix: sigsuspend and SA_RESTART judges accept POSIX outcomes and refuse mask, "
               "poll, EINTR or nanosleep defects",
               CHECK_NONE,
               susp_ok && susp_bad_mask && susp_bad_poll && rest_ok && rest_bad_sa &&
                   rest_bad_eintr && rest_bad_sleep,
               "susp(%d,%d,%d) rest(%d,%d,%d,%d); last \"%s\"", susp_ok, susp_bad_mask,
               susp_bad_poll, rest_ok, rest_bad_sa, rest_bad_eintr, rest_bad_sleep, said);
}

static void CheckPosixFsAndCondJudges(void) {
    char said[192];
    const PosixFsSeen fs_good = {
        .pid_positive = true,
        .payload_len = 26,
        .write_rc = 26,
        .lseek_rc = 0,
        .read_rc = 26,
        .payload_match = true,
        .fstat_size = 26,
        .stat_size = 26,
        .unlink_rc = 0,
        .zero_expected = 64,
        .zero_read_rc = 64,
        .zero_all_zero = true,
        .null_write_rc = 26,
        .null_read_rc = 0,
    };
    const bool fs_ok = PosixJudgeFs(&fs_good, said, sizeof(said)) &&
                       strstr(said, "open/write/lseek/read/fstat/stat/unlink") == said;

    PosixFsSeen fs_stat = fs_good;
    fs_stat.fstat_size = 0;
    const bool fs_bad_stat = !PosixJudgeFs(&fs_stat, said, sizeof(said)) &&
                             strstr(said, "file I/O wrong:") == said;

    PosixFsSeen fs_zero = fs_good;
    fs_zero.zero_all_zero = false;
    const bool fs_bad_zero = !PosixJudgeFs(&fs_zero, said, sizeof(said)) &&
                             strstr(said, "/dev/zero wrong:") == said;

    PosixFsSeen fs_null = fs_good;
    fs_null.null_read_rc = 1;
    const bool fs_bad_null = !PosixJudgeFs(&fs_null, said, sizeof(said)) &&
                             strstr(said, "/dev/null wrong:") == said;

    const PosixCondSeen cond_good = {
        .timedwait_etimedout = true,
        .broadcast_rc = 0,
        .expected_waiters = 2u,
        .woken = 2u,
    };
    const bool cond_ok = PosixJudgeCond(&cond_good, said, sizeof(said)) &&
                         strstr(said, "pthread_cond_timedwait timed out") == said;

    PosixCondSeen cond_no_to = cond_good;
    cond_no_to.timedwait_etimedout = false;
    const bool cond_bad_to = !PosixJudgeCond(&cond_no_to, said, sizeof(said)) &&
                             strstr(said, "pthread_cond_timedwait did not time out") == said;

    PosixCondSeen cond_short = cond_good;
    cond_short.woken = 1u;
    const bool cond_bad_wake = !PosixJudgeCond(&cond_short, said, sizeof(said)) &&
                               strstr(said, "pthread_cond_broadcast wrong:") == said;

    CHECK_TRUE(SUITE,
               "posix: filesystem and condition variable judges accept valid results and refuse "
               "stat, device or wake defects",
               CHECK_NONE,
               fs_ok && fs_bad_stat && fs_bad_zero && fs_bad_null && cond_ok && cond_bad_to &&
                   cond_bad_wake,
               "fs(%d,%d,%d,%d) cond(%d,%d,%d); last \"%s\"", fs_ok, fs_bad_stat, fs_bad_zero,
               fs_bad_null, cond_ok, cond_bad_to, cond_bad_wake, said);
}

void RunReferencePosix(void) {
    CheckPosixSignalsJudge();
    CheckPosixSigSuspendAndRestartJudges();
    CheckPosixFsAndCondJudges();
}
