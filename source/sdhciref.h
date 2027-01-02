// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Host reference judge for SDHCI / SDIO controller semantics: card enumeration
// (CMD5/CMD3/CMD7), CMD52 byte I/O, CMD53 PIO/SDMA/ADMA transfers, function
// interrupts, and power-cycle reset.

/// Expected SDIO CMD5 R4 high bits (ready=1, 1 IO function, no memory present).
#define SDHCI_CMD5_R4_MASK 0xF8000000u
#define SDHCI_CMD5_R4_1FN  0x90000000u

/// Expected CMD3 relative card address and CMD7 R1 state 15 (IO-only).
#define SDHCI_CMD3_RCA_DEFAULT 0x00010000u
#define SDHCI_CMD7_R1_IO_STATE 0x00001E00u

/// SDIO R5 response flags: IO_CURRENT_STATE=1 (0x1000), FUNCTION_NUMBER error (0x0200).
#define SDHCI_R5_STATE_OK      0x00001000u
#define SDHCI_R5_BAD_FUNCTION  0x00001200u

/// Normal and error interrupt status bits (offset 0x30).
#define SDHCI_INT_CMD_DONE     0x00000001u
#define SDHCI_INT_XFER_DONE    0x00000002u
#define SDHCI_INT_BUF_WR_RDY   0x00000010u
#define SDHCI_INT_BUF_RD_RDY   0x00000020u
#define SDHCI_INT_ERR_SUMMARY  0x00008000u
#define SDHCI_INT_CMD_TIMEOUT  0x00018000u
#define SDHCI_INT_DATA_TIMEOUT 0x00108001u
#define SDHCI_INT_ADMA_ERROR   0x02008001u

/// Encodes a CMD53 argument for SDIO function 1.
uint32_t SdhciCmd53Arg(bool write, bool block_mode, bool rising,
                       uint32_t addr, uint32_t count);

/// Observed SDIO card enumeration sequence (CMD5 -> CMD3 -> CMD7).
typedef struct {
    uint32_t cmd5_r4;
    uint32_t cmd3_rca;
    uint32_t cmd7_r1;
} SdhciInitObserved;

/// Observed CMD52 byte-I/O sequence (enable/ready, read/write, invalid function).
typedef struct {
    uint32_t ready_before;
    uint32_t enable_r5;
    uint32_t ready_after;
    uint32_t read_byte5_r5;
    uint32_t write_a7_r5;
    uint32_t bad_fn_r5;
} SdhciCmd52Observed;

/// Observed CMD53 PIO, SDMA, ADMA, and power-cycle transfer semantics.
typedef struct {
    uint32_t pio_rd_ints;
    uint32_t pio_rd_present;
    uint32_t pio_wr_ints;
    uint32_t pio_wr_tail_word;
    uint32_t fixed_addr_word;
    uint32_t bad_blksize_ints;
    uint32_t sdma_done_ints;
    uint32_t adma_refused_ints;
    uint32_t power_cycle_cmd52_ints;
} SdhciTransferObserved;

/// Judges SDIO CMD5/CMD3/CMD7 enumeration responses.
bool SdhciJudgeInit(const SdhciInitObserved *obs, char *out, size_t out_size);

/// Judges SDIO CMD52 function enable, byte read/write, and bad-function error.
bool SdhciJudgeCmd52(const SdhciCmd52Observed *obs, char *out, size_t out_size);

/// Judges SDHCI CMD53 PIO, fixed-address write, SDMA/ADMA, and power-cycle reset.
bool SdhciJudgeTransfer(const SdhciTransferObserved *obs, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
