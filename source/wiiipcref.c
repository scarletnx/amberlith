// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wiiipcref.h"

#include <stdio.h>

bool WiiJudgeIpc(const WiiIpcObserved *obs, char *out, size_t out_size) {
    if (obs == NULL) {
        snprintf(out, out_size, "null observation");
        return false;
    }
    if (obs->hw_resets_default != WII_HW_RESETS_DEFAULT ||
        obs->hw_resets_written != obs->hw_resets_expected_write ||
        obs->hw_resets_restored != WII_HW_RESETS_DEFAULT) {
        snprintf(out, out_size, "HW_RESETS lifecycle wrong: def=0x%08lx wr=0x%08lx rst=0x%08lx",
                 (unsigned long)obs->hw_resets_default,
                 (unsigned long)obs->hw_resets_written,
                 (unsigned long)obs->hw_resets_restored);
        return false;
    }
    if (obs->reply_cmd != WII_IOS_REPLY_CMD || obs->reply_result < 0 ||
        obs->reply_orig_cmd != obs->expected_orig_cmd) {
        snprintf(out, out_size, "IOS reply header wrong: cmd=%lu res=%ld orig=%lu",
                 (unsigned long)obs->reply_cmd, (long)obs->reply_result,
                 (unsigned long)obs->reply_orig_cmd);
        return false;
    }
    if ((obs->ppcirq_while_y1_set & WII_HW_IRQ_IPC) == 0u) {
        snprintf(out, out_size, "HW_PPCIRQFLAG dropped IPC bit while Y1&IY1 stayed set: 0x%08lx",
                 (unsigned long)obs->ppcirq_while_y1_set);
        return false;
    }
    if (!obs->int_acr_after_pi_w1c) {
        snprintf(out, out_size, "PI_INTSR W1C cleared INT_ACR while HW_PPCIRQFLAG remained pending");
        return false;
    }
    if ((obs->ppcirq_after_ack & WII_HW_IRQ_IPC) != 0u || obs->int_acr_after_ack) {
        snprintf(out, out_size, "IPC IRQ stayed asserted after Y1/Y2 ack: flag=0x%08lx acr=%d",
                 (unsigned long)obs->ppcirq_after_ack, (int)obs->int_acr_after_ack);
        return false;
    }
    snprintf(out, out_size, "Wii Hollywood IPC ok: resets=0x%08lx reply=%lu/%ld/%lu ack=1",
             (unsigned long)obs->hw_resets_restored, (unsigned long)obs->reply_cmd,
             (long)obs->reply_result, (unsigned long)obs->reply_orig_cmd);
    return true;
}
