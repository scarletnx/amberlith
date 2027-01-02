// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "irqref.h"

#include <stdio.h>

uint8_t Gicv2NsToSecurePrio(uint8_t ns_prio) {
    return (uint8_t)((ns_prio >> 1) | 0x80u);
}

uint8_t Gicv2SecureToNsPrio(uint8_t sec_prio) {
    if (sec_prio < 0x80u) {
        return 0u;
    }
    return (uint8_t)((sec_prio << 1) & 0xFFu);
}

uint32_t Gicv2SgiIar(uint8_t src_cpu, uint8_t sgi_id) {
    return (((uint32_t)src_cpu & 0x7u) << 10) | ((uint32_t)sgi_id & 0x3FFu);
}

bool Gicv2JudgeRouting(const Gicv2RoutingObserved *obs, char *out, size_t out_size) {
    if (obs->typer_low11 != 0x466u || obs->itargetsr_cpu2 != 0x04040404u) {
        snprintf(out, out_size, "GICv2 ID TYPER=0x%03x ITARGETSR=0x%08x",
                 (unsigned)obs->typer_low11, (unsigned)obs->itargetsr_cpu2);
        return false;
    }
    if (obs->secure_iar_spi64 != 64u || obs->secure_iar_spurious != GICV2_IAR_SPURIOUS ||
        obs->rpr_idle != 0xFFu) {
        snprintf(out, out_size, "GICv2 secure FIQ IAR=%u/%u RPR=0x%02x",
                 (unsigned)obs->secure_iar_spi64, (unsigned)obs->secure_iar_spurious, (unsigned)obs->rpr_idle);
        return false;
    }
    if (obs->gicd_ctlr_ns != 1u || obs->gicd_ctlr_sec != 3u) {
        snprintf(out, out_size, "GICv2 GICD_CTLR ns=%u sec=%u, expected 1/3",
                 (unsigned)obs->gicd_ctlr_ns, (unsigned)obs->gicd_ctlr_sec);
        return false;
    }
    if (obs->pmr_sec_from_f0 != 0xF8u || obs->prio_sec_from_a0 != 0xD0u) {
        snprintf(out, out_size, "GICv2 NS priority scaling PMR=0x%02x prio=0x%02x",
                 (unsigned)obs->pmr_sec_from_f0, (unsigned)obs->prio_sec_from_a0);
        return false;
    }
    if (obs->secure_iar_no_ackctl != GICV2_IAR_NS_GROUP1 || obs->ns_iar_spi64 != 64u) {
        snprintf(out, out_size, "GICv2 Group 1 IAR sec=%u ns=%u, expected 1022/64",
                 (unsigned)obs->secure_iar_no_ackctl, (unsigned)obs->ns_iar_spi64);
        return false;
    }
    snprintf(out, out_size, "GICv2 routing ok: TYPER=0x466, FIQ/IRQ views and IAR 1022/1023 verified");
    return true;
}

bool Gicv2JudgePreempt(const Gicv2PreemptObserved *obs, char *out, size_t out_size) {
    if (obs->bpr_min != 2u) {
        snprintf(out, out_size, "GICv2 BPR minimum %u, expected 2", (unsigned)obs->bpr_min);
        return false;
    }
    if (obs->sgi5_from_cpu1_iar != 0x405u || obs->sgi_nsatt_mismatch_pending != 0u) {
        snprintf(out, out_size, "GICv2 SGI IAR=0x%x nsatt_mismatch=%u",
                 (unsigned)obs->sgi5_from_cpu1_iar, (unsigned)obs->sgi_nsatt_mismatch_pending);
        return false;
    }
    if (obs->preempt_iar_spi41 != 41u || obs->rpr_after_spi41_eoi != 0x40u) {
        snprintf(out, out_size, "GICv2 preemption IAR=%u RPR=0x%02x, expected 41/0x40",
                 (unsigned)obs->preempt_iar_spi41, (unsigned)obs->rpr_after_spi41_eoi);
        return false;
    }
    if (obs->active_after_eoimodes_eoi == 0u || obs->active_after_dir != 0u ||
        obs->fiq_masked_at_pmr48 != 0u) {
        snprintf(out, out_size, "GICv2 EOImodeS active=%u/%u fiq_pmr48=%u",
                 (unsigned)obs->active_after_eoimodes_eoi, (unsigned)obs->active_after_dir,
                 (unsigned)obs->fiq_masked_at_pmr48);
        return false;
    }
    snprintf(out, out_size, "GICv2 preemption ok: SGI NSATT, nested RPR, and EOImodeS DIR verified");
    return true;
}

bool Pic8259Judge(const Pic8259Observed *obs, char *out, size_t out_size) {
    if (obs->ir1_vector != 9) {
        snprintf(out, out_size, "8259A IR1 vector %d, expected 9", (int)obs->ir1_vector);
        return false;
    }
    if (obs->pending_ir5_while_ir1_in_service != -1) {
        snprintf(out, out_size, "8259A IR5 while IR1 in service %d, expected -1",
                 (int)obs->pending_ir5_while_ir1_in_service);
        return false;
    }
    if (obs->pending_ir5_special_mask != 5 || obs->pending_ir5_after_exit_special_mask != -1) {
        snprintf(out, out_size, "8259A special mask mode %d/%d, expected 5/-1",
                 (int)obs->pending_ir5_special_mask, (int)obs->pending_ir5_after_exit_special_mask);
        return false;
    }
    if (obs->pending_after_withdraw != -1) {
        snprintf(out, out_size, "8259A withdrawn IR5 %d, expected -1",
                 (int)obs->pending_after_withdraw);
        return false;
    }
    snprintf(out, out_size, "8259A PIC ok: vector 9, in-service block, special mask, and withdraw");
    return true;
}
