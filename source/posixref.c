// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdio.h>

#include "posixref.h"

bool PosixJudgeSignals(const PosixSignalsSeen *seen, char *out, size_t out_size) {
    if (seen == NULL) {
        snprintf(out, out_size, "signals observation is null");
        return false;
    }
    if (seen->kill_rc != 0 || seen->siginfo_count != 1u ||
        seen->siginfo_sig != seen->expected_sig || seen->siginfo_pid != seen->expected_pid) {
        snprintf(out, out_size,
                 "SA_SIGINFO delivery wrong: kill=%d count=%u sig=%d (expected %d) pid=%lld "
                 "(expected %lld)",
                 seen->kill_rc, (unsigned)seen->siginfo_count, seen->siginfo_sig,
                 seen->expected_sig, (long long)seen->siginfo_pid, (long long)seen->expected_pid);
        return false;
    }
    if (!seen->pending_while_blocked || seen->ran_while_blocked || !seen->ran_after_unblock ||
        !seen->unblock_order_ok) {
        snprintf(out, out_size,
                 "sigprocmask/sigpending wrong: pending=%d ran_blocked=%d ran_unblocked=%d "
                 "order=%d",
                 seen->pending_while_blocked ? 1 : 0, seen->ran_while_blocked ? 1 : 0,
                 seen->ran_after_unblock ? 1 : 0, seen->unblock_order_ok ? 1 : 0);
        return false;
    }
    if (!seen->resethand_ran || !seen->resethand_reset_to_dfl) {
        snprintf(out, out_size, "SA_RESETHAND wrong: ran=%d reset_to_dfl=%d",
                 seen->resethand_ran ? 1 : 0, seen->resethand_reset_to_dfl ? 1 : 0);
        return false;
    }
    if (seen->thread_kill_rc != 0 || !seen->thread_handler_on_target) {
        snprintf(out, out_size, "pthread_kill wrong: rc=%d on_target=%d", seen->thread_kill_rc,
                 seen->thread_handler_on_target ? 1 : 0);
        return false;
    }
    snprintf(out, out_size,
             "SA_SIGINFO, sigprocmask/sigpending, SA_RESETHAND and pthread_kill matched POSIX");
    return true;
}

bool PosixJudgeSigSuspend(const PosixSigSuspendSeen *seen, char *out, size_t out_size) {
    if (seen == NULL) {
        snprintf(out, out_size, "sigsuspend observation is null");
        return false;
    }
    if (seen->suspend_rc != -1 || !seen->suspend_eintr || seen->handled != 1u ||
        !seen->mask_restored) {
        snprintf(out, out_size,
                 "sigsuspend wrong: rc=%d eintr=%d handled=%u mask_restored=%d", seen->suspend_rc,
                 seen->suspend_eintr ? 1 : 0, (unsigned)seen->handled,
                 seen->mask_restored ? 1 : 0);
        return false;
    }
    if (seen->poll_rc != 0 || seen->poll_revents != 0) {
        snprintf(out, out_size,
                 "poll after sigsuspend wrong: rc=%d revents=0x%x (expected 0 and 0)",
                 seen->poll_rc, (unsigned)seen->poll_revents);
        return false;
    }
    snprintf(out, out_size,
             "sigsuspend returned EINTR with mask restored and left subsequent poll clean");
    return true;
}

