// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../wiiipcref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceWiiIpc(void) {
    const WiiIpcObserved good = {
        .hw_resets_default = WII_HW_RESETS_DEFAULT,
        .hw_resets_written = 0x0000a55au,
        .hw_resets_expected_write = 0x0000a55au,
        .hw_resets_restored = WII_HW_RESETS_DEFAULT,
        .reply_cmd = WII_IOS_REPLY_CMD,
        .reply_result = 0,
        .reply_orig_cmd = 1u,
        .expected_orig_cmd = 1u,
        .ppcirq_while_y1_set = WII_HW_IRQ_IPC,
        .int_acr_after_pi_w1c = true,
        .ppcirq_after_ack = 0u,
        .int_acr_after_ack = false,
    };
    char said[160];
    const bool ok = WiiJudgeIpc(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "wiiipc: Hollywood IPC judge accepts HW_RESETS, IOS reply and INT_ACR hold/ack",
               CHECK_NONE, ok && StartsWith(said, "Wii Hollywood IPC ok:"),
               "good Wii IPC gave ok=%d (%s)", (int)ok, said);

    WiiIpcObserved bad_rst = good;
    bad_rst.hw_resets_restored = 0x0000a55au;
    const bool rst_ref = !WiiJudgeIpc(&bad_rst, said, sizeof(said)) &&
                         StartsWith(said, "HW_RESETS");

    WiiIpcObserved bad_rep = good;
    bad_rep.reply_cmd = 1u;
    const bool rep_ref = !WiiJudgeIpc(&bad_rep, said, sizeof(said)) &&
                         StartsWith(said, "IOS reply header");

    WiiIpcObserved bad_hold = good;
    bad_hold.ppcirq_while_y1_set = 0u;
    const bool hold_ref = !WiiJudgeIpc(&bad_hold, said, sizeof(said)) &&
                          StartsWith(said, "HW_PPCIRQFLAG dropped");

    WiiIpcObserved bad_pi = good;
    bad_pi.int_acr_after_pi_w1c = false;
    const bool pi_ref = !WiiJudgeIpc(&bad_pi, said, sizeof(said)) &&
                        StartsWith(said, "PI_INTSR W1C cleared");

    WiiIpcObserved bad_ack = good;
    bad_ack.int_acr_after_ack = true;
    const bool ack_ref = !WiiJudgeIpc(&bad_ack, said, sizeof(said)) &&
                         StartsWith(said, "IPC IRQ stayed");

    CHECK_TRUE(SUITE, "wiiipc: Hollywood IPC judge refuses bad reset, reply, premature drop or stuck IRQ",
               CHECK_NONE, rst_ref && rep_ref && hold_ref && pi_ref && ack_ref,
               "refusals rst=%d rep=%d hold=%d pi=%d ack=%d",
               (int)rst_ref, (int)rep_ref, (int)hold_ref, (int)pi_ref, (int)ack_ref);
}
