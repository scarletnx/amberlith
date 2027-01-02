// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../usbhidref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceUsbHid(void) {
    const UsbSetupPacket p = UsbDecodeSetup(0x01000680u, 0x00120000u);
    const bool setup_ok = p.bm_request_type == 0x80u && p.b_request == 0x06u &&
                          p.w_value == 0x0100u && p.w_index == 0u && p.w_length == 18u;
    const bool ports_ok = UsbPortIndex(0x54u, 0x54u, 4u, 4u, 15u) == 0u &&
                          UsbPortIndex(0x60u, 0x54u, 4u, 4u, 15u) == 3u &&
                          UsbPortIndex(0x64u, 0x54u, 4u, 4u, 15u) == 15u &&
                          UsbPortIndex(0x450u, 0x440u, 4u, 16u, 255u) == 1u &&
                          UsbPortIndex(0x444u, 0x440u, 4u, 16u, 255u) == 255u;
    CHECK_TRUE(SUITE, "usbhid: SETUP packet decode and OHCI/xHCI port stride indexing match USB specs",
               CHECK_NONE, setup_ok && ports_ok,
               "setup_ok=%d ports_ok=%d", (int)setup_ok, (int)ports_ok);

    const XhciResetObserved good_xhci = {
        .caplength_hciversion = 0x01000040u,
        .hcsparams1 = 0x04000120u,
        .hccparams1 = 0x00080001u,
        .usbcmd_reset = 0u,
        .usbsts_reset = 1u,
        .portsc_reset = 0x2A0u,
        .imod_reset = 4000u,
        .usbcmd_allones_mask = 0xC0Cu,
        .dcbaap_lo_allones = 0xFFFFFFC0u,
    };
    char said[160];
    const bool xhci_ok = XhciJudgeReset(&good_xhci, said, sizeof(said)) &&
                         StartsWith(said, "xHCI reset ok:");
    XhciResetObserved bad_dcbaap = good_xhci;
    bad_dcbaap.dcbaap_lo_allones = 0xFFFFFFFFu;
    const bool dcbaap_refused = !XhciJudgeReset(&bad_dcbaap, said, sizeof(said)) &&
                                StartsWith(said, "DCBAAP_LO mask");
    uint32_t dw2 = 0u, dw3 = 0u;
    XhciCompletionTrbWords(1u, 3u, &dw2, &dw3);
    CHECK_TRUE(SUITE, "usbhid: xHCI reset judge and Command Completion Event TRB encoding match xHCI 1.2",
               CHECK_NONE,
               xhci_ok && dcbaap_refused && dw2 == 0x01000000u && dw3 == 0x03008400u,
               "xhci_ok=%d dcbaap_refused=%d dw2=0x%08x dw3=0x%08x",
               (int)xhci_ok, (int)dcbaap_refused, (unsigned)dw2, (unsigned)dw3);

    const UsbHidKbdObserved good_kbd = {
        .addr_before_status = 0u,
        .addr_after_status = 2u,
        .dev_desc_len = 18u,
        .dev_desc_b0 = 0x12u,
        .dev_desc_b1 = 0x01u,
        .active_cfg = 1u,
        .keycode_up = 0x52u,
        .keycode_enter = 0x28u,
    };
    const bool kbd_ok = UsbHidJudgeKbd(&good_kbd, said, sizeof(said)) &&
                        StartsWith(said, "USB HID kbd ok:");
    UsbHidKbdObserved early_addr = good_kbd;
    early_addr.addr_before_status = 2u;
    const bool addr_refused = !UsbHidJudgeKbd(&early_addr, said, sizeof(said)) &&
                              StartsWith(said, "SET_ADDRESS timing");
    static const uint8_t rail_body[49] = {
        0x30u, 0x7Fu, 0x40u, 0x00u, 0x00u, 0x00u, 0x65u, 0xF7u, 0x81u, 0x00u,
        0x00u, 0x00u, 0xC0u, 0x23u, 0x01u, 0xE2u, 0xFFu, 0x3Eu, 0x10u, 0x0Au,
        0x00u, 0xD6u, 0xFFu, 0xD0u, 0xFFu, 0x23u, 0x01u, 0xE1u, 0xFFu, 0x37u,
        0x10u, 0x0Au, 0x00u, 0xD6u, 0xFFu, 0xCFu, 0xFFu, 0x29u, 0x01u, 0xDDu,
        0xFFu, 0x34u, 0x10u, 0x0Au, 0x00u, 0xD7u, 0xFFu, 0xCEu, 0xFFu,
    };
    static const uint8_t rail_hdr[6] = { 0x92u, 0x00u, 0x31u, 0x00u, 0x00u, 0xE9u };
    const uint8_t crc_body = SerialRailCrc8(rail_body, sizeof(rail_body));
    const uint8_t crc_hdr = SerialRailCrc8(rail_hdr, sizeof(rail_hdr));
    CHECK_TRUE(SUITE, "usbhid: HID boot keyboard enumeration and serial rail CRC-8 match captured frames",
               CHECK_NONE,
               kbd_ok && addr_refused && crc_body == 0xE9u && crc_hdr == 0x2Eu,
               "kbd=%d addr_refused=%d crc_body=0x%02x crc_hdr=0x%02x",
               (int)kbd_ok, (int)addr_refused, (unsigned)crc_body, (unsigned)crc_hdr);
}
