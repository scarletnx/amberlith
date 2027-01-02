// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "usbhidref.h"

#include <stdio.h>

UsbSetupPacket UsbDecodeSetup(uint32_t lo, uint32_t hi) {
    UsbSetupPacket p;
    p.bm_request_type = (uint8_t)(lo & 0xFFu);
    p.b_request = (uint8_t)((lo >> 8) & 0xFFu);
    p.w_value = (uint16_t)((lo >> 16) & 0xFFFFu);
    p.w_index = (uint16_t)(hi & 0xFFFFu);
    p.w_length = (uint16_t)((hi >> 16) & 0xFFFFu);
    return p;
}

uint32_t UsbPortIndex(uint32_t offset, uint32_t base, uint32_t count,
                      uint32_t stride, uint32_t invalid) {
    if (stride == 0u || offset < base) {
        return invalid;
    }
    const uint32_t delta = offset - base;
    if ((delta % stride) != 0u) {
        return invalid;
    }
    const uint32_t idx = delta / stride;
    return idx < count ? idx : invalid;
}

bool XhciJudgeReset(const XhciResetObserved *obs, char *out, size_t out_size) {
    if (obs->caplength_hciversion != 0x01000040u) {
        snprintf(out, out_size, "CAPLENGTH/HCIVERSION 0x%08x, expected 0x01000040",
                 (unsigned)obs->caplength_hciversion);
        return false;
    }
    if (obs->hcsparams1 != 0x04000120u) {
        snprintf(out, out_size, "HCSPARAMS1 0x%08x, expected 0x04000120",
                 (unsigned)obs->hcsparams1);
        return false;
    }
    if (obs->hccparams1 != 0x00080001u) {
        snprintf(out, out_size, "HCCPARAMS1 0x%08x, expected 0x00080001",
                 (unsigned)obs->hccparams1);
        return false;
    }
    if (obs->usbcmd_reset != 0u || obs->usbsts_reset != 1u) {
        snprintf(out, out_size, "USBCMD/USBSTS reset 0x%x/0x%x, expected 0/1 (HCHalted)",
                 (unsigned)obs->usbcmd_reset, (unsigned)obs->usbsts_reset);
        return false;
    }
    if (obs->portsc_reset != 0x2A0u) {
        snprintf(out, out_size, "PORTSC reset 0x%x, expected 0x2a0 (PP|RxDetect)",
                 (unsigned)obs->portsc_reset);
        return false;
    }
    if (obs->imod_reset != 4000u) {
        snprintf(out, out_size, "IMOD reset %u, expected 4000", (unsigned)obs->imod_reset);
        return false;
    }
    if (obs->usbcmd_allones_mask != 0xC0Cu) {
        snprintf(out, out_size, "USBCMD writable mask 0x%x, expected 0xc0c",
                 (unsigned)obs->usbcmd_allones_mask);
        return false;
    }
    if (obs->dcbaap_lo_allones != 0xFFFFFFC0u) {
        snprintf(out, out_size, "DCBAAP_LO mask 0x%08x, expected 0xffffffc0",
                 (unsigned)obs->dcbaap_lo_allones);
        return false;
    }
    snprintf(out, out_size, "xHCI reset ok: 4 ports, HCHalted, IMOD=4000, aligned DCBAAP");
    return true;
}

void XhciCompletionTrbWords(uint8_t completion_code, uint8_t slot_id,
                            uint32_t *dw2, uint32_t *dw3) {
    *dw2 = (uint32_t)completion_code << 24;
    *dw3 = ((uint32_t)slot_id << 24) | (33u << 10);
}

bool UsbHidJudgeKbd(const UsbHidKbdObserved *obs, char *out, size_t out_size) {
    if (obs->addr_before_status != 0u || obs->addr_after_status != 2u) {
        snprintf(out, out_size, "SET_ADDRESS timing before=%u after=%u, expected 0 then 2",
                 (unsigned)obs->addr_before_status, (unsigned)obs->addr_after_status);
        return false;
    }
    if (obs->dev_desc_len != 18u || obs->dev_desc_b0 != 0x12u || obs->dev_desc_b1 != 0x01u) {
        snprintf(out, out_size, "device descriptor len=%u b0=0x%02x b1=0x%02x, expected 18/0x12/0x01",
                 (unsigned)obs->dev_desc_len, (unsigned)obs->dev_desc_b0, (unsigned)obs->dev_desc_b1);
        return false;
    }
    if (obs->active_cfg != 1u) {
        snprintf(out, out_size, "active configuration %u, expected 1", (unsigned)obs->active_cfg);
        return false;
    }
    if (obs->keycode_up != 0x52u || obs->keycode_enter != 0x28u) {
        snprintf(out, out_size, "HID keycodes up=0x%02x enter=0x%02x, expected 0x52/0x28",
                 (unsigned)obs->keycode_up, (unsigned)obs->keycode_enter);
        return false;
    }
    snprintf(out, out_size, "USB HID kbd ok: addr deferred to status, desc=18B, keys=0x52/0x28");
    return true;
}

uint8_t SerialRailCrc8(const uint8_t *data, size_t len) {
    uint8_t c = 0u;
    for (size_t i = 0; i < len; ++i) {
        c ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            if ((c & 0x80u) != 0u) {
                c = (uint8_t)(((c << 1) & 0xFFu) ^ 0x8Du);
            } else {
                c = (uint8_t)((c << 1) & 0xFFu);
            }
        }
    }
    return c;
}