bool PosixJudgeRestart(const PosixRestartSeen *seen, char *out, size_t out_size) {
    if (seen == NULL) {
        snprintf(out, out_size, "restart observation is null");
        return false;
    }
    if (seen->restart_handled != 1u || seen->restart_read_rc != 1 || !seen->restart_byte_ok) {
        snprintf(out, out_size,
                 "SA_RESTART pipe read wrong: handled=%u rc=%lld byte_ok=%d",
                 (unsigned)seen->restart_handled, (long long)seen->restart_read_rc,
                 seen->restart_byte_ok ? 1 : 0);
        return false;
    }
    if (seen->eintr_handled != 1u || seen->eintr_read_rc != -1 || !seen->eintr_errno_eintr) {
        snprintf(out, out_size,
                 "interruptible pipe read wrong: handled=%u rc=%lld eintr=%d",
                 (unsigned)seen->eintr_handled, (long long)seen->eintr_read_rc,
                 seen->eintr_errno_eintr ? 1 : 0);
        return false;
    }
    if (seen->sleep_handled != 1u || seen->sleep_rc != -1 || !seen->sleep_errno_eintr ||
        seen->sleep_req_ns <= 0 || seen->sleep_rem_ns <= 0 ||
        seen->sleep_rem_ns >= seen->sleep_req_ns) {
        snprintf(out, out_size,
                 "nanosleep EINTR wrong: handled=%u rc=%d eintr=%d rem=%lld ns (req=%lld ns)",
                 (unsigned)seen->sleep_handled, seen->sleep_rc, seen->sleep_errno_eintr ? 1 : 0,
                 (long long)seen->sleep_rem_ns, (long long)seen->sleep_req_ns);
        return false;
    }
    snprintf(out, out_size,
             "SA_RESTART restarted pipe read, plain handler gave EINTR, nanosleep returned EINTR "
             "with %lld ns left",
             (long long)seen->sleep_rem_ns);
    return true;
}

bool PosixJudgeFs(const PosixFsSeen *seen, char *out, size_t out_size) {
    if (seen == NULL) {
        snprintf(out, out_size, "fs observation is null");
        return false;
    }
    if (!seen->pid_positive || seen->payload_len <= 0 || seen->write_rc != seen->payload_len ||
        seen->lseek_rc != 0 || seen->read_rc != seen->payload_len || !seen->payload_match ||
        seen->fstat_size != seen->payload_len || seen->stat_size != seen->payload_len ||
        seen->unlink_rc != 0) {
        snprintf(out, out_size,
                 "file I/O wrong: pid_pos=%d write=%lld lseek=%lld read=%lld match=%d fstat=%lld "
                 "stat=%lld unlink=%d (expected len %lld)",
                 seen->pid_positive ? 1 : 0, (long long)seen->write_rc, (long long)seen->lseek_rc,
                 (long long)seen->read_rc, seen->payload_match ? 1 : 0,
                 (long long)seen->fstat_size, (long long)seen->stat_size, seen->unlink_rc,
                 (long long)seen->payload_len);
        return false;
    }
    if (seen->zero_expected <= 0 || seen->zero_read_rc != seen->zero_expected ||
        !seen->zero_all_zero) {
        snprintf(out, out_size, "/dev/zero wrong: read=%lld (expected %lld) all_zero=%d",
                 (long long)seen->zero_read_rc, (long long)seen->zero_expected,
                 seen->zero_all_zero ? 1 : 0);
        return false;
    }
    if (seen->null_write_rc != seen->payload_len || seen->null_read_rc != 0) {
        snprintf(out, out_size, "/dev/null wrong: write=%lld (expected %lld) read=%lld (expected 0)",
                 (long long)seen->null_write_rc, (long long)seen->payload_len,
                 (long long)seen->null_read_rc);
        return false;
    }
    snprintf(out, out_size,
             "open/write/lseek/read/fstat/stat/unlink, /dev/zero and /dev/null matched POSIX");
    return true;
}

bool PosixJudgeCond(const PosixCondSeen *seen, char *out, size_t out_size) {
    if (seen == NULL) {
        snprintf(out, out_size, "cond observation is null");
        return false;
    }
    if (!seen->timedwait_etimedout) {
        snprintf(out, out_size, "pthread_cond_timedwait did not time out with ETIMEDOUT");
        return false;
    }
    if (seen->broadcast_rc != 0 || seen->expected_waiters == 0u ||
        seen->woken != seen->expected_waiters) {
        snprintf(out, out_size,
                 "pthread_cond_broadcast wrong: rc=%d woken=%u (expected %u)", seen->broadcast_rc,
                 (unsigned)seen->woken, (unsigned)seen->expected_waiters);
        return false;
    }
    snprintf(out, out_size, "pthread_cond_timedwait timed out and broadcast woke %u waiters",
             (unsigned)seen->woken);
    return true;
}
