// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Host reference judge for USB host controller core (SETUP packet decoding,
// root-hub port indexing, xHCI 1.2 capabilities/reset/event TRBs), USB 1.1 HID
// boot keyboard enumeration, and serial controller rail CRC-8 framing.

/// Decoded 8-byte USB 2.0 SETUP packet fields.
typedef struct {
    uint8_t bm_request_type;
    uint8_t b_request;
    uint16_t w_value;
    uint16_t w_index;
    uint16_t w_length;
} UsbSetupPacket;

/// Decodes an 8-byte USB SETUP packet from its low and high 32-bit LE words.
UsbSetupPacket UsbDecodeSetup(uint32_t lo, uint32_t hi);

/// Decodes a root-hub port index from MMIO @p offset given @p base, @p count,
/// and @p stride (4 for OHCI/EHCI, 16 for xHCI). Returns @p invalid on OOB or
/// misaligned offset.
uint32_t UsbPortIndex(uint32_t offset, uint32_t base, uint32_t count,
                      uint32_t stride, uint32_t invalid);

/// Observed xHCI 1.2 capability and operational reset state (2 USB2 + 2 USB3 ports).
typedef struct {
    uint32_t caplength_hciversion;
    uint32_t hcsparams1;
    uint32_t hccparams1;
    uint32_t usbcmd_reset;
    uint32_t usbsts_reset;
    uint32_t portsc_reset;
    uint32_t imod_reset;
    uint32_t usbcmd_allones_mask;
    uint32_t dcbaap_lo_allones;
} XhciResetObserved;

/// Observed USB 1.1 HID Boot Keyboard enumeration and report state.
typedef struct {
    uint8_t addr_before_status;
    uint8_t addr_after_status;
    uint8_t dev_desc_len;
    uint8_t dev_desc_b0;
    uint8_t dev_desc_b1;
    uint8_t active_cfg;
    uint8_t keycode_up;
    uint8_t keycode_enter;
} UsbHidKbdObserved;

/// Judges xHCI 1.2 capability, reset, and register-mask invariants.
bool XhciJudgeReset(const XhciResetObserved *obs, char *out, size_t out_size);

/// Encodes an xHCI Command Completion Event TRB word 2 and word 3 (cycle bit excluded).
void XhciCompletionTrbWords(uint8_t completion_code, uint8_t slot_id,
                            uint32_t *dw2, uint32_t *dw3);

/// Judges USB 1.1 HID Boot Keyboard enumeration and keycode mapping invariants.
bool UsbHidJudgeKbd(const UsbHidKbdObserved *obs, char *out, size_t out_size);

/// Computes the 8-bit serial rail CRC (polynomial 0x8D, MSB-first, init 0).
uint8_t SerialRailCrc8(const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif
