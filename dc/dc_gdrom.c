// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast dc_gdrom suite: G1 bus GD-ROM DMA registers, ATA status readiness,
// ATA PIO byte-count register read/write, and GD-ROM SPI packet commands
// REQ_STAT (0x10) and REQ_MODE (0x11) over PIO.

#include <stdint.h>

#include "dc_io.h"

constexpr uint8_t GD_ST_CHECK = 0x01u;
constexpr uint8_t GD_ST_DRQ = 0x08u;
constexpr uint8_t GD_ST_BSY = 0x80u;
constexpr uint8_t GD_ATA_PACKET = 0xA0u;

static struct {
    alignas(32) uint8_t dma_buf[2048];
} g_dc_gdrom;

static bool GdWaitNotBusy(uint8_t *status_out) {
    for (uint32_t i = 0; i < 200000u; ++i) {
        const uint8_t st = GD_ALTSTATUS;
        if ((st & GD_ST_BSY) == 0u) {
            *status_out = st;
            return true;
        }
    }
    *status_out = GD_ALTSTATUS;
    return false;
}

static bool GdWaitDrq(uint8_t *status_out) {
    for (uint32_t i = 0; i < 200000u; ++i) {
        const uint8_t st = GD_ALTSTATUS;
        if ((st & GD_ST_BSY) == 0u) {
            if ((st & GD_ST_DRQ) != 0u || (st & GD_ST_CHECK) != 0u) {
                *status_out = st;
                return (st & GD_ST_DRQ) != 0u;
            }
        }
    }
    *status_out = GD_ALTSTATUS;
    return false;
}

static bool GdRunSpiPio(const uint16_t packet[6], uint16_t expect_bytes,
                        uint16_t *out_words, uint32_t max_words,
                        uint32_t *got_bytes_out, uint8_t *final_status_out) {
    uint8_t st = 0u;
    if (!GdWaitNotBusy(&st)) {
        *final_status_out = st;
        return false;
    }

    GD_FEATURES = 0x00u; // PIO transfer
    GD_SECTCNT = 0x00u;
    GD_BYTELO = (uint8_t)(expect_bytes & 0xFFu);
    GD_BYTEHI = (uint8_t)(expect_bytes >> 8);
    GD_DRVSEL = 0x00u;
    GD_COMMAND = GD_ATA_PACKET;

    if (!GdWaitDrq(&st)) {
        *final_status_out = st;
        return false;
    }

    for (uint32_t i = 0; i < 6u; ++i) {
        GD_DATA = packet[i];
    }

    uint32_t total_bytes = 0u;
    for (uint32_t pass = 0; pass < 16u; ++pass) {
        if (!GdWaitNotBusy(&st)) {
            *final_status_out = st;
            *got_bytes_out = total_bytes;
            return false;
        }
        if ((st & GD_ST_DRQ) == 0u) {
            break;
        }
        const uint32_t chunk = ((uint32_t)GD_BYTEHI << 8) | (uint32_t)GD_BYTELO;
        const uint32_t words = (chunk + 1u) >> 1;
        for (uint32_t w = 0; w < words; ++w) {
            const uint16_t data = GD_DATA;
            const uint32_t idx = (total_bytes >> 1) + w;
            if (idx < max_words) {
                out_words[idx] = data;
            }
        }
        total_bytes += chunk;
    }

    *got_bytes_out = total_bytes;
    *final_status_out = GD_STATUS;
    return (*final_status_out & (GD_ST_BSY | GD_ST_DRQ)) == 0u;
}

void RunDcGdrom(void) {
    // Unlock GD-ROM drive registers on the G1 bus: write SB_G1_UNLOCK and read
    // across the 2 MiB BIOS ROM (0xA0000000..0xA01FFFFC) as required by Holly.
    SB_G1_UNLOCK = 0x001FFFFFu;
    const volatile uint32_t *bios = (const volatile uint32_t *)0xA0000000u;
    for (uint32_t i = 0u; i < 0x00080000u; ++i) {
        [[maybe_unused]] const uint32_t word = bios[i];
    }
    SB_GDAPRO = 0x8843407Fu;
    DcCacheInvalidateRange(&g_dc_gdrom, sizeof(g_dc_gdrom));

    // 1. G1 GD-ROM DMA register read/write
    const uint32_t buf_phys = DcPhysAddr(&g_dc_gdrom.dma_buf[0]);
    SB_GDEN = 0u;
    SB_GDDIR = 1u;
    SB_GDSTAR = buf_phys;
    SB_GDLEN = 2048u;
    const uint32_t got_star = SB_GDSTAR & 0x1FFFFFE0u;
    const uint32_t got_len = SB_GDLEN & 0x01FFFFFFu;
    const uint32_t got_dir = SB_GDDIR & 1u;
    DcCheck("dc_gdrom", "g1_dma_reg_rw",
            got_star == buf_phys && got_len == 2048u && got_dir == 1u,
            got_star, buf_phys);

    // 2. ATA status register is not stuck busy
    uint8_t st = 0u;
    const bool ready = GdWaitNotBusy(&st);
    DcCheck("dc_gdrom", "gd_status_not_busy", ready, st & GD_ST_BSY, 0u);

    // 3. ATA PIO byte-count register read/write
    GD_BYTELO = 0x5Au;
    GD_BYTEHI = 0x04u;
    const uint32_t bc = ((uint32_t)GD_BYTEHI << 8) | (uint32_t)GD_BYTELO;
    DcCheck("dc_gdrom", "gd_pio_bytecount_rw", bc == 0x045Au, bc, 0x045Au);

    // 4. SPI REQ_STAT (0x10, 10 bytes): reports drive status and current FAD
    static const uint16_t PKT_REQ_STAT[6] = {
        0x0010u, 0x0000u, 0x000Au, 0x0000u, 0x0000u, 0x0000u,
    };
    uint16_t stat_words[8] = { 0 };
    uint32_t stat_bytes = 0u;
    uint8_t stat_st = 0u;
    const bool stat_ok = GdRunSpiPio(PKT_REQ_STAT, 10u, stat_words, 8u, &stat_bytes, &stat_st);
    DcCheck("dc_gdrom", "gd_spi_req_stat",
            stat_ok && stat_bytes == 10u && (stat_st & GD_ST_CHECK) == 0u,
            stat_bytes, 10u);

    // 5. SPI REQ_MODE (0x11, offset 0, 32 bytes): queries drive hardware info/mode
    static const uint16_t PKT_REQ_MODE[6] = {
        0x0011u, 0x0000u, 0x0020u, 0x0000u, 0x0000u, 0x0000u,
    };
    uint16_t mode_words[16] = { 0 };
    uint32_t mode_bytes = 0u;
    uint8_t mode_st = 0u;
    const bool mode_ok = GdRunSpiPio(PKT_REQ_MODE, 32u, mode_words, 16u, &mode_bytes, &mode_st);
    DcCheck("dc_gdrom", "gd_spi_req_mode",
            mode_ok && mode_bytes == 32u && (mode_st & GD_ST_CHECK) == 0u,
            mode_bytes, 32u);
}
