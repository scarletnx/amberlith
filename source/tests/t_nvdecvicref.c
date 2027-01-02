// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>

#include "../check.h"
#include "../nvdecvicref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

void RunReferenceNvdecVic(void) {
    const uint32_t set_vic = Host1xSetClass(0x5Du, 0u, 0u);
    const uint32_t set_nvdec = Host1xSetClass(0xF0u, 0u, 0u);
    const uint32_t incr_exec = Host1xOpcodeCount(HOST1X_OP_INCR, 0x0C0u, 1u);
    const uint32_t imm_sync = Host1xImm(0x000u, (1u << 8) | 0x12u);
    uint32_t iova_arg = 0u;
    const bool aligned_ok = NvdecVicEncodeIova(0x12345600ull, &iova_arg) && iova_arg == 0x00123456u;
    const bool unaligned_refused = !NvdecVicEncodeIova(0x12345604ull, &iova_arg);
    const bool sync_ok = Host1xSyncptReached(5u, 5u) &&
                         Host1xSyncptReached(0x00000002u, 0xFFFFFFFEu) &&
                         !Host1xSyncptReached(0xFFFFFFFEu, 0x00000002u);
    CHECK_TRUE(SUITE, "nvdecvic: Host1x opcodes, 32-bit syncpoint wrap and 256-byte IOVA shift match hardware",
               CHECK_NONE,
               set_vic == 0x00001740u && set_nvdec == 0x00003C00u &&
               incr_exec == 0x10C00001u && imm_sync == 0x40000112u &&
               aligned_ok && unaligned_refused && sync_ok,
               "vic=0x%08x nvdec=0x%08x incr=0x%08x imm=0x%08x aligned=%d unaligned=%d sync=%d",
               (unsigned)set_vic, (unsigned)set_nvdec, (unsigned)incr_exec, (unsigned)imm_sync,
               (int)aligned_ok, (int)unaligned_refused, (int)sync_ok);

    const uint32_t rgb565_red = DcRgb565ToRgba(0xF800u);
    const uint32_t rgb565_grn = DcRgb565ToRgba(0x07E0u);
    const uint32_t rgb565_blu = DcRgb565ToRgba(0x001Fu);
    const uint32_t over_straight = DcBlendOver(0x800000FFu, 0xFF00FF00u, false);
    const uint32_t over_premult = DcBlendOver(0x80000080u, 0xFF00FF00u, true);
    const uint32_t k1_blend = DcBlendK1(0xFF0000FFu, 0xFF00FF00u, 0x80u);
    const uint32_t stream[2] = { rgb565_red, rgb565_blu };
    const uint32_t h1 = DcHashRgbaWords(stream, 2u);
    const uint32_t swapped[2] = { rgb565_blu, rgb565_red };
    const uint32_t h2 = DcHashRgbaWords(swapped, 2u);
    CHECK_TRUE(SUITE, "nvdecvic: display controller RGB565 expansion, src-over/K1 blend and FNV-1a pixel hash match",
               CHECK_NONE,
               rgb565_red == 0xFF0000FFu && rgb565_grn == 0xFF00FF00u &&
               rgb565_blu == 0xFFFF0000u &&
               over_straight == 0x80007F80u && over_premult == 0x80007F80u &&
               k1_blend == 0x80007F80u && h1 != h2,
               "rgb565=0x%08x/0x%08x/0x%08x over=0x%08x/0x%08x k1=0x%08x h=0x%08x/0x%08x",
               (unsigned)rgb565_red, (unsigned)rgb565_grn, (unsigned)rgb565_blu, (unsigned)over_straight, (unsigned)over_premult, (unsigned)k1_blend, (unsigned)h1, (unsigned)h2);
}
