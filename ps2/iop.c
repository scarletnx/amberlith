// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The PS2's iop step (docs/PS2.md): the SIF and the IOP's modules from the EE, and what the test
// module (ps2/iop/amberlith_iop.c), loaded from a buffer, answers over its RPC server. A value
// whose meaning ps2sdk documents is judged against it; a value no console has given yet is
// skipped as unreferenced, with the value. Every wait counts vertical blanks and gives up at its
// limit, saying how many it waited: on a machine where the module's code never runs, it never
// answers. A load that hangs (iopload.h) is its case's crash, and the next case runs.

#include <kernel.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifdma.h>
#include <sifrpc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "iop.h"
#include "iop_protocol.h"
#include "iopload.h"
#include "ps2dmacref.h"
#include "report.h"

static const char *const SUITE = "iop";

// The test module, built by ps2.mk and turned into this array by ps2sdk's bin2c
extern unsigned char amberlith_iop_irx[];
extern unsigned int size_amberlith_iop_irx;

// What the IOP's loadcore.h calls MODULE_RESIDENT_END, a module's start staying in memory
#define IOP_RESIDENT_END 0

static struct {
    // The test module's load, and the two of the missing module's case, each apart: a load that
    // never answered keeps its clients until its answer comes (iopload.h)
    IopLoad loads[3];
    SifRpcClientData_t client;
    bool loaded;
    bool bound;
    uint32_t bind_waited;
    unsigned char buffer[AMBERLITH_IOP_BUFFER] __attribute__((aligned(64)));
    unsigned char expected[AMBERLITH_IOP_BUFFER];
} g_iop;

/// Waits until the call or bind under way on the client ends, IOP_LOAD_WAIT seconds at most; the
/// vertical blanks that went by are in @p waited.
static bool WaitForCall(uint32_t *waited) {
    const IopWait wait = IopWaitFrom(IOP_LOAD_WAIT);
    bool done = false;
    while (!(done = SifCheckStatRpc(&g_iop.client) == 0) && !IopWaitOver(&wait)) {
    }
    *waited = IopWaited(&wait);
    return done;
}

/// Binds the client to the test module's server, as many times as it takes within the wait's
/// limit: the server is there once a bind comes back with it.
static bool BindServer(void) {
    const IopWait wait = IopWaitFrom(IOP_LOAD_WAIT);
    while (!IopWaitOver(&wait)) {
        uint32_t waited = 0;
        if (SifBindRpc(&g_iop.client, AMBERLITH_IOP_SID, SIF_RPC_M_NOWAIT) < 0 ||
            !WaitForCall(&waited)) {
            break;
        }
        if (g_iop.client.server != NULL) {
            g_iop.bind_waited = IopWaited(&wait);
            return true;
        }
    }
    g_iop.bind_waited = IopWaited(&wait);
    return false;
}

/// Skips @p name where the module's server never bound, with how long the step waited for it, or
/// where the module was not loaded in this run.
static void SkipUnbound(const char *name) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    if (!g_iop.loaded) {
        ReportSkip(SUITE, name, REPORT_REASON_DEPENDS,
                   "the test module was not loaded in this run: its case did not start");
        return;
    }
    char detail[160];
    snprintf(detail, sizeof(detail),
             "the test module's RPC server (0x%08x) did not bind in %lu vertical blanks",
             AMBERLITH_IOP_SID, (unsigned long)g_iop.bind_waited);
    ReportSkip(SUITE, name, REPORT_REASON_UNAVAILABLE, detail);
}

