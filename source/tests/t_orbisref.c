// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>

#include "../check.h"
#include "../orbisref.h"
#include "../report.h"
#include "tests.h"

// Reference checks for Orbis (PS4) kernel HLE contracts (source/orbisref.c).

static const char *const SUITE = "reference";

static void CheckOrbisDmemAlias(void) {
    OrbisDmemState st;
    OrbisDmemReset(&st);

    uint32_t off = 0u;
    const int32_t r_alloc = OrbisDmemAlloc(&st, 0x20000u, 0x4000u, &off);
    uint64_t p1 = 0ULL, p2 = 0ULL, res = 0ULL, p3 = 0ULL, p4 = 0ULL;
    const int32_t r_m1 = OrbisMapDirectMemory(&st, &p1, 0x10000u, 0u, off);
    const int32_t r_m2 = OrbisMapDirectMemory(&st, &p2, 0x10000u, 0u, off);

    uint32_t v_p2 = 0u, v_p1 = 0u;
    const bool w1 = OrbisMemWrite32(&st, p1 + 0x100u, 0x11223344u);
    const bool rd1 = OrbisMemRead32(&st, p2 + 0x100u, &v_p2);
    const bool w2 = OrbisMemWrite32(&st, p2 + 0x2004u, 0x55667788u);
    const bool rd2 = OrbisMemRead32(&st, p1 + 0x2004u, &v_p1);

    const int32_t r_res = OrbisReserveVirtualRange(&st, 0x10000u, 0x4000u, &res);
    p3 = res;
    const int32_t r_m3 = OrbisMapDirectMemory(&st, &p3, 0x10000u, ORBIS_MAP_FIXED, off + 0x10000u);
    const int32_t r_m4 = OrbisMapDirectMemory(&st, &p4, 0x10000u, 0u, off + 0x10000u);

    uint32_t v_p4 = 0u, v_p3 = 0u;
    const bool w3 = OrbisMemWrite32(&st, p3 + 0x3008u, 0xCAFEBABEu);
    const bool rd3 = OrbisMemRead32(&st, p4 + 0x3008u, &v_p4);
    const bool w4 = OrbisMemWrite32(&st, p4 + 0x4010u, 0xDEADBEEFu);
    const bool rd4 = OrbisMemRead32(&st, p3 + 0x4010u, &v_p3);

    const int32_t r_u2 = OrbisMunmap(&st, p2, 0x10000u);
    const int32_t r_u3 = OrbisMunmap(&st, p3, 0x10000u);
    uint32_t v_after_p1a = 0u, v_after_p1b = 0u, v_after_p4 = 0u, v_dead = 0u;
    const bool p1_kept = OrbisMemRead32(&st, p1 + 0x100u, &v_after_p1a) &&
                         OrbisMemRead32(&st, p1 + 0x2004u, &v_after_p1b) &&
                         v_after_p1a == 0x11223344u && v_after_p1b == 0x55667788u;
    const bool p3_unmapped = !OrbisMemRead32(&st, p3 + 0x3008u, &v_dead) &&
                             !OrbisMemWrite32(&st, p3 + 0x3008u, 0x99999999u);
    const bool p4_kept = OrbisMemRead32(&st, p4 + 0x3008u, &v_after_p4) &&
                         v_after_p4 == 0xCAFEBABEu;
    const int32_t r_rel = OrbisReleaseDirectMemory(&st, off, 0x20000u);

    const bool ok = r_alloc == 0 && r_m1 == 0 && r_m2 == 0 && p1 != p2 && w1 && rd1 &&
                    v_p2 == 0x11223344u && w2 && rd2 && v_p1 == 0x55667788u && r_res == 0 &&
                    r_m3 == 0 && p3 == res && r_m4 == 0 && p3 != p4 && w3 && rd3 &&
                    v_p4 == 0xCAFEBABEu && w4 && rd4 && v_p3 == 0xDEADBEEFu && r_u2 == 0 &&
                    r_u3 == 0 && p1_kept && p3_unmapped && p4_kept && r_rel == 0;
    CHECK_TRUE(SUITE,
               "orbis: direct memory non-fixed and MAP_FIXED aliasing, coherency and unmap "
               "isolation",
               CHECK_NONE, ok, "Orbis direct-memory alias coherency or unmap isolation disagreed");
}

