// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../storagenetref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferenceStorageNet(void) {
    const uint32_t cdw0 = NvmeSqeCdw0(0x06u, 0x0042u);
    const uint32_t cqe_ok = (1u << 16) | 0x0042u;
    const uint32_t cqe_err = (0x0002u << 17) | (0u << 16) | 0x0043u;
    const uint32_t span_mid = NvmePrp1Span(0x8800u, 4096u);
    const uint32_t span_small = NvmePrp1Span(0x8000u, 512u);
    uint32_t head = 0u;
    bool phase = true;
    for (uint32_t i = 0; i < 4u; ++i) {
        NvmeCqAdvance(&head, &phase, 4u);
    }
    CHECK_TRUE(SUITE, "storagenet: NVMe SQE/CQE layout, PRP1 page-boundary split and CQ phase wrap match NVMe 1.4",
               CHECK_NONE,
               cdw0 == 0x00420006u && NvmeCqeStatus(cqe_ok) == 0u && NvmeCqePhase(cqe_ok) &&
               NvmeCqeStatus(cqe_err) == 2u && !NvmeCqePhase(cqe_err) &&
               span_mid == 2048u && span_small == 512u && head == 0u && !phase,
               "cdw0=0x%08x span=%u/%u head=%u phase=%d",
               (unsigned)cdw0, (unsigned)span_mid, (unsigned)span_small, (unsigned)head, (int)phase);

    const uint32_t dw2_vle = 64u | (1u << 20) | (0x69u << 24);
    const uint32_t dw2_tse = 64u | (1u << 20) | (0x2Du << 24);
    const E1000Observed good_e1000 = {
        .eecd_word0 = 0x5452u,
        .eerd_word0 = 0x5452u,
        .eecd_word3f = 0xBABAu,
        .eerd_word3f = 0xBABAu,
        .vle_tso_refused = E1000DcmdRequestsTso(dw2_vle),
        .vle_tx_frames = 1u,
        .tse_tso_refused = E1000DcmdRequestsTso(dw2_tse),
    };
    char said[160];
    const bool e1000_ok = E1000Judge(&good_e1000, said, sizeof(said)) &&
                          StartsWith(said, "E1000 ok:");
    E1000Observed shifted_eecd = good_e1000;
    shifted_eecd.eecd_word0 = (uint16_t)(good_e1000.eecd_word0 << 1);
    const bool eecd_refused = !E1000Judge(&shifted_eecd, said, sizeof(said)) &&
                              StartsWith(said, "E1000 EEPROM mismatch");
    CHECK_TRUE(SUITE, "storagenet: E1000 judge verifies 93C46 EECD==EERD parity and DTYP=1 VLE vs TSE",
               CHECK_NONE,
               !E1000DcmdRequestsTso(dw2_vle) && E1000DcmdRequestsTso(dw2_tse) &&
               e1000_ok && eecd_refused,
               "e1000_ok=%d eecd_refused=%d", (int)e1000_ok, (int)eecd_refused);

    const Ac97Observed good_ac97 = {
        .cas_first = 0u,
        .cas_second = 1u,
        .cas_after_nam_write = 0u,
        .cas_after_nam_read = 0u,
        .civ_at_halt = 0u,
        .sr_at_halt = 0x0003u,
        .last_l_buf0 = 999,
        .civ_after_lvi1 = 1u,
        .sr_after_lvi1 = 0x0000u,
        .last_l_buf1 = 1999,
        .last_r_buf1 = 2000,
        .frames_played = 4u,
    };
    const bool ac97_ok = Ac97Judge(&good_ac97, said, sizeof(said)) &&
                         StartsWith(said, "AC97 ok:");
    Ac97Observed replayed = good_ac97;
    replayed.civ_after_lvi1 = 0u;
    const bool replay_refused = !Ac97Judge(&replayed, said, sizeof(said)) &&
                                StartsWith(said, "AC97 LVI=1 resume");
    CHECK_TRUE(SUITE, "storagenet: ICH AC97 judge verifies CAS semaphore and LVI advance after halt at CELV",
               CHECK_NONE, ac97_ok && replay_refused,
               "ac97_ok=%d replay_refused=%d", (int)ac97_ok, (int)replay_refused);
}
