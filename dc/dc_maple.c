// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast dc_maple suite: Holly Maple Bus register configuration, software-
// triggered DMA completion and SB_ISTNRM flag, Port A DEVINFO query, Port D
// query, and Port A GETCOND controller state read when a pad is connected.

#include <stdint.h>

#include "dc_io.h"

constexpr uint32_t MAPLE_CMD_DEVINFO = 0x01u;
constexpr uint32_t MAPLE_CMD_GETCOND = 0x09u;
constexpr uint32_t MAPLE_RESP_DEVINFO = 0x05u;
constexpr uint32_t MAPLE_RESP_DATATRF = 0x08u;
constexpr uint32_t MAPLE_FUNC_CONTROLLER_BE = 0x01000000u;
constexpr uint32_t MAPLE_SENTINEL = 0x5A5A5A5Au;

static struct {
    alignas(32) uint32_t tx_buf[16];
    alignas(32) uint32_t rx_buf[256];
} g_dc_maple;

static bool RunMapleDma(uint32_t *ist_out) {
    const uint32_t tx_phys = DcPhysAddr(&g_dc_maple.tx_buf[0]);
    SB_ISTNRM = SB_ISTNRM_MAPLE_DMA;
    SB_MDSTAR = tx_phys;
    SB_MDEN = 1u;
    SB_MDST = 1u;

    for (uint32_t i = 0; i < 200000u; ++i) {
        if ((SB_MDST & 1u) == 0u) {
            *ist_out = SB_ISTNRM;
            SB_ISTNRM = SB_ISTNRM_MAPLE_DMA;
            return true;
        }
    }
    *ist_out = SB_ISTNRM;
    SB_MDEN = 0u;
    return false;
}

void RunDcMaple(void) {
    DcCacheInvalidateRange(&g_dc_maple, sizeof(g_dc_maple));
    volatile uint32_t *tx = (volatile uint32_t *)DcUncachedAddr(&g_dc_maple.tx_buf[0]);
    volatile uint32_t *rx = (volatile uint32_t *)DcUncachedAddr(&g_dc_maple.rx_buf[0]);
    const uint32_t tx_phys = DcPhysAddr(&g_dc_maple.tx_buf[0]);
    const uint32_t rx_phys = DcPhysAddr(&g_dc_maple.rx_buf[0]);

    // 1. Register configuration (software trigger, 2 Mbps, main RAM protection unlocked)
    SB_MDEN = 0u;
    SB_MDTSEL = 0u;
    SB_MMSEL = 0u;
    SB_MSYS = 0xC3500000u;
    SB_MDAPRO = 0x6155407Fu;
    SB_MDSTAR = tx_phys;
    const uint32_t got_star = SB_MDSTAR & 0x1FFFFFE0u;
    DcCheck("dc_maple", "maple_reg_setup", got_star == tx_phys, got_star, tx_phys);

    // 2. Port A DEVINFO DMA completion + Holly SB_ISTNRM bit 12
    rx[0] = MAPLE_SENTINEL;
    rx[1] = 0u;
    tx[0] = 0x80000000u; // last=1, port=0 (A), pattern=0, length=0
    tx[1] = rx_phys;
    tx[2] = (0x00u << 16) | (0x20u << 8) | MAPLE_CMD_DEVINFO;

    uint32_t ist_a = 0u;
    const bool done_a = RunMapleDma(&ist_a);
    DcCheck("dc_maple", "maple_dma_complete",
            done_a && (ist_a & SB_ISTNRM_MAPLE_DMA) != 0u,
            ist_a & SB_ISTNRM_MAPLE_DMA, SB_ISTNRM_MAPLE_DMA);

    // 3. Port A response word written by DMA (either valid DEVINFO 0x05 or empty-port 0xFFFFFFFF)
    const uint32_t resp_a = rx[0];
    const uint32_t func_a = rx[1];
    const bool valid_a = (resp_a == 0xFFFFFFFFu) || ((resp_a & 0xFFu) == MAPLE_RESP_DEVINFO);
    DcCheck("dc_maple", "maple_port_a_response",
            resp_a != MAPLE_SENTINEL && valid_a,
            resp_a, (resp_a == 0xFFFFFFFFu) ? 0xFFFFFFFFu : MAPLE_RESP_DEVINFO);

    // 4. Port D DEVINFO DMA query (verifies multi-port descriptor routing)
    rx[0] = MAPLE_SENTINEL;
    tx[0] = 0x80030000u; // last=1, port=3 (D), pattern=0, length=0
    tx[1] = rx_phys;
    tx[2] = (0xC0u << 16) | (0xE0u << 8) | MAPLE_CMD_DEVINFO;

    uint32_t ist_d = 0u;
    const bool done_d = RunMapleDma(&ist_d);
    const uint32_t resp_d = rx[0];
    const bool valid_d = (resp_d == 0xFFFFFFFFu) || ((resp_d & 0xFFu) == MAPLE_RESP_DEVINFO);
    DcCheck("dc_maple", "maple_port_d_query",
            done_d && resp_d != MAPLE_SENTINEL && valid_d,
            resp_d, (resp_d == 0xFFFFFFFFu) ? 0xFFFFFFFFu : MAPLE_RESP_DEVINFO);

    // 5. Port A controller GETCOND when a Dreamcast controller is present
    if ((resp_a & 0xFFu) == MAPLE_RESP_DEVINFO && (func_a & MAPLE_FUNC_CONTROLLER_BE) != 0u) {
        rx[0] = MAPLE_SENTINEL;
        tx[0] = 0x80000001u; // last=1, port=0 (A), length=1 payload word
        tx[1] = rx_phys;
        tx[2] = (0x01u << 24) | (0x00u << 16) | (0x20u << 8) | MAPLE_CMD_GETCOND;
        tx[3] = MAPLE_FUNC_CONTROLLER_BE;

        uint32_t ist_c = 0u;
        const bool done_c = RunMapleDma(&ist_c);
        const uint32_t resp_c = rx[0];
        DcCheck("dc_maple", "maple_port_a_getcond",
                done_c && (resp_c & 0xFFu) == MAPLE_RESP_DATATRF,
                resp_c & 0xFFu, MAPLE_RESP_DATATRF);
    } else {
        DcSkip("dc_maple", "maple_port_a_getcond", "no controller",
               "port A did not report MAPLE_FUNC_CONTROLLER");
    }
}