static void CheckOrbisUltWaitPhase(void) {
    OrbisUltState st;
    OrbisUltReset(&st);

    // Thread 0 locks mutex and waits on condvar (phase 1, mutex released).
    const bool s0 = OrbisUltMutexLock(&st, 0u) == 0 && OrbisUltCondWait(&st, 0u) == 1 &&
                    st.phase[0] == 1u && st.state[0] == ORBIS_ULT_THR_BLOCKED &&
                    st.wait_kind[0] == ORBIS_ULT_WAIT_COND && st.phase[1] == 0u &&
                    st.phase[2] == 0u && st.mutex_owner == 0u;

    // Thread 1 locks mutex and waits on condvar (phase 1, mutex released).
    const bool s1 = OrbisUltMutexLock(&st, 1u) == 0 && OrbisUltCondWait(&st, 1u) == 1 &&
                    st.phase[1] == 1u && st.state[1] == ORBIS_ULT_THR_BLOCKED &&
                    st.wait_kind[1] == ORBIS_ULT_WAIT_COND && st.phase[2] == 0u &&
                    st.mutex_owner == 0u && st.cond_waiters == 2u;

    // Thread 2 broadcasts; thread 0 retakes mutex and finishes wait.
    OrbisUltCondSignalAll(&st);
    const bool s2 = OrbisUltCondWait(&st, 0u) == 0 && st.phase[0] == 0u && st.mutex_owner == 1u &&
                    st.cond_waiters == 0u;

    // Thread 1 resumes from phase 1 while thread 0 holds the mutex: must block in phase 2 on its
    // own slot without modifying thread 0's or thread 2's phase.
    const bool s3 = OrbisUltCondWait(&st, 1u) == 1 && st.phase[1] == 2u &&
                    st.state[1] == ORBIS_ULT_THR_BLOCKED &&
                    st.wait_kind[1] == ORBIS_ULT_WAIT_MUTEX && st.phase[0] == 0u &&
                    st.phase[2] == 0u && st.mutex_owner == 1u && st.mutex_waiters == 1u;

    // Thread 0 unlocks; thread 1 retakes mutex and completes.
    const bool s4 = OrbisUltMutexUnlock(&st, 0u) == 0 && st.state[1] == ORBIS_ULT_THR_RUN &&
                    OrbisUltCondWait(&st, 1u) == 0 && st.phase[1] == 0u && st.mutex_owner == 2u &&
                    OrbisUltMutexUnlock(&st, 1u) == 0 && st.mutex_owner == 0u;

    CHECK_TRUE(SUITE, "orbis: libSceUlt condvar two-phase wait preserves caller phase on mutex retake",
               CHECK_NONE, s0 && s1 && s2 && s3 && s4,
               "libSceUlt condvar two-phase wait or mutex retake disagreed");
}

static void CheckOrbisLibkernel(void) {
    const OrbisSysResult f_getfd = OrbisFcntl(1, ORBIS_FCNTL_F_GETFD, 0);
    const OrbisSysResult f_getfl_in = OrbisFcntl(0, ORBIS_FCNTL_F_GETFL, 0);
    const OrbisSysResult f_getfl_err = OrbisFcntl(2, ORBIS_FCNTL_F_GETFL, 0);
    const OrbisSysResult f_dupfd = OrbisFcntl(1, ORBIS_FCNTL_F_DUPFD, 0);
    const OrbisSysResult f_badfd = OrbisFcntl(40, ORBIS_FCNTL_F_GETFD, 0);

    const OrbisSysResult c_pid = OrbisCpusetGetAffinity(ORBIS_CPU_LEVEL_WHICH, ORBIS_CPU_WHICH_PID,
                                                        -1, 16u);
    const OrbisSysResult c_tid = OrbisCpusetGetAffinity(ORBIS_CPU_LEVEL_WHICH, ORBIS_CPU_WHICH_TID,
                                                        -1, 16u);
    const OrbisSysResult c_small = OrbisCpusetGetAffinity(ORBIS_CPU_LEVEL_WHICH,
                                                          ORBIS_CPU_WHICH_PID, -1, 8u);
    const OrbisSysResult c_large = OrbisCpusetGetAffinity(ORBIS_CPU_LEVEL_WHICH,
                                                          ORBIS_CPU_WHICH_PID, -1, 32u);
    const OrbisSysResult c_root = OrbisCpusetGetAffinity(1, ORBIS_CPU_WHICH_PID, -1, 16u);
    const OrbisSysResult c_esrch = OrbisCpusetGetAffinity(ORBIS_CPU_LEVEL_WHICH,
                                                          ORBIS_CPU_WHICH_PID, 5, 16u);

    const bool ok = f_getfd.ret == 0 && f_getfl_in.ret == 0 && f_getfl_err.ret == 1 &&
                    f_dupfd.ret == -1 && f_dupfd.err == ORBIS_ERR_ENOSYS && f_badfd.ret == -1 &&
                    f_badfd.err == ORBIS_ERR_EBADF && c_pid.ret == 0 &&
                    c_pid.mask_lo == ORBIS_CPU_MASK_7CORES && c_pid.mask_hi == 0ULL &&
                    c_tid.ret == 0 && c_small.ret == -1 && c_small.err == ORBIS_ERR_ERANGE &&
                    c_large.ret == -1 && c_large.err == ORBIS_ERR_EINVAL && c_root.ret == -1 &&
                    c_root.err == ORBIS_ERR_EINVAL && c_esrch.ret == -1 &&
                    c_esrch.err == ORBIS_ERR_ESRCH &&
                    OrbisProcessTimeCounter(3200000ULL) == 3200000ULL &&
                    ORBIS_PROC_TIME_FREQ_HZ == 1600000000ULL;
    CHECK_TRUE(SUITE, "orbis: libkernel fcntl, cpuset_getaffinity and process counter contracts",
               CHECK_NONE, ok, "Orbis libkernel fcntl, cpuset_getaffinity or counter disagreed");
}

void RunReferenceOrbis(void) {
    CheckOrbisDmemAlias();
    CheckOrbisUltWaitPhase();
    CheckOrbisLibkernel();
}
