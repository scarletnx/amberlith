// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>

#include "../check.h"
#include "../report.h"
#include "../vitakernref.h"
#include "tests.h"

// Reference checks for PS Vita SceKernel wait-phase isolation and lwmutex/lwcond contracts
// (source/vitakernref.c).

static const char *const SUITE = "reference";

static void CheckVitaWaitOnce(void) {
    static const VitaKernWaitKind KINDS[4] = {
        VITAKERN_WAIT_DELAY,
        VITAKERN_WAIT_VBLANK,
        VITAKERN_WAIT_PAD,
        VITAKERN_WAIT_TOUCH,
    };
    bool ok = true;
    for (uint32_t i = 0; i < 4u; ++i) {
        VitaKernState st;
        VitaKernReset(&st);
        const int32_t r0a = VitaKernWaitOnce(&st, 0u, KINDS[i], 100ULL);
        const bool after0 = r0a == 1 && st.phase[0] == 1u && st.state[0] == VITAKERN_THR_BLOCKED &&
                            st.wait_kind[0] == KINDS[i] && st.phase[1] == 0u && st.phase[2] == 0u;
        const int32_t r1a = VitaKernWaitOnce(&st, 1u, KINDS[i], 100ULL);
        const bool after1 = r1a == 1 && st.phase[1] == 1u && st.state[1] == VITAKERN_THR_BLOCKED &&
                            st.wait_kind[1] == KINDS[i] && st.phase[2] == 0u;
        VitaKernWakeSleepers(&st);
        const int32_t r0b = VitaKernWaitOnce(&st, 0u, KINDS[i], 100ULL);
        const int32_t r1b = VitaKernWaitOnce(&st, 1u, KINDS[i], 100ULL);
        const bool done = r0b == 0 && r1b == 0 && st.phase[0] == 0u && st.phase[1] == 0u &&
                          st.state[0] == VITAKERN_THR_RUN && st.state[1] == VITAKERN_THR_RUN;
        if (!(after0 && after1 && done)) {
            ok = false;
        }
    }
    CHECK_TRUE(SUITE, "vitakern: thread wait-phase isolation across delay, vblank, pad and touch waits",
               CHECK_NONE, ok, "Vita SceKernel single-step wait-phase isolation disagreed");
}

static void CheckVitaLwCond(void) {
    VitaKernState st;
    VitaKernReset(&st);

    const bool step0 = VitaKernLwMutexLock(&st, 0u) == 0 && VitaKernLwCondWait(&st, 0u) == 1 &&
                       st.phase[0] == 1u && st.wait_kind[0] == VITAKERN_WAIT_LWCOND &&
                       st.lwmutex_owner == 0u;
    const bool step1 = VitaKernLwMutexLock(&st, 1u) == 0 && VitaKernLwCondWait(&st, 1u) == 1 &&
                       st.phase[1] == 1u && st.wait_kind[1] == VITAKERN_WAIT_LWCOND &&
                       st.lwmutex_owner == 0u;
    VitaKernLwCondBroadcast(&st);
    const bool step2 = VitaKernLwCondWait(&st, 0u) == 0 && st.phase[0] == 0u &&
                       st.lwmutex_owner == 1u;
    const bool step3 = VitaKernLwCondWait(&st, 1u) == 1 && st.phase[1] == 2u &&
                       st.state[1] == VITAKERN_THR_BLOCKED &&
                       st.wait_kind[1] == VITAKERN_WAIT_LWMUTEX && st.phase[0] == 0u &&
                       st.phase[2] == 0u;
    const bool step4 = VitaKernLwMutexUnlock(&st, 0u) == 0 && st.state[1] == VITAKERN_THR_RUN &&
                       VitaKernLwCondWait(&st, 1u) == 0 && st.phase[1] == 0u &&
                       st.lwmutex_owner == 2u && VitaKernLwMutexUnlock(&st, 1u) == 0 &&
                       st.lwmutex_owner == 0u;

    CHECK_TRUE(SUITE,
               "vitakern: lwmutex and lwcond two-phase wait, broadcast wake and ownership handoff",
               CHECK_NONE, step0 && step1 && step2 && step3 && step4,
               "Vita SceKernel lwmutex/lwcond wait or ownership handoff disagreed");
}

void RunReferenceVitaKern(void) {
    CheckVitaWaitOnce();
    CheckVitaLwCond();
}
