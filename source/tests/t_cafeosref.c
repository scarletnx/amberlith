// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../cafeosref.h"
#include "../check.h"
#include "../report.h"
#include "tests.h"

// Reference checks for Wii U Cafe OS memory mirrors, coreinit kernel state and Latte IPC mailbox
// handshakes (source/cafeosref.c).

static const char *const SUITE = "reference";

static void CheckCafeOsMirrors(void) {
    const CafeOsAddr m1_v = CafeOsTranslateAddr(0xF4001000u, 4u);
    const CafeOsAddr m1_p = CafeOsTranslateAddr(0x00001000u, 4u);
    const CafeOsAddr m0_v = CafeOsTranslateAddr(0xF8000100u, 4u);
    const CafeOsAddr m0_p = CafeOsTranslateAddr(0x08000100u, 4u);
    const CafeOsAddr lc_a = CafeOsTranslateAddr(0xE0000020u, 4u);
    const CafeOsAddr lc_b = CafeOsTranslateAddr(0xFFC00020u, 4u);
    const CafeOsAddr unmapped = CafeOsTranslateAddr(0x10000000u, 4u);
    const CafeOsAddr straddle = CafeOsTranslateAddr(0xF5FFFFFEu, 4u);

    const bool ok = m1_v.valid && m1_p.valid && m1_v.region == CAFEOS_REGION_MEM1 &&
                    m1_p.region == CAFEOS_REGION_MEM1 && m1_v.phys_offset == 0x1000u &&
                    m1_p.phys_offset == 0x1000u && m0_v.valid && m0_p.valid &&
                    m0_v.region == CAFEOS_REGION_MEM0 && m0_p.region == CAFEOS_REGION_MEM0 &&
                    m0_v.phys_offset == 0x100u && m0_p.phys_offset == 0x100u && lc_a.valid &&
                    lc_b.valid && lc_a.region == CAFEOS_REGION_LOCKED_CACHE &&
                    lc_b.region == CAFEOS_REGION_LOCKED_CACHE && lc_a.phys_offset == 0x20u &&
                    lc_b.phys_offset == 0x20u && !unmapped.valid && !straddle.valid;
    CHECK_TRUE(SUITE, "cafeos: Espresso memory mirrors (MEM1, MEM0, locked cache) and bounds",
               CHECK_NONE, ok, "Espresso address mirror or boundary check disagreed");
}

static void CheckCafeOsCoreInit(void) {
    CafeOsCoreInit st;
    CafeOsCoreInitReset(&st);
    const bool set_ok = CafeOsSetThreadSpecific(&st, 3u, 0xCAFEBABEu);
    const bool set_oob = CafeOsSetThreadSpecific(&st, CAFEOS_TLS_SLOTS, 0x1234u);

    CafeOsExpHeap heap;
    CafeOsExpHeapInit(&heap, 0x10400000u, 0x00010000u);
    const uint32_t a1 = CafeOsExpHeapAlloc(&heap, 0x100u, 0x100u);
    const uint32_t a2 = CafeOsExpHeapAlloc(&heap, 0x80u, 0x40u);
    const uint32_t tail = CafeOsExpHeapAlloc(&heap, 0x200u, -0x100);
    const uint32_t bad_align = CafeOsExpHeapAlloc(&heap, 0x10u, 3);
    const uint32_t too_big = CafeOsExpHeapAlloc(&heap, 0x20000u, 0x10);

    const bool ok = st.bus_clock_hz == 248625000u && st.core_clock_hz == 1243125000u &&
                    st.mem1_addr == 0xF4000000u && st.mem1_size == 0x02000000u &&
                    st.thread_tag == 0x74487244u && set_ok && !set_oob &&
                    CafeOsGetThreadSpecific(&st, 3u) == 0xCAFEBABEu &&
                    CafeOsGetThreadSpecific(&st, CAFEOS_TLS_SLOTS) == 0u && a1 == 0x10400000u &&
                    a2 == 0x10400100u && tail == 0x1040FE00u && bad_align == 0u && too_big == 0u;
    CHECK_TRUE(SUITE,
               "cafeos: coreinit OSSystemInfo, OSGetMemBound, thread-specific slots and ExpHeap "
               "alignment",
               CHECK_NONE, ok, "coreinit defaults, TLS slots or ExpHeap alignment disagreed");
}

static void CheckCafeOsIpc(void) {
    CafeOsIpcMailbox ipc;
    CafeOsIpcReset(&ipc);
    CafeOsIpcSend(&ipc, 0x00001234u);
    char why[128] = { 0 };
    const bool good_ok = CafeOsJudgeIpcReply(&ipc, 0x00001234u, why, sizeof(why));

    CafeOsIpcMailbox bad_reply = ipc;
    bad_reply.arm_msg = 0xCAFE9999u;
    const bool bad_reply_refused = !CafeOsJudgeIpcReply(&bad_reply, 0x00001234u, why, sizeof(why));

    CafeOsIpcMailbox bad_ctrl = ipc;
    bad_ctrl.ppc_ctrl = 0x02u;
    const bool bad_ctrl_refused = !CafeOsJudgeIpcReply(&bad_ctrl, 0x00001234u, why, sizeof(why));

    CafeOsIpcMailbox bad_intsr = ipc;
    bad_intsr.intsr = 0u;
    const bool bad_intsr_refused = !CafeOsJudgeIpcReply(&bad_intsr, 0x00001234u, why, sizeof(why));

    CHECK_TRUE(SUITE, "cafeos: Latte IPC mailbox ping/reply handshake and fault rejection",
               CHECK_NONE, good_ok && bad_reply_refused && bad_ctrl_refused && bad_intsr_refused,
               "Latte IPC handshake or fault rejection disagreed");
}

void RunReferenceCafeOs(void) {
    CheckCafeOsMirrors();
    CheckCafeOsCoreInit();
    CheckCafeOsIpc();
}
