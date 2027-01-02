// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sdhciref.h"

#include <stdio.h>

uint32_t SdhciCmd53Arg(bool write, bool block_mode, bool rising,
                       uint32_t addr, uint32_t count) {
    return ((uint32_t)write << 31) | 0x10000000u |
           ((uint32_t)block_mode << 27) | ((uint32_t)rising << 26) |
           ((addr & 0x1FFFFu) << 9) | (count & 0x1FFu);
}

bool SdhciJudgeInit(const SdhciInitObserved *obs, char *out, size_t out_size) {
    if ((obs->cmd5_r4 & SDHCI_CMD5_R4_MASK) != SDHCI_CMD5_R4_1FN) {
        snprintf(out, out_size, "CMD5 R4 high bits 0x%08x, expected 0x%08x",
                 (unsigned)(obs->cmd5_r4 & SDHCI_CMD5_R4_MASK), (unsigned)SDHCI_CMD5_R4_1FN);
        return false;
    }
    if (obs->cmd3_rca != SDHCI_CMD3_RCA_DEFAULT) {
        snprintf(out, out_size, "CMD3 RCA 0x%08x, expected 0x%08x",
                 (unsigned)obs->cmd3_rca, (unsigned)SDHCI_CMD3_RCA_DEFAULT);
        return false;
    }
    if (obs->cmd7_r1 != SDHCI_CMD7_R1_IO_STATE) {
        snprintf(out, out_size, "CMD7 R1 0x%08x, expected 0x%08x",
                 (unsigned)obs->cmd7_r1, (unsigned)SDHCI_CMD7_R1_IO_STATE);
        return false;
    }
    snprintf(out, out_size, "SDIO init ok: R4=0x%08x RCA=0x%08x R1=0x%04x",
             (unsigned)obs->cmd5_r4, (unsigned)obs->cmd3_rca, (unsigned)obs->cmd7_r1);
    return true;
}

bool SdhciJudgeCmd52(const SdhciCmd52Observed *obs, char *out, size_t out_size) {
    if (obs->ready_before != SDHCI_R5_STATE_OK) {
        snprintf(out, out_size, "CMD52 ready_before 0x%04x, expected 0x%04x",
                 (unsigned)obs->ready_before, (unsigned)SDHCI_R5_STATE_OK);
        return false;
    }
    if (obs->enable_r5 != (SDHCI_R5_STATE_OK | 0x02u)) {
        snprintf(out, out_size, "CMD52 enable R5 0x%04x, expected 0x%04x",
                 (unsigned)obs->enable_r5, (unsigned)(SDHCI_R5_STATE_OK | 0x02u));
        return false;
    }
    if (obs->ready_after != (SDHCI_R5_STATE_OK | 0x02u)) {
        snprintf(out, out_size, "CMD52 ready_after 0x%04x, expected 0x%04x",
                 (unsigned)obs->ready_after, (unsigned)(SDHCI_R5_STATE_OK | 0x02u));
        return false;
    }
    if (obs->read_byte5_r5 != (SDHCI_R5_STATE_OK | 0x15u)) {
        snprintf(out, out_size, "CMD52 byte5 R5 0x%04x, expected 0x1015",
                 (unsigned)obs->read_byte5_r5);
        return false;
    }
    if (obs->write_a7_r5 != (SDHCI_R5_STATE_OK | 0xA7u)) {
        snprintf(out, out_size, "CMD52 write R5 0x%04x, expected 0x10a7",
                 (unsigned)obs->write_a7_r5);
        return false;
    }
    if ((obs->bad_fn_r5 & 0xFF00u) != SDHCI_R5_BAD_FUNCTION) {
        snprintf(out, out_size, "CMD52 bad function R5 0x%04x, expected 0x12xx",
                 (unsigned)obs->bad_fn_r5);
        return false;
    }
    snprintf(out, out_size, "CMD52 ok: fn1 enabled, byte5=0x15, write=0xa7, bad_fn=0x1200");
    return true;
}

bool SdhciJudgeTransfer(const SdhciTransferObserved *obs, char *out, size_t out_size) {
    if (obs->pio_rd_ints != (SDHCI_INT_CMD_DONE | SDHCI_INT_BUF_RD_RDY)) {
        snprintf(out, out_size, "PIO read ints 0x%08x, expected 0x00000021",
                 (unsigned)obs->pio_rd_ints);
        return false;
    }
    if ((obs->pio_rd_present & 0xF00u) != 0xA00u) {
        snprintf(out, out_size, "PIO read present 0x%03x, expected 0xa00",
                 (unsigned)(obs->pio_rd_present & 0xF00u));
        return false;
    }
    if (obs->pio_wr_ints != (SDHCI_INT_CMD_DONE | SDHCI_INT_BUF_WR_RDY)) {
        snprintf(out, out_size, "PIO write ints 0x%08x, expected 0x00000011",
                 (unsigned)obs->pio_wr_ints);
        return false;
    }
    if (obs->pio_wr_tail_word != 0x57560605u) {
        snprintf(out, out_size, "PIO write tail word 0x%08x, expected 0x57560605",
                 (unsigned)obs->pio_wr_tail_word);
        return false;
    }
    if (obs->fixed_addr_word != 0x939291D4u) {
        snprintf(out, out_size, "fixed-addr word 0x%08x, expected 0x939291d4",
                 (unsigned)obs->fixed_addr_word);
        return false;
    }
    if (obs->bad_blksize_ints != SDHCI_INT_DATA_TIMEOUT) {
        snprintf(out, out_size, "bad block-size ints 0x%08x, expected 0x%08x",
                 (unsigned)obs->bad_blksize_ints, (unsigned)SDHCI_INT_DATA_TIMEOUT);
        return false;
    }
    if (obs->sdma_done_ints != (SDHCI_INT_CMD_DONE | SDHCI_INT_XFER_DONE)) {
        snprintf(out, out_size, "SDMA done ints 0x%08x, expected 0x00000003",
                 (unsigned)obs->sdma_done_ints);
        return false;
    }
    if (obs->adma_refused_ints != SDHCI_INT_ADMA_ERROR) {
        snprintf(out, out_size, "ADMA refused ints 0x%08x, expected 0x%08x",
                 (unsigned)obs->adma_refused_ints, (unsigned)SDHCI_INT_ADMA_ERROR);
        return false;
    }
    if (obs->power_cycle_cmd52_ints != SDHCI_INT_CMD_TIMEOUT) {
        snprintf(out, out_size, "power-cycle CMD52 ints 0x%08x, expected 0x%08x",
                 (unsigned)obs->power_cycle_cmd52_ints, (unsigned)SDHCI_INT_CMD_TIMEOUT);
        return false;
    }
    snprintf(out, out_size, "SDHCI transfer ok: PIO, SDMA, ADMA refusal, and power-cycle verified");
    return true;
}
