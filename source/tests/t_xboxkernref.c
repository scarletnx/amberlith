// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../xboxkernref.h"
#include "tests.h"

// Reference checks for Xbox / Xbox 360 / Xbox One kernel contracts (source/xboxkernref.c).

static const char *const SUITE = "reference";

static void PutBe32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void PutBe16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void CheckXboxKpcrPhysTls(void) {
    uint32_t pa_uncached = 0u, pa_cached = 0u, pa_bad = 0u;
    const bool x_unc = XboxKernTranslatePhys(0xA1234560u, &pa_uncached);
    const bool x_cac = XboxKernTranslatePhys(0xC1234560u, &pa_cached);
    const bool x_bad = XboxKernTranslatePhys(0x40000000u, &pa_bad);

    XboxTlsTable tls;
    XboxTlsReset(&tls);
    const int32_t s0 = XboxTlsAlloc(&tls);
    uint32_t got = 0u;
    const bool tls_ok = s0 == 0 && XboxTlsSet(&tls, (uint32_t)s0, 0x1234ABCDu) &&
                        XboxTlsGet(&tls, (uint32_t)s0, &got) && got == 0x1234ABCDu &&
                        XboxTlsFree(&tls, (uint32_t)s0) && !XboxTlsGet(&tls, (uint32_t)s0, &got) &&
                        !XboxTlsFree(&tls, (uint32_t)s0);

    const bool ok = XboxKernKpcrAddr(0u) == 0x80000000u && XboxKernKpcrAddr(5u) == 0x80005000u &&
                    XboxKernKpcrAddr(6u) == 0u && x_unc && pa_uncached == 0x01234560u && x_cac &&
                    pa_cached == 0x01234560u && !x_bad && tls_ok;
    CHECK_TRUE(SUITE,
               "xboxkern: Xenon 6-thread KPCR layout, physical window translation and TLS slots",
               CHECK_NONE, ok, "Xenon KPCR, physical window translation or TLS lifecycle disagreed");
}

static void CheckXboxXex2Validation(void) {
    uint8_t img[48];
    memset(img, 0, sizeof(img));
    PutBe32(img + 0u, XBOXKERN_XEX2_MAGIC);
    PutBe32(img + 4u, 1u);
    PutBe32(img + 8u, 40u);
    PutBe32(img + 20u, 1u);
    PutBe32(img + 24u, XBOXKERN_XEX2_HDR_FILE_FORMAT);
    PutBe32(img + 28u, 32u);
    PutBe32(img + 32u, 8u);

    PutBe16(img + 36u, 0u);
    PutBe16(img + 38u, 0u);
    const XboxXexResult r_plain = XboxValidateXex2Header(img, sizeof(img));

    PutBe16(img + 36u, 1u);
    PutBe16(img + 38u, 0u);
    const XboxXexResult r_enc = XboxValidateXex2Header(img, sizeof(img));

    PutBe16(img + 36u, 0u);
    PutBe16(img + 38u, 2u);
    const XboxXexResult r_lzx = XboxValidateXex2Header(img, sizeof(img));

    const XboxXexResult r_short = XboxValidateXex2Header(img, 16u);
    PutBe32(img + 0u, 0x00000000u);
    const XboxXexResult r_magic = XboxValidateXex2Header(img, sizeof(img));

    const bool ok = r_plain == XBOXKERN_XEX_OK && r_enc == XBOXKERN_XEX_ERR_ENCRYPTED &&
                    r_lzx == XBOXKERN_XEX_ERR_LZX && r_short == XBOXKERN_XEX_ERR_BAD_HEADER &&
                    r_magic == XBOXKERN_XEX_ERR_BAD_HEADER;
    CHECK_TRUE(SUITE,
               "xboxkern: XEX2 header validation refuses encrypted, LZX-compressed and truncated "
               "images",
               CHECK_NONE, ok, "XEX2 header validation disagreed");
}

static void CheckXboxKernelDpcFirmware(void) {
    XboxKernelRun run;
    XboxKernelRunReset(&run);

    const bool q_ok = XboxKernelQueueDpc(&run, 1u) && XboxKernelQueueDpc(&run, 2u);
    const uint32_t drained = XboxKernelDrainDpcs(&run);
    XboxKernelSignalVblankIrq(&run);
    const bool bad_reason = !XboxKernelReturnToFirmware(&run, 99u);
    const bool exit_ok = XboxKernelReturnToFirmware(&run, 2u);
    const bool post_halt_refused = !XboxKernelQueueDpc(&run, 3u) &&
                                   !XboxKernelReturnToFirmware(&run, 2u);
    XboxKernelSignalVblankIrq(&run);

    const bool ok = q_ok && drained == 2u && run.dpc_run_count == 2u && run.irq_run_count == 1u &&
                    bad_reason && exit_ok && run.halted && run.firmware_reason == 2u &&
                    post_halt_refused;
    CHECK_TRUE(SUITE,
               "xboxkern: Xbox kernel DPC queue, interrupt count and HalReturnToFirmware contract",
               CHECK_NONE, ok, "Xbox kernel DPC/IRQ/HalReturnToFirmware contract disagreed");
}

void RunReferenceXboxKern(void) {
    CheckXboxKpcrPhysTls();
    CheckXboxXex2Validation();
    CheckXboxKernelDpcFirmware();
}
