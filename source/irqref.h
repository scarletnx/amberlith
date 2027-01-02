// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Host reference judge for interrupt controller semantics:
//  - ARM GICv2 distributor/CPU interface: TYPER, Group 0 FIQ vs Group 1 IRQ,
//    non-secure priority/PMR view scaling, IAR special IDs (1022/1023), SGI
//    source encoding and NSATT filtering, preemption, and EOImodeS split DIR;
//  - 8259A PIC vector offset, in-service blocking, special mask mode, and
//    withdrawn interrupt requests.

#define GICV2_IAR_NS_GROUP1 1022u
#define GICV2_IAR_SPURIOUS  1023u

/// Converts a non-secure GICv2 priority/PMR byte into the secure internal view:
/// (ns_prio >> 1) | 0x80.
uint8_t Gicv2NsToSecurePrio(uint8_t ns_prio);

/// Converts a secure Group 1 priority/PMR byte (>= 0x80) into the non-secure
/// view: (sec_prio << 1) & 0xFF (returns 0 if sec_prio < 0x80).
uint8_t Gicv2SecureToNsPrio(uint8_t sec_prio);

/// Encodes a GICv2 SGI IAR value: (src_cpu << 10) | sgi_id.
uint32_t Gicv2SgiIar(uint8_t src_cpu, uint8_t sgi_id);

/// Observed GICv2 secure Group 0 FIQ and non-secure Group 1 IRQ routing state.
typedef struct {
    uint32_t typer_low11;
    uint32_t itargetsr_cpu2;
    uint32_t secure_iar_spi64;
    uint32_t secure_iar_spurious;
    uint32_t rpr_idle;
    uint32_t gicd_ctlr_ns;
    uint32_t gicd_ctlr_sec;
    uint8_t pmr_sec_from_f0;
    uint8_t prio_sec_from_a0;
    uint32_t secure_iar_no_ackctl;
    uint32_t ns_iar_spi64;
} Gicv2RoutingObserved;

/// Observed GICv2 preemption, SGI, and EOImodeS split priority-drop state.
typedef struct {
    uint32_t bpr_min;
    uint32_t sgi5_from_cpu1_iar;
    uint32_t sgi_nsatt_mismatch_pending;
    uint32_t preempt_iar_spi41;
    uint32_t rpr_after_spi41_eoi;
    uint32_t active_after_eoimodes_eoi;
    uint32_t active_after_dir;
    uint32_t fiq_masked_at_pmr48;
} Gicv2PreemptObserved;

/// Observed 8259A PIC vector, in-service priority, special mask mode, and withdraw state.
typedef struct {
    int32_t ir1_vector;
    int32_t pending_ir5_while_ir1_in_service;
    int32_t pending_ir5_special_mask;
    int32_t pending_ir5_after_exit_special_mask;
    int32_t pending_after_withdraw;
} Pic8259Observed;

/// Judges GICv2 identification, Group 0/1 routing, and non-secure views.
bool Gicv2JudgeRouting(const Gicv2RoutingObserved *obs, char *out, size_t out_size);

/// Judges GICv2 BPR clamping, SGI NSATT/source IDs, preemption, and EOImodeS.
bool Gicv2JudgePreempt(const Gicv2PreemptObserved *obs, char *out, size_t out_size);

/// Judges 8259A PIC vectoring, in-service masking, special mask mode, and withdrawal.
bool Pic8259Judge(const Pic8259Observed *obs, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
