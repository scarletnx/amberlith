// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Host reference judge for storage, network, and audio peripheral controllers:
//  - NVMe 1.4 SQE/CQE layout, CQ phase-tag wrap, and PRP page-boundary split;
//  - Intel E1000 93C46 EECD vs EERD parity and DTYP=1 DCMD VLE vs TSE;
//  - ICH AC'97 CAS semaphore and PCM Out LVI advance after halt at CELV.

/// Encodes NVMe 1.4 submission queue entry CDW0 (opcode in bits 7:0, CID in 31:16).
uint32_t NvmeSqeCdw0(uint8_t opcode, uint16_t cid);

/// Decodes NVMe 1.4 completion queue entry DW3 status field (bits 31:17) and
/// phase bit (bit 16).
uint16_t NvmeCqeStatus(uint32_t dw3);
bool NvmeCqePhase(uint32_t dw3);

/// Computes how many bytes fit in PRP1 before crossing a 4 KiB page boundary.
uint32_t NvmePrp1Span(uint64_t prp1, uint32_t total_bytes);

/// Advances an NVMe completion queue head and flips expected phase on wrap.
void NvmeCqAdvance(uint32_t *head, bool *phase, uint32_t qsize);

/// Classifies an E1000 DTYP=1 TCP/IP data descriptor's DCMD byte:
/// returns true iff TSE (bit 2, TSO) is set; VLE (bit 6) does not trigger TSO.
bool E1000DcmdRequestsTso(uint32_t tx_dw2);

/// Observed E1000 93C46 EEPROM bit-bang parity and TX descriptor DCMD checks.
typedef struct {
    uint16_t eecd_word0;
    uint16_t eerd_word0;
    uint16_t eecd_word3f;
    uint16_t eerd_word3f;
    bool vle_tso_refused;
    uint32_t vle_tx_frames;
    bool tse_tso_refused;
} E1000Observed;

/// Observed ICH AC'97 CAS semaphore and PCM Out LVI resume-after-halt state.
typedef struct {
    uint8_t cas_first;
    uint8_t cas_second;
    uint8_t cas_after_nam_write;
    uint8_t cas_after_nam_read;
    uint8_t civ_at_halt;
    uint16_t sr_at_halt;
    int16_t last_l_buf0;
    uint8_t civ_after_lvi1;
    uint16_t sr_after_lvi1;
    int16_t last_l_buf1;
    int16_t last_r_buf1;
    uint32_t frames_played;
} Ac97Observed;

/// Judges Intel E1000 EEPROM read parity and DTYP=1 VLE vs TSE handling.
bool E1000Judge(const E1000Observed *obs, char *out, size_t out_size);

/// Judges ICH AC'97 CAS semaphore and LVI advance after halt at CELV.
bool Ac97Judge(const Ac97Observed *obs, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
