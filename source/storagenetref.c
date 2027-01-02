// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "storagenetref.h"

#include <stdio.h>

uint32_t NvmeSqeCdw0(uint8_t opcode, uint16_t cid) {
    return (uint32_t)opcode | ((uint32_t)cid << 16);
}

uint16_t NvmeCqeStatus(uint32_t dw3) {
    return (uint16_t)((dw3 >> 17) & 0x7FFFu);
}

bool NvmeCqePhase(uint32_t dw3) {
    return ((dw3 >> 16) & 1u) != 0u;
}

uint32_t NvmePrp1Span(uint64_t prp1, uint32_t total_bytes) {
    const uint32_t rem = 4096u - (uint32_t)(prp1 & 0xFFFu);
    return total_bytes < rem ? total_bytes : rem;
}

void NvmeCqAdvance(uint32_t *head, bool *phase, uint32_t qsize) {
    if (qsize == 0u) {
        return;
    }
    *head = (*head + 1u) % qsize;
    if (*head == 0u) {
        *phase = !(*phase);
    }
}

bool E1000DcmdRequestsTso(uint32_t tx_dw2) {
    const uint32_t dtyp = (tx_dw2 >> 20) & 0xFu;
    const uint32_t dcmd = (tx_dw2 >> 24) & 0xFFu;
    const bool dext = (dcmd & (1u << 5)) != 0u;
    const bool tse = (dcmd & (1u << 2)) != 0u;
    return dext && dtyp == 1u && tse;
}

bool E1000Judge(const E1000Observed *obs, char *out, size_t out_size) {
    if (obs->eecd_word0 != obs->eerd_word0 || obs->eecd_word3f != obs->eerd_word3f) {
        snprintf(out, out_size, "E1000 EEPROM mismatch w0=0x%04x/0x%04x w3f=0x%04x/0x%04x",
                 (unsigned)obs->eecd_word0, (unsigned)obs->eerd_word0, (unsigned)obs->eecd_word3f, (unsigned)obs->eerd_word3f);
        return false;
    }
    if (obs->vle_tso_refused || obs->vle_tx_frames != 1u) {
        snprintf(out, out_size, "E1000 DTYP=1 VLE refused=%d frames=%u, expected 0/1",
                 (int)obs->vle_tso_refused, (unsigned)obs->vle_tx_frames);
        return false;
    }
    if (!obs->tse_tso_refused) {
        snprintf(out, out_size, "E1000 DTYP=1 TSE did not signal TSO");
        return false;
    }
    snprintf(out, out_size, "E1000 ok: EECD==EERD parity and VLE/TSE classification verified");
    return true;
}

bool Ac97Judge(const Ac97Observed *obs, char *out, size_t out_size) {
    if (obs->cas_first != 0u || obs->cas_second != 1u ||
        obs->cas_after_nam_write != 0u || obs->cas_after_nam_read != 0u) {
        snprintf(out, out_size, "AC97 CAS sequence %u/%u/%u/%u, expected 0/1/0/0",
                 (unsigned)obs->cas_first, (unsigned)obs->cas_second,
                 (unsigned)obs->cas_after_nam_write, (unsigned)obs->cas_after_nam_read);
        return false;
    }
    if (obs->civ_at_halt != 0u || (obs->sr_at_halt & 0x0003u) != 0x0003u ||
        obs->last_l_buf0 != 999) {
        snprintf(out, out_size, "AC97 halt state CIV=%u SR=0x%04x L=%d",
                 (unsigned)obs->civ_at_halt, (unsigned)obs->sr_at_halt, (int)obs->last_l_buf0);
        return false;
    }
    if (obs->civ_after_lvi1 != 1u || (obs->sr_after_lvi1 & 0x0003u) != 0u) {
        snprintf(out, out_size, "AC97 LVI=1 resume CIV=%u SR=0x%04x, expected 1/0",
                 (unsigned)obs->civ_after_lvi1, (unsigned)obs->sr_after_lvi1);
        return false;
    }
    if (obs->last_l_buf1 != 1999 || obs->last_r_buf1 != 2000 || obs->frames_played != 4u) {
        snprintf(out, out_size, "AC97 buffer 1 playback L=%d R=%d frames=%u",
                 (int)obs->last_l_buf1, (int)obs->last_r_buf1, (unsigned)obs->frames_played);
        return false;
    }
    snprintf(out, out_size, "AC97 ok: CAS semaphore and LVI resume-after-halt verified");
    return true;
}