// After SifInitRpc the IOP has set CMDINIT in SMFLAG: ps2sdk's sceSifInitCmd reads SMFLAG until
// that bit is up before it goes on (libkernel's sif_cmd_main.o; sifdma.h names the bits); the rest
// of the register is the console's to say.
static void CheckSifInit(void) {
    static const char NAME[] = "sif.init: SMFLAG has CMDINIT once the EE's RPC is up";
    static const char WHOLE[] = "sif.init: the whole of SMFLAG once the EE's RPC is up";
    const uint32_t flag = (uint32_t)SifGetReg(SIF_REG_SMFLAG);
    if (ReportStart(SUITE, NAME)) {
        CHECK_TRUE(SUITE, NAME, CHECK_NONE, (flag & SIF_STAT_CMDINIT) != 0u,
                   "SMFLAG is 0x%08lx, without CMDINIT (0x%08x)", (unsigned long)flag,
                   SIF_STAT_CMDINIT);
    }
    if (ReportStart(SUITE, WHOLE)) {
        char detail[160];
        snprintf(detail, sizeof(detail), "SMFLAG is 0x%08lx after SifInitRpc",
                 (unsigned long)flag);
        ReportSkip(SUITE, WHOLE, REPORT_REASON_UNREFERENCED, detail);
    }
}

// A module from a buffer: the BIOS's LOADFILE takes one once ps2sdk's patch is in, the module's
// _start returns MODULE_RESIDENT_END (loadcore.h), and its arguments arrive as the EE gave them.
static void CheckLoadStart(void) {
    static const char LOAD[] =
        "module.load_start: the test module loads from a buffer and stays resident";
    static const char ARGS[] = "module.load_start: the module's argv holds the three arguments";
    static const char ARGV0[] = "module.load_start: argv[0] of a module loaded from a buffer";
    if (!ReportStart(SUITE, LOAD)) {
        SkipUnbound(ARGS);
        SkipUnbound(ARGV0);
        return;
    }
    g_iop.loaded = true;
    const int patched = sbv_patch_enable_lmb();
    IopLoadOutcome load;
    IopLoadBuffer(&g_iop.loads[0], amberlith_iop_irx, size_amberlith_iop_irx, AMBERLITH_IOP_ARGS,
                  AMBERLITH_IOP_ARGS_LENGTH, IOP_LOAD_RUN, &load);
    if (load.end != IOP_LOAD_DONE) {
        char detail[300];
        IopLoadSay(&load, detail, sizeof(detail));
        if (load.end == IOP_LOAD_HUNG) {
            ReportSkip(SUITE, LOAD, REPORT_REASON_CRASHED, detail);
        } else {
            CHECK_TRUE(SUITE, LOAD, CHECK_NONE, false, "%s; sbv_patch_enable_lmb gave %d", detail,
                       patched);
        }
        static const char WHY[] = "the test module's load did not end in this run";
        if (ReportStart(SUITE, ARGS)) {
            ReportSkip(SUITE, ARGS, REPORT_REASON_DEPENDS, WHY);
        }
        if (ReportStart(SUITE, ARGV0)) {
            ReportSkip(SUITE, ARGV0, REPORT_REASON_DEPENDS, WHY);
        }
        return;
    }
    CHECK_TRUE(SUITE, LOAD, CHECK_NONE, load.id > 0 && load.result == IOP_RESIDENT_END,
               "LOADFILE's load of the %u-byte module from a buffer gave id %d, the module's "
               "start %d (resident is %d); sbv_patch_enable_lmb gave %d",
               size_amberlith_iop_irx, load.id, load.result, IOP_RESIDENT_END, patched);
    g_iop.bound = BindServer();
    if (!g_iop.bound) {
        SkipUnbound(ARGS);
        SkipUnbound(ARGV0);
        return;
    }
    if (!ReportStart(SUITE, ARGS)) {
        return;
    }
    static AmberlithIopStarted started __attribute__((aligned(64)));
    memset(&started, 0, sizeof(started));
    uint32_t waited = 0;
    int called = SifCallRpc(&g_iop.client, AMBERLITH_IOP_STARTED, SIF_RPC_M_NOWAIT, NULL, 0,
                            &started, sizeof(started), NULL, NULL);
    if (called >= 0 && !WaitForCall(&waited)) {
        char detail[160];
        snprintf(detail, sizeof(detail),
                 "the module's server took the call and had not answered after %lu vertical "
                 "blanks", (unsigned long)waited);
        ReportSkip(SUITE, ARGS, REPORT_REASON_UNAVAILABLE, detail);
        if (ReportStart(SUITE, ARGV0)) {
            ReportSkip(SUITE, ARGV0, REPORT_REASON_DEPENDS,
                       "the arguments' call did not come back");
        }
        return;
    }
    // argv[0] first, then a, bc and def, each with its nought
    const char *const first_end = memchr(started.argv, '\0', sizeof(started.argv));
    const size_t first = first_end != NULL ? (size_t)(first_end - started.argv) + 1u : 0u;
    const bool rest = first > 0u && first + AMBERLITH_IOP_ARGS_LENGTH <= sizeof(started.argv) &&
                      memcmp(started.argv + first, AMBERLITH_IOP_ARGS,
                             AMBERLITH_IOP_ARGS_LENGTH) == 0;
    CHECK_TRUE(SUITE, ARGS, CHECK_NONE, called >= 0 && started.argc == 4 && rest,
               "the call gave %d; argc %d (4 expected), the arguments after argv[0] %s", called,
               started.argc, rest ? "a, bc, def" : "not a, bc, def");
    if (ReportStart(SUITE, ARGV0)) {
        if (called < 0 || started.argc != 4 || !rest) {
            ReportSkip(SUITE, ARGV0, REPORT_REASON_DEPENDS,
                       "the module's arguments did not come back as they were given");
        } else {
            char detail[200];
            snprintf(detail, sizeof(detail), "argv[0] is \"%.*s\"", (int)first - 1,
                     started.argv);
            ReportSkip(SUITE, ARGV0, REPORT_REASON_UNREFERENCED, detail);
        }
    }
}

