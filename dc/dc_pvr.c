// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast dc_pvr suite: PowerVR2 CLX2 chip ID, 64-bit VRAM R/W, 32-bit/64-bit
// VRAM bank interleave, Palette RAM, Fog table, Border colour register, SPG
// scanline counter, and Tile Accelerator (TA) opaque list submission via Store Queues.

#include <stdint.h>

#include "dc_io.h"

constexpr uint32_t PVR_CLX2_ID = 0x17FD11DBu;

static void TaSendPacket(const uint32_t words[8]) {
    const uint32_t qacr = (PVR_TA_FIFO_PHYS >> 24) & 0x1Cu;
    SH4_QACR0 = qacr;
    SH4_QACR1 = qacr;
    volatile uint32_t *sq = (volatile uint32_t *)SH4_SQ_BASE;
    for (uint32_t i = 0; i < 8u; ++i) {
        sq[i] = words[i];
    }
    __asm__ volatile("pref @%0" : : "r"(sq) : "memory");
}

void RunDcPvr(void) {
    // 1. Hardware chip ID
    const uint32_t id = PVR_ID;
    DcCheck("dc_pvr", "pvr_id_clx2", id == PVR_CLX2_ID, id, PVR_CLX2_ID);

    // 2. 64-bit VRAM read/write
    PVR_VRAM64[0] = 0x12345678u;
    PVR_VRAM64[1] = 0x9ABCDEF0u;
    const uint32_t v0 = PVR_VRAM64[0];
    const uint32_t v1 = PVR_VRAM64[1];
    DcCheck("dc_pvr", "vram64_rw", v0 == 0x12345678u && v1 == 0x9ABCDEF0u, v0, 0x12345678u);

    // 3. 32-bit vs 64-bit VRAM bank interleave:
    //    64-bit offsets 0x1000..0x100C (word indices 0x400..0x403) interleave across
    //    32-bit Bank 0 (0xA4000800/+4, word indices 0x200, 0x201) and
    //    32-bit Bank 1 (0xA4400800/+4, word indices 0x100200, 0x100201).
    PVR_VRAM64[0x400u] = 0xB0000001u;
    PVR_VRAM64[0x401u] = 0xB1000001u;
    PVR_VRAM64[0x402u] = 0xB0000002u;
    PVR_VRAM64[0x403u] = 0xB1000002u;
    const uint32_t b0_w0 = PVR_VRAM32[0x000200u];
    const uint32_t b1_w0 = PVR_VRAM32[0x100200u];
    const uint32_t b0_w1 = PVR_VRAM32[0x000201u];
    const uint32_t b1_w1 = PVR_VRAM32[0x100201u];
    const bool interleave_ok = b0_w0 == 0xB0000001u && b1_w0 == 0xB1000001u &&
                               b0_w1 == 0xB0000002u && b1_w1 == 0xB1000002u;
    DcCheck("dc_pvr", "vram32_64_interleave", interleave_ok, b1_w0, 0xB1000001u);

    // 4. Palette RAM (1024 entries at 0xA05F9000)
    PVR_PALETTE_RAM[0] = 0x00112233u;
    PVR_PALETTE_RAM[1023] = 0x00AABBCCu;
    const uint32_t pal0 = PVR_PALETTE_RAM[0] & 0x00FFFFFFu;
    const uint32_t pal1 = PVR_PALETTE_RAM[1023] & 0x00FFFFFFu;
    DcCheck("dc_pvr", "palette_ram_rw",
            pal0 == 0x00112233u && pal1 == 0x00AABBCCu, pal1, 0x00AABBCCu);

    // 5. Fog table (128 entries at 0xA05F8200, low 16 bits active)
    PVR_FOG_TABLE[0] = 0x0000AA55u;
    PVR_FOG_TABLE[127] = 0x000033CCu;
    const uint32_t fog0 = PVR_FOG_TABLE[0] & 0xFFFFu;
    const uint32_t fog1 = PVR_FOG_TABLE[127] & 0xFFFFu;
    DcCheck("dc_pvr", "fog_table_rw", fog0 == 0xAA55u && fog1 == 0x33CCu,
            (fog0 << 16) | fog1, 0xAA5533CCu);

    // 6. Border colour register read/write
    PVR_VO_BORDER_COL = 0x00123456u;
    const uint32_t border = PVR_VO_BORDER_COL & 0x00FFFFFFu;
    DcCheck("dc_pvr", "border_col_rw", border == 0x00123456u, border, 0x00123456u);

    // 7. Configure NTSC SPG (525 lines, 858 clocks/line) and verify scanline counter moves
    PVR_SPG_LOAD = (524u << 16) | 857u;
    PVR_SPG_HBLANK = (857u << 16) | 126u;
    PVR_SPG_VBLANK = (516u << 16) | 36u;
    PVR_SPG_WIDTH = (0x1Fu << 22) | (0x031Du << 12) | (0x15u << 8) | 0x3Fu;
    PVR_SPG_CONTROL = 0x00000100u;
    PVR_VO_CONTROL = 0x00160000u;

    const uint32_t line0 = PVR_SPG_STATUS & 0x3FFu;
    uint32_t line1 = line0;
    for (uint32_t i = 0; i < 65536u && line1 == line0; ++i) {
        line1 = PVR_SPG_STATUS & 0x3FFu;
    }
    DcCheck("dc_pvr", "spg_scanline_moves", line1 != line0, line1, line0);

    // 8. Tile Accelerator (TA) opaque list submission via Store Queues
    PVR_SOFTRESET = 0x00000001u;
    PVR_SOFTRESET = 0x00000000u;

    PVR_TA_OL_BASE = 0x00100000u;
    PVR_TA_OL_LIMIT = 0x00180000u;
    PVR_TA_ISP_BASE = 0x00200000u;
    PVR_TA_ISP_LIMIT = 0x00300000u;
    PVR_TA_GLOB_TILE = (14u << 16) | 19u; // 20 x 15 tiles (640x480)
    PVR_TA_ALLOC_CTRL = 0x00000001u;      // 32-byte opaque OPB, upward
    PVR_TA_NEXT_OPB_INIT = 0x00100000u + 20u * 15u * 32u;

    SB_ISTNRM = SB_ISTNRM_TA_OPAQUE;
    PVR_TA_LIST_INIT = 0x80000000u;
    [[maybe_unused]] const uint32_t flush_ta = PVR_TA_LIST_INIT;

    static const uint32_t POLY_HDR[8] = {
        0x80840000u, 0x90800000u, 0x20800440u, 0u, 0u, 0u, 0u, 0u,
    };
    static const uint32_t VTX0[8] = {
        0xE0000000u, 0x42C80000u, 0x42C80000u, 0x3F800000u, 0u, 0u, 0xFFFF0000u, 0u,
    };
    static const uint32_t VTX1[8] = {
        0xE0000000u, 0x43480000u, 0x42C80000u, 0x3F800000u, 0u, 0u, 0xFF00FF00u, 0u,
    };
    static const uint32_t VTX2[8] = {
        0xF0000000u, 0x43160000u, 0x43480000u, 0x3F800000u, 0u, 0u, 0xFF0000FFu, 0u,
    };
    static const uint32_t EOL[8] = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };

    TaSendPacket(POLY_HDR);
    TaSendPacket(VTX0);
    TaSendPacket(VTX1);
    TaSendPacket(VTX2);
    TaSendPacket(EOL);

    uint32_t ist = 0u;
    for (uint32_t i = 0; i < 65536u; ++i) {
        ist = SB_ISTNRM;
        if ((ist & SB_ISTNRM_TA_OPAQUE) != 0u) {
            break;
        }
    }
    SB_ISTNRM = SB_ISTNRM_TA_OPAQUE;
    DcCheck("dc_pvr", "ta_opaque_list_done",
            (ist & SB_ISTNRM_TA_OPAQUE) != 0u,
            ist & SB_ISTNRM_TA_OPAQUE,
            SB_ISTNRM_TA_OPAQUE);
}
