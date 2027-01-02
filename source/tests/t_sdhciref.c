// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../sdhciref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceSdhci(void) {
    const uint32_t rd_arg = SdhciCmd53Arg(false, false, true, 0x20u, 6u);
    const uint32_t wr_blk_arg = SdhciCmd53Arg(true, true, true, 0x60u, 2u);
    const uint32_t fixed_arg = SdhciCmd53Arg(true, false, false, 0x80u, 4u);
    CHECK_TRUE(SUITE, "sdhci: CMD53 argument packs direction, block mode, rising bit, address and count",
               CHECK_NONE,
               rd_arg == 0x14004006u && wr_blk_arg == 0x9C00C002u && fixed_arg == 0x90010004u,
               "CMD53 args rd=0x%08x wr_blk=0x%08x fixed=0x%08x",
               (unsigned)rd_arg, (unsigned)wr_blk_arg, (unsigned)fixed_arg);

    const SdhciInitObserved good_init = {
        .cmd5_r4 = 0x90300000u,
        .cmd3_rca = SDHCI_CMD3_RCA_DEFAULT,
        .cmd7_r1 = SDHCI_CMD7_R1_IO_STATE,
    };
    const SdhciCmd52Observed good_c52 = {
        .ready_before = 0x1000u,
        .enable_r5 = 0x1002u,
        .ready_after = 0x1002u,
        .read_byte5_r5 = 0x1015u,
        .write_a7_r5 = 0x10A7u,
        .bad_fn_r5 = 0x1200u,
    };
    char said[160];
    const bool init_ok = SdhciJudgeInit(&good_init, said, sizeof(said)) &&
                         StartsWith(said, "SDIO init ok:");
    const bool c52_ok = SdhciJudgeCmd52(&good_c52, said, sizeof(said)) &&
                        StartsWith(said, "CMD52 ok:");
    SdhciCmd52Observed bad_fn = good_c52;
    bad_fn.bad_fn_r5 = 0x1000u;
    const bool bad_fn_refused = !SdhciJudgeCmd52(&bad_fn, said, sizeof(said)) &&
                                StartsWith(said, "CMD52 bad function");
    CHECK_TRUE(SUITE, "sdhci: SDIO init and CMD52 judge accepts spec responses and refuses missing function error",
               CHECK_NONE, init_ok && c52_ok && bad_fn_refused,
               "init_ok=%d c52_ok=%d bad_fn_refused=%d",
               (int)init_ok, (int)c52_ok, (int)bad_fn_refused);

    const SdhciTransferObserved good_xfer = {
        .pio_rd_ints = 0x21u,
        .pio_rd_present = 0xA00u,
        .pio_wr_ints = 0x11u,
        .pio_wr_tail_word = 0x57560605u,
        .fixed_addr_word = 0x939291D4u,
        .bad_blksize_ints = SDHCI_INT_DATA_TIMEOUT,
        .sdma_done_ints = 0x03u,
        .adma_refused_ints = SDHCI_INT_ADMA_ERROR,
        .power_cycle_cmd52_ints = SDHCI_INT_CMD_TIMEOUT,
    };
    const bool xfer_ok = SdhciJudgeTransfer(&good_xfer, said, sizeof(said)) &&
                         StartsWith(said, "SDHCI transfer ok:");
    SdhciTransferObserved clobbered_tail = good_xfer;
    clobbered_tail.pio_wr_tail_word = 0xEEEE0605u;
    const bool tail_refused = !SdhciJudgeTransfer(&clobbered_tail, said, sizeof(said)) &&
                              StartsWith(said, "PIO write tail word");
    SdhciTransferObserved bad_adma = good_xfer;
    bad_adma.adma_refused_ints = 0x03u;
    const bool adma_refused = !SdhciJudgeTransfer(&bad_adma, said, sizeof(said)) &&
                              StartsWith(said, "ADMA refused ints");
    SdhciTransferObserved bad_pwr = good_xfer;
    bad_pwr.power_cycle_cmd52_ints = 0x01u;
    const bool pwr_refused = !SdhciJudgeTransfer(&bad_pwr, said, sizeof(said)) &&
                             StartsWith(said, "power-cycle CMD52 ints");
    CHECK_TRUE(SUITE, "sdhci: CMD53 PIO, SDMA, ADMA refusal and power-cycle judge catches upper-lane clobber and missing errors",
               CHECK_NONE, xfer_ok && tail_refused && adma_refused && pwr_refused,
               "xfer_ok=%d tail=%d adma=%d pwr=%d",
               (int)xfer_ok, (int)tail_refused, (int)adma_refused, (int)pwr_refused);
}