// What fails: a path no device has, and a buffer that is no module. loadfile.h documents an error
// for each; which error is the console's to say.
static void CheckLoadMissing(void) {
    static const char FAIL[] =
        "module.load_missing: a missing path and a buffer that is no module fail";
    static const char ERRORS[] = "module.load_missing: the errors a missing module gives";
    if (!ReportStart(SUITE, FAIL)) {
        return;
    }
    IopLoadOutcome loads[2];
    IopLoadPath(&g_iop.loads[1], "host:none.irx", IOP_LOAD_RUN, &loads[0]);
    static unsigned char NOT_A_MODULE[64] __attribute__((aligned(16)));
    memset(NOT_A_MODULE, 'x', sizeof(NOT_A_MODULE));
    IopLoadBuffer(&g_iop.loads[2], NOT_A_MODULE, sizeof(NOT_A_MODULE), nullptr, 0, IOP_LOAD_RUN,
                  &loads[1]);
    static const char *const WHAT[2] = { "host:none.irx", "the buffer of 64 'x'" };
    for (int i = 0; i < 2; ++i) {
        if (loads[i].end == IOP_LOAD_DONE) {
            continue;
        }
        char said[300];
        IopLoadSay(&loads[i], said, sizeof(said));
        char detail[360];
        snprintf(detail, sizeof(detail), "%s: %s", WHAT[i], said);
        if (loads[i].end == IOP_LOAD_HUNG) {
            ReportSkip(SUITE, FAIL, REPORT_REASON_CRASHED, detail);
        } else {
            CHECK_TRUE(SUITE, FAIL, CHECK_NONE, false, "%s", detail);
        }
        if (ReportStart(SUITE, ERRORS)) {
            ReportSkip(SUITE, ERRORS, REPORT_REASON_DEPENDS,
                       "a load of the case before did not end");
        }
        return;
    }
    const int missing = loads[0].id;
    const int junk = loads[1].id;
    CHECK_TRUE(SUITE, FAIL, CHECK_NONE, missing < 0 && junk < 0,
               "host:none.irx gave %d, the buffer of 64 'x' %d; both should be negative", missing,
               junk);
    if (ReportStart(SUITE, ERRORS)) {
        char detail[160];
        snprintf(detail, sizeof(detail), "host:none.irx gives %d, a buffer of 64 'x' %d", missing,
                 junk);
        ReportSkip(SUITE, ERRORS, REPORT_REASON_UNREFERENCED, detail);
    }
}

// The server's answer: each size's bytes back reversed, in the same buffer, waited for and polled
// with SIF_RPC_M_NOWAIT.
static void CheckRoundtrip(void) {
    static const char NOWAIT[] =
        "rpc.roundtrip: buffers of 0 to 65536 bytes come back reversed, each call polled";
    static const char WAIT[] = "rpc.roundtrip: the same with calls that wait for their answer";
    if (!g_iop.bound) {
        SkipUnbound(NOWAIT);
        SkipUnbound(WAIT);
        return;
    }
    static const uint32_t SIZES[] = { 0u, 1u, 15u, 16u, 4096u, 65536u };
    // Without waiting first, each call polled within the wait's limit; the call that waits has no
    // limit of its own, so it comes only once the server has answered every size
    bool answered = false;
    for (int pass = 0; pass < 2; ++pass) {
        const bool nowait = pass == 0;
        if (!ReportStart(SUITE, nowait ? NOWAIT : WAIT)) {
            continue;
        }
        if (!nowait && !answered) {
            ReportSkip(SUITE, WAIT, REPORT_REASON_DEPENDS,
                       "the calls without waiting did not all come back, so a call that waits "
                       "could wait for ever");
            break;
        }
        char wrong[160] = "";
        for (size_t s = 0; s < sizeof(SIZES) / sizeof(SIZES[0]) && wrong[0] == '\0'; ++s) {
            const uint32_t size = SIZES[s];
            for (uint32_t i = 0; i < size; ++i) {
                g_iop.buffer[i] = (unsigned char)(i * 7u + size + (uint32_t)pass);
                g_iop.expected[size - 1u - i] = g_iop.buffer[i];
            }
            const int called = SifCallRpc(&g_iop.client, AMBERLITH_IOP_REVERSE,
                                          nowait ? SIF_RPC_M_NOWAIT : 0, g_iop.buffer,
                                          (int)size, g_iop.buffer, (int)size, NULL, NULL);
            uint32_t waited = 0;
            const bool done = !nowait || WaitForCall(&waited);
            if (called < 0 || !done) {
                snprintf(wrong, sizeof(wrong), "%lu bytes: the call gave %d%s",
                         (unsigned long)size, called,
                         done ? "" : ", and it had not ended after the wait's limit");
                if (!done) {
                    snprintf(wrong + strlen(wrong), sizeof(wrong) - strlen(wrong),
                             " of %lu vertical blanks", (unsigned long)waited);
                }
            } else if (memcmp(g_iop.buffer, g_iop.expected, size) != 0) {
                uint32_t at = 0;
                while (at < size && g_iop.buffer[at] == g_iop.expected[at]) {
                    ++at;
                }
                snprintf(wrong, sizeof(wrong), "%lu bytes: byte %lu came back 0x%02x, 0x%02x "
                         "expected", (unsigned long)size, (unsigned long)at, g_iop.buffer[at],
                         g_iop.expected[at]);
            }
        }
        CHECK_TRUE(SUITE, nowait ? NOWAIT : WAIT, CHECK_NONE, wrong[0] == '\0', "%s", wrong);
        answered = wrong[0] == '\0';
    }
}

// EE DMAC CPCOND0 (D_PCR / D_STAT CIS) and D_ENABLEW.CPND hold/release over VIF0 (channel 0)
// with a 1-qword NOP transfer (EE User's Manual, "DMAC").
static uint32_t ReadCpcond0(void) {
    uint32_t cond = 0u;
    __asm__ volatile(
        ".set noreorder\n"
        "bc0t 1f\n"
        "nop\n"
        "b 2f\n"
        "move %0, $zero\n"
        "1:\n"
        "li %0, 1\n"
        "2:\n"
        ".set reorder\n"
        : "=r"(cond));
    return cond;
}

static void CheckDmacCpcond(void) {
    static const char NAME[] =
        "dmac.cpcond0: D_PCR/D_STAT CIS drive CPCOND0 and D_ENABLEW.CPND holds and releases VIF0 DMA";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    static alignas(16) uint32_t vif0_nops[4] = { 0u, 0u, 0u, 0u };
    volatile uint32_t *const d_ctrl = (volatile uint32_t *)(uintptr_t)0x1000e000u;
    volatile uint32_t *const d_stat = (volatile uint32_t *)(uintptr_t)0x1000e010u;
    volatile uint32_t *const d_pcr = (volatile uint32_t *)(uintptr_t)0x1000e020u;
    volatile uint32_t *const d_enablew = (volatile uint32_t *)(uintptr_t)0x1000f590u;
    volatile uint32_t *const ch0_chcr = (volatile uint32_t *)(uintptr_t)0x10008000u;
    volatile uint32_t *const ch0_madr = (volatile uint32_t *)(uintptr_t)0x10008010u;
    volatile uint32_t *const ch0_qwc = (volatile uint32_t *)(uintptr_t)0x10008020u;

    SyncDCache(vif0_nops, (void *)(vif0_nops + 4));
    const uint32_t saved_pcr = *d_pcr;
    Ps2DmacCpcondObserved obs = { 0 };
    obs.d_ctrl_dmae = *d_ctrl & 1u;
    *d_pcr = 0u;
    obs.cpcond_none = ReadCpcond0();

    // Clear VIF0 (channel 0) CIS and select channel 0 in D_PCR.
    *d_stat = 1u;
    *d_pcr = 1u;
    obs.cpcond_selected_clear = ReadCpcond0();

    // Transfer 1 qword of VIF0 NOPs and wait for CHCR.STR to clear.
    *ch0_madr = (uint32_t)(uintptr_t)vif0_nops & 0x1fffffffu;
    *ch0_qwc = 1u;
    *ch0_chcr = 0x101u;
    for (uint32_t spin = 0u; spin < 100000u && (*ch0_chcr & 0x100u) != 0u; ++spin) {
    }
    obs.cpcond_selected_done = ReadCpcond0();

    // Select both VIF0 and VIF1 while VIF1 CIS is clear.
    *d_stat = 2u;
    *d_pcr = 3u;
    obs.cpcond_both_one_clear = ReadCpcond0();

    // Hold DMA with D_ENABLEW.CPND (bit 16), start channel 0, verify held, then release.
    *d_pcr = 1u;
    *d_stat = 1u;
    *d_enablew = 0x10000u;
    *ch0_madr = (uint32_t)(uintptr_t)vif0_nops & 0x1fffffffu;
    *ch0_qwc = 1u;
    *ch0_chcr = 0x101u;
    obs.chcr_str_held = (*ch0_chcr >> 8) & 1u;
    obs.cpcond_held = ReadCpcond0();

    *d_enablew = 0u;
    for (uint32_t spin = 0u; spin < 100000u && (*ch0_chcr & 0x100u) != 0u; ++spin) {
    }
    obs.chcr_str_released = (*ch0_chcr >> 8) & 1u;
    obs.cpcond_released = ReadCpcond0();

    *d_stat = 1u;
    *d_pcr = saved_pcr;

    char said[160];
    const bool ok = Ps2JudgeDmacCpcond(&obs, said, sizeof(said));
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, ok, "%s", said);
}

void RunPs2Iop(void) {
    IopWaitsBegin();
    SifInitRpc(0);
    CheckSifInit();
    CheckDmacCpcond();
    CheckLoadStart();
    CheckLoadMissing();
    CheckRoundtrip();
    IopWaitsEnd();
}
