// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wave3consoleref.h"

#include <stdio.h>

// ---- Dreamcast ----

bool DcJudgeHollyIds(uint32_t sbrev, uint32_t pvr_id, uint32_t spg_vblank, uint32_t spg_load,
                     char *out, size_t out_size) {
    if (sbrev != DC_HOLLY_SBREV) {
        snprintf(out, out_size, "Holly SB_SBREV was 0x%08X, expected 0x%08X", (unsigned)sbrev, (unsigned)DC_HOLLY_SBREV);
        return false;
    }
    if (pvr_id != DC_PVR_ID) {
        snprintf(out, out_size, "PVR_ID was 0x%08X, expected 0x%08X", (unsigned)pvr_id, (unsigned)DC_PVR_ID);
        return false;
    }
    if (spg_vblank != DC_SPG_VBLANK_INT || spg_load != DC_SPG_LOAD) {
        snprintf(out, out_size, "SPG timings were 0x%08X/0x%08X, expected 0x%08X/0x%08X", (unsigned)spg_vblank,
                 (unsigned)spg_load, (unsigned)DC_SPG_VBLANK_INT, (unsigned)DC_SPG_LOAD);
        return false;
    }
    snprintf(out, out_size, "Holly rev 0x%02X, PVR2 ID and SPG timings matched", (unsigned)sbrev);
    return true;
}

uint32_t DcHollyIrqLevel(uint32_t istnrm, uint32_t iml6nrm, uint32_t *intevt_out) {
    if ((istnrm & iml6nrm) != 0u) {
        if (intevt_out != NULL) {
            *intevt_out = DC_HOLLY_INTEVT_IML6;
        }
        return 6u;
    }
    if (intevt_out != NULL) {
        *intevt_out = 0u;
    }
    return 0u;
}

uint32_t DcStoreQueueTranslate(uint32_t qacr, uint32_t sq_addr) {
    return ((qacr & 0x1Cu) << 24) | (sq_addr & 0x03FFFFE0u);
}

uint16_t DcRgb888To565(uint32_t rgb888) {
    const uint32_t r = (rgb888 >> 16) & 0xFFu;
    const uint32_t g = (rgb888 >> 8) & 0xFFu;
    const uint32_t b = rgb888 & 0xFFu;
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

int32_t DcAicaScalePcm(int16_t sample, uint8_t mvol, uint8_t disdl) {
    const int32_t m = (int32_t)(mvol & 0x0Fu) + 1;
    const int32_t d = (int32_t)(disdl & 0x0Fu) + 1;
    return ((int32_t)sample * m * d) / 256;
}

// ---- NES ----

uint16_t NesMirrorAddr(uint16_t addr) {
    if (addr < 0x2000u) {
        return (uint16_t)(addr & 0x07FFu);
    }
    if (addr < 0x4000u) {
        return (uint16_t)(0x2000u | (addr & 0x0007u));
    }
    return addr;
}

uint8_t NesReadControllerBit(uint8_t buttons, uint8_t shift_idx, uint8_t open_bus) {
    const uint8_t bit = (shift_idx < 8u) ? (uint8_t)((buttons >> shift_idx) & 1u) : 1u;
    return (uint8_t)((open_bus & 0xE0u) | bit);
}

bool NesApuFrameIrqFlag(uint32_t cycle_after_reset, bool irq_inhibit) {
    if (irq_inhibit) {
        return false;
    }
    return cycle_after_reset >= 29828u;
}

bool NesJudgeBusAndApu(uint16_t ram_alias, uint16_t ppu_alias, uint8_t open_bus_after_4015,
                       uint8_t pad_byte, bool irq_at_29827, bool irq_at_29828, char *out,
                       size_t out_size) {
    if (ram_alias != 0x0001u) {
        snprintf(out, out_size, "NES RAM alias resolved to 0x%04X, expected 0x0001", (unsigned)ram_alias);
        return false;
    }
    if (ppu_alias != 0x2003u) {
        snprintf(out, out_size, "NES PPU alias resolved to 0x%04X, expected 0x2003", (unsigned)ppu_alias);
        return false;
    }
    if (open_bus_after_4015 != 0xC3u) {
        snprintf(out, out_size, "$4015 read clobbered open bus to 0x%02X, expected 0xC3",
                 (unsigned)open_bus_after_4015);
        return false;
    }
    if (pad_byte != 0x09u) {
        snprintf(out, out_size, "controller shift gave 0x%02X, expected 0x09", (unsigned)pad_byte);
        return false;
    }
    if (irq_at_29827 || !irq_at_29828) {
        snprintf(out, out_size, "APU frame counter IRQ timing wrong (29827=%d, 29828=%d)",
                 irq_at_29827 ? 1 : 0, irq_at_29828 ? 1 : 0);
        return false;
    }
    snprintf(out, out_size, "2A03 mirrors, $4015 open bus, controller and cycle 29828 IRQ matched");
    return true;
}

// ---- GB / GBC ----

static uint16_t GbTimerSelectBit(uint8_t tac) {
    static const uint16_t MASKS[4] = { 0x0200u, 0x0008u, 0x0020u, 0x0080u };
    return MASKS[tac & 3u];
}

static bool GbTimerSignal(uint16_t sys, uint8_t tac) {
    return ((tac & 0x04u) != 0u) && ((sys & GbTimerSelectBit(tac)) != 0u);
}

static void GbTimerTickTima(GbTimerState *st) {
    if (st->tima == 0xFFu) {
        st->tima = 0x00u;
        st->overflow_state = 1u;
    } else {
        st->tima = (uint8_t)(st->tima + 1u);
    }
}

void GbTimerInit(GbTimerState *st, uint16_t sys, uint8_t tima, uint8_t tma, uint8_t tac) {
    st->sys = sys;
    st->tima = tima;
    st->tma = tma;
    st->tac = (uint8_t)(tac | 0xF8u);
    st->if_reg = 0xE0u;
    st->overflow_state = 0u;
}

void GbTimerStepMcycle(GbTimerState *st) {
    if (st->overflow_state == 1u) {
        st->tima = st->tma;
        st->if_reg = (uint8_t)(st->if_reg | 0x04u);
        st->overflow_state = 2u;
    } else if (st->overflow_state == 2u) {
        st->overflow_state = 0u;
    }
    const bool prev = GbTimerSignal(st->sys, st->tac);
    st->sys = (uint16_t)(st->sys + 4u);
    const bool next = GbTimerSignal(st->sys, st->tac);
    if (prev && !next) {
        GbTimerTickTima(st);
    }
}

void GbTimerWriteTima(GbTimerState *st, uint8_t val) {
    if (st->overflow_state == 2u) {
        return; // Cycle B: TMA reload wins over CPU write
    }
    st->tima = val;
    if (st->overflow_state == 1u) {
        st->overflow_state = 0u; // Cycle A: cancels reload and interrupt
    }
}

void GbTimerWriteTma(GbTimerState *st, uint8_t val) {
    st->tma = val;
    if (st->overflow_state == 2u) {
        st->tima = val; // Cycle B: TMA write also copied to TIMA
    }
}

void GbTimerWriteDiv(GbTimerState *st) {
    const bool prev = GbTimerSignal(st->sys, st->tac);
    st->sys = 0u;
    if (prev) {
        GbTimerTickTima(st);
    }
}

void GbTimerWriteTac(GbTimerState *st, uint8_t val) {
    const bool prev = GbTimerSignal(st->sys, st->tac);
    st->tac = (uint8_t)(val | 0xF8u);
    const bool next = GbTimerSignal(st->sys, st->tac);
    if (prev && !next) {
        GbTimerTickTima(st);
    }
}

bool GbJudgeDmgTimer(const GbTimerState *st, uint8_t want_tima, uint8_t want_if, char *out,
                     size_t out_size) {
    if (st->tima != want_tima || st->if_reg != want_if) {
        snprintf(out, out_size, "DMG timer TIMA=0x%02X IF=0x%02X, expected 0x%02X/0x%02X", (unsigned)st->tima,
                 (unsigned)st->if_reg, (unsigned)want_tima, (unsigned)want_if);
        return false;
    }
    snprintf(out, out_size, "DMG timer TIMA=0x%02X IF=0x%02X matched", (unsigned)st->tima, (unsigned)st->if_reg);
    return true;
}

uint8_t GbcReadVbk(uint8_t bank) {
    return (uint8_t)(0xFEu | (bank & 1u));
}

uint8_t GbcReadSvbk(uint8_t bank) {
    const uint8_t eff = ((bank & 7u) == 0u) ? 1u : (uint8_t)(bank & 7u);
    return (uint8_t)(0xF8u | eff);
}

uint8_t GbcAdvanceBcps(uint8_t bcps) {
    uint8_t idx = (uint8_t)(bcps & 0x3Fu);
    if ((bcps & 0x80u) != 0u) {
        idx = (uint8_t)((idx + 1u) & 0x3Fu);
    }
    return (uint8_t)((bcps & 0x80u) | 0x40u | idx);
}

uint8_t GbcKey1StopSwitch(uint8_t key1) {
    if ((key1 & 0x01u) == 0u) {
        return (uint8_t)(key1 | 0x7Eu);
    }
    return (uint8_t)(((key1 ^ 0x80u) & 0x80u) | 0x7Eu);
}

uint8_t GbcHdma5Step(uint8_t hdma5, bool hblank_mode) {
    if (!hblank_mode) {
        return 0xFFu;
    }
    const uint8_t rem = (uint8_t)(hdma5 & 0x7Fu);
    return (rem == 0u) ? 0xFFu : (uint8_t)(rem - 1u);
}

// ---- SMS / SG-1000 ----

uint32_t SmsCramToRgb888(uint8_t cram6) {
    const uint32_t r = (uint32_t)(cram6 & 3u) * 0x55u;
    const uint32_t g = (uint32_t)((cram6 >> 2) & 3u) * 0x55u;
    const uint32_t b = (uint32_t)((cram6 >> 4) & 3u) * 0x55u;
    return (r << 16) | (g << 8) | b;
}

uint8_t SmsPlanarTilePixel(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3, uint8_t x) {
    const uint8_t shift = (uint8_t)(7u - (x & 7u));
    return (uint8_t)(((p0 >> shift) & 1u) | (((p1 >> shift) & 1u) << 1) |
                     (((p2 >> shift) & 1u) << 2) | (((p3 >> shift) & 1u) << 3));
}

uint32_t SmsMapAddress(uint16_t addr, const uint8_t slot_banks[3], uint8_t ram_ctrl,
                       bool *is_sram_out) {
    if (is_sram_out != NULL) {
        *is_sram_out = false;
    }
    if (addr < 0x0400u) {
        return addr;
    }
    if (addr < 0x4000u) {
        return ((uint32_t)slot_banks[0] << 14) | (addr & 0x3FFFu);
    }
    if (addr < 0x8000u) {
        return ((uint32_t)slot_banks[1] << 14) | (addr & 0x3FFFu);
    }
    if (addr < 0xC000u) {
        if ((ram_ctrl & 0x08u) != 0u) {
            if (is_sram_out != NULL) {
                *is_sram_out = true;
            }
            return (uint32_t)(addr & 0x3FFFu);
        }
        return ((uint32_t)slot_banks[2] << 14) | (addr & 0x3FFFu);
    }
    return (uint32_t)(addr & 0x1FFFu);
}

uint16_t Sg1000MirrorRam(uint16_t addr) {
    return (uint16_t)(addr & 0x03FFu);
}

bool SmsJudgeMode4AndMapper(uint32_t blue, uint32_t yellow, uint32_t red, uint32_t green,
                            uint8_t spr_winner, bool sram_active, char *out, size_t out_size) {
    if (blue != 0x0000FFu || yellow != 0xFFFF00u || red != 0xFF0000u || green != 0x00FF00u) {
        snprintf(out, out_size, "SMS CRAM decoded 0x%06X/0x%06X/0x%06X/0x%06X", (unsigned)blue, (unsigned)yellow, (unsigned)red,
                 (unsigned)green);
        return false;
    }
    if (spr_winner != 0u) {
        snprintf(out, out_size, "SMS sprite priority picked entry %u, expected 0", (unsigned)spr_winner);
        return false;
    }
    if (!sram_active) {
        snprintf(out, out_size, "SMS mapper failed to enable cartridge SRAM on 0xFFFC bit 3");
        return false;
    }
    snprintf(out, out_size, "SMS Mode 4 CRAM, SAT priority and Sega mapper matched");
    return true;
}

// ---- 3DO ----

uint32_t ThreeDoSportMaskedCopy(uint32_t dst, uint32_t src, uint32_t mask) {
    return (src & mask) | (dst & ~mask);
}

void ThreeDoClioRoute(bool timer_underflow, bool int0_en, bool fiq_route, bool *irq_out,
                      bool *fiq_out) {
    const bool active = timer_underflow && int0_en;
    if (irq_out != NULL) {
        *irq_out = active && !fiq_route;
    }
    if (fiq_out != NULL) {
        *fiq_out = active && fiq_route;
    }
}

uint32_t ThreeDoVdlRgb555(uint16_t px, const uint8_t clut_r[32], const uint8_t clut_g[32],
                          const uint8_t clut_b[32]) {
    const uint8_t r = clut_r[(px >> 10) & 31u];
    const uint8_t g = clut_g[(px >> 5) & 31u];
    const uint8_t b = clut_b[px & 31u];
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void ThreeDoLrformSplit(uint32_t word, uint16_t *row0_out, uint16_t *row1_out) {
    if (row0_out != NULL) {
        *row0_out = (uint16_t)(word >> 16);
    }
    if (row1_out != NULL) {
        *row1_out = (uint16_t)(word & 0xFFFFu);
    }
}

bool ThreeDoJudgeOperaHeader(const uint8_t *buf, size_t len, char *out, size_t out_size) {
    if (len < 132u || buf[0] != 0x01u) {
        snprintf(out, out_size, "Opera header missing record type 0x01");
        return false;
    }
    for (size_t i = 1; i <= 5u; ++i) {
        if (buf[i] != 0x5Au) {
            snprintf(out, out_size, "Opera sync byte %u was 0x%02X, expected 0x5A", (unsigned)i,
                     (unsigned)buf[i]);
            return false;
        }
    }
    const uint32_t block_size = ((uint32_t)buf[76] << 24) | ((uint32_t)buf[77] << 16) |
                                ((uint32_t)buf[78] << 8) | (uint32_t)buf[79];
    if (block_size != 2048u) {
        snprintf(out, out_size, "Opera block size was %u, expected 2048", (unsigned)block_size);
        return false;
    }
    snprintf(out, out_size, "Opera volume header sync and 2048-byte block size matched");
    return true;
}

// ---- CD-i ----

void CdiDmaStart(CdiDmaChan *ch, uint32_t ccr_addr, uint8_t src_byte) {
    if (ch->active) {
        return; // Prevent recursive DMA re-entry when DAR targets active CCR
    }
    ch->active = true;
    ch->ccr = 0x80u;
    while (ch->mtc > 0u) {
        ch->mtc = (uint16_t)(ch->mtc - 1u);
        ch->xfers++;
        if (ch->dar == ccr_addr && (src_byte & 0x80u) != 0u) {
            // Writing start bit to our own CCR while active must not recurse
            CdiDmaStart(ch, ccr_addr, src_byte);
        }
    }
    ch->ccr = 0x00u;
    ch->csr = (uint8_t)(ch->csr | 0x80u);
    ch->active = false;
}

bool CdiJudgeDmaNonRecursive(const CdiDmaChan *ch, char *out, size_t out_size) {
    if (ch->xfers != 1u || ch->mtc != 0u || ch->ccr != 0u || (ch->csr & 0x80u) == 0u) {
        snprintf(out, out_size, "CD-i SCC68070 DMA state wrong (xfers=%u mtc=%u ccr=%02X csr=%02X)",
                 (unsigned)ch->xfers, (unsigned)ch->mtc, (unsigned)ch->ccr, (unsigned)ch->csr);
        return false;
    }
    snprintf(out, out_size, "CD-i SCC68070 DMA completed once with CSR done bit set");
    return true;
}

uint32_t CdiRgb555To888(uint16_t px) {
    const uint32_t r = ((px >> 10) & 31u) * 255u / 31u;
    const uint32_t g = ((px >> 5) & 31u) * 255u / 31u;
    const uint32_t b = (px & 31u) * 255u / 31u;
    return (r << 16) | (g << 8) | b;
}

// ---- PC-FX ----

static uint8_t ClampU8(int32_t v) {
    if (v < 0) {
        return 0u;
    }
    if (v > 255) {
        return 255u;
    }
    return (uint8_t)v;
}

uint32_t PcfxYuv844ToRgb888(uint16_t yuv) {
    const int32_t y = (int32_t)((yuv >> 8) & 0xFFu);
    const int32_t u = (int32_t)((yuv >> 4) & 0x0Fu) - 8;
    const int32_t v = (int32_t)(yuv & 0x0Fu) - 8;
    const uint8_t r = ClampU8(y + ((v * 22) >> 0));
    const uint8_t g = ClampU8(y - ((u * 5) >> 0) - ((v * 11) >> 0));
    const uint8_t b = ClampU8(y + ((u * 28) >> 0));
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

uint32_t PcfxCompositePixel(uint32_t vdca_rgb, uint8_t vdca_prio, uint32_t vdcb_rgb,
                            uint8_t vdcb_prio, uint32_t backdrop_rgb) {
    if (vdca_prio == 0u && vdcb_prio == 0u) {
        return backdrop_rgb;
    }
    if (vdcb_prio > vdca_prio) {
        return vdcb_rgb;
    }
    return vdca_rgb;
}

uint32_t PcfxKingNextAddr(uint32_t addr, uint32_t inc_reg) {
    const uint32_t inc = (inc_reg >> 18) & 0x3FFu;
    return (addr + inc) & 0x3FFFFu;
}

uint8_t PcfxIcuResolveLevel(uint8_t pending_mask, uint8_t unmask_mask, const uint8_t prio[8]) {
    uint8_t best = 0u;
    const uint8_t active = (uint8_t)(pending_mask & unmask_mask);
    for (uint8_t i = 0; i < 8u; ++i) {
        if ((active & (1u << i)) != 0u) {
            const uint8_t lvl = (uint8_t)(8u + (prio[i] & 7u));
            if (lvl > best) {
                best = lvl;
            }
        }
    }
    return best;
}

bool PcfxJudgeSubsystems(uint32_t yuv_grey, uint32_t comp_overlap, uint8_t icu_preempt,
                         uint8_t icu_after_ack, uint8_t bram_locked_val, char *out,
                         size_t out_size) {
    if (yuv_grey != 0x808080u) {
        snprintf(out, out_size, "HuC6261 YUV grey was 0x%06X, expected 0x808080", (unsigned)yuv_grey);
        return false;
    }
    if (comp_overlap != 0x00FF00u) {
        snprintf(out, out_size, "HuC6261 compositor picked 0x%06X, expected VDC-B 0x00FF00",
                 (unsigned)comp_overlap);
        return false;
    }
    if (icu_preempt != 14u || icu_after_ack != 9u) {
        snprintf(out, out_size, "PC-FX ICU levels were %u/%u, expected 14/9", (unsigned)icu_preempt,
                 (unsigned)icu_after_ack);
        return false;
    }
    if (bram_locked_val != 0x77u) {
        snprintf(out, out_size, "PC-FX Backup RAM was not write-gated (got 0x%02X)",
                 (unsigned)bram_locked_val);
        return false;
    }
    snprintf(out, out_size, "PC-FX YUV844, dual-VDC priority, ICU and BRAM gate matched");
    return true;
}

// ---- Virtual Boy ----

uint32_t VbAnaglyphOverlap(int32_t gx, int32_t gp, int32_t width, int32_t px) {
    const bool in_left = (px >= (gx - gp)) && (px < (gx - gp + width));
    const bool in_right = (px >= (gx + gp)) && (px < (gx + gp + width));
    uint32_t rgb = 0u;
    if (in_left) {
        rgb |= 0xFF0000u;
    }
    if (in_right) {
        rgb |= 0x00FFFFu;
    }
    return rgb;
}

uint16_t VbVsuLfsrStep(uint16_t reg, uint8_t tap_idx) {
    static const uint8_t TAPS[8] = { 14u, 10u, 13u, 4u, 8u, 6u, 9u, 11u };
    const uint8_t bit = TAPS[tap_idx & 7u];
    const uint16_t fb = (uint16_t)((((reg >> 7) ^ (reg >> bit)) & 1u) ^ 1u);
    return (uint16_t)(((reg << 1) & 0x7FFEu) | fb);
}

uint32_t VbVsuNoiseExpectedShifts(uint32_t samples, uint32_t freq) {
    const uint32_t denom = 40u * (2048u - (freq & 0x7FFu));
    return (samples * 453u) / denom;
}

bool VbJudgeStereoAndNoise(uint32_t left_px, uint32_t mid_px, uint32_t right_px,
                           uint32_t lfsr_mismatches, char *out, size_t out_size) {
    if (left_px != 0xFF0000u || mid_px != 0xFFFFFFu || right_px != 0x00FFFFu) {
        snprintf(out, out_size, "VIP anaglyph pixels 0x%06X/0x%06X/0x%06X wrong", (unsigned)left_px, (unsigned)mid_px,
                 (unsigned)right_px);
        return false;
    }
    if (lfsr_mismatches != 0u) {
        snprintf(out, out_size, "VSU noise LFSR had %u mismatches across 8 taps", (unsigned)lfsr_mismatches);
        return false;
    }
    snprintf(out, out_size, "VIP stereo parallax and VSU 8-tap LFSR matched");
    return true;
}

// ---- Neo Geo ----

uint32_t NeoGeoColorToRgb888(uint16_t pal, bool shadow_mode) {
    const uint32_t dark = (pal >> 15) & 1u;
    const uint32_t r5 = (((pal >> 8) & 0x0Fu) << 1) | ((pal >> 14) & 1u);
    const uint32_t g5 = (((pal >> 4) & 0x0Fu) << 1) | ((pal >> 13) & 1u);
    const uint32_t b5 = ((pal & 0x0Fu) << 1) | ((pal >> 12) & 1u);
    uint32_t r6 = (r5 == 0u) ? 0u : ((r5 << 1) | (dark ^ 1u));
    uint32_t g6 = (g5 == 0u) ? 0u : ((g5 << 1) | (dark ^ 1u));
    uint32_t b6 = (b5 == 0u) ? 0u : ((b5 << 1) | (dark ^ 1u));
    if (shadow_mode) {
        r6 >>= 1;
        g6 >>= 1;
        b6 >>= 1;
    }
    const uint32_t r8 = (r6 * 255u) / 63u;
    const uint32_t g8 = (g6 * 255u) / 63u;
    const uint32_t b8 = (b6 * 255u) / 63u;
    return (r8 << 16) | (g8 << 8) | b8;
}

uint8_t NeoGeoStatusB(bool aes_mode) {
    return aes_mode ? 0x0Fu : 0x8Fu;
}

uint8_t NeoGeoP1CntActiveLow(uint8_t pressed_mask) {
    return (uint8_t)(~pressed_mask);
}

uint32_t NeoGeoZ80BankOffset(uint8_t port_hi, uint32_t window_size, uint32_t rom_size) {
    if (rom_size == 0u) {
        return 0u;
    }
    return ((uint32_t)port_hi * window_size) % rom_size;
}

bool NeoGeoJudgePaletteAndStatus(uint32_t red, uint32_t green, uint32_t shadow_green,
                                 uint8_t mvs_status, uint8_t aes_status, char *out,
                                 size_t out_size) {
    if (red != 0xFF0000u || green != 0x00FF00u || shadow_green != 0x007D00u) {
        snprintf(out, out_size, "Neo Geo palette gave 0x%06X/0x%06X/0x%06X", (unsigned)red, (unsigned)green,
                 (unsigned)shadow_green);
        return false;
    }
    if ((mvs_status & 0x80u) == 0u || (aes_status & 0x80u) != 0u) {
        snprintf(out, out_size, "Neo Geo STATUS_B MVS/AES bit 7 wrong (0x%02X/0x%02X)", (unsigned)mvs_status,
                 (unsigned)aes_status);
        return false;
    }
    snprintf(out, out_size, "Neo Geo RGB666 shadow palette and MVS/AES status matched");
    return true;
}

// ---- PC Engine ----

uint32_t PceMprTranslate(const uint8_t mpr[8], uint16_t addr) {
    return ((uint32_t)mpr[(addr >> 13) & 7u] << 13) | (uint32_t)(addr & 0x1FFFu);
}

uint32_t PceGrb333ToRgb888(uint16_t grb) {
    const uint32_t g = ((grb >> 6) & 7u) * 255u / 7u;
    const uint32_t r = ((grb >> 3) & 7u) * 255u / 7u;
    const uint32_t b = (grb & 7u) * 255u / 7u;
    return (r << 16) | (g << 8) | b;
}

uint32_t PceVdcDmaWordCount(uint16_t lenr) {
    return (uint32_t)lenr + 1u;
}

bool PceJudgeMmuAndVce(uint32_t phys_addr, uint32_t blue, uint32_t red, uint32_t green,
                       uint32_t dma_words, char *out, size_t out_size) {
    if (phys_addr != 0x1F0010u) {
        snprintf(out, out_size, "HuC6280 MPR translated to 0x%06X, expected 0x1F0010", (unsigned)phys_addr);
        return false;
    }
    if (blue != 0x0000FFu || red != 0xFF0000u || green != 0x00FF00u) {
        snprintf(out, out_size, "HuC6260 GRB333 gave 0x%06X/0x%06X/0x%06X", (unsigned)blue, (unsigned)red, (unsigned)green);
        return false;
    }
    if (dma_words != 1u) {
        snprintf(out, out_size, "HuC6270 LENR=0 copied %u words, expected 1", (unsigned)dma_words);
        return false;
    }
    snprintf(out, out_size, "HuC6280 MPR, HuC6260 GRB333 and HuC6270 DMA count matched");
    return true;
}

// ---- Handhelds & Misc (Lynx / WonderSwan / Pippin) ----

uint32_t LynxSuzyMul16(uint16_t a, uint16_t b, bool is_signed) {
    if (is_signed) {
        const int32_t sa = (int16_t)a;
        const int32_t sb = (int16_t)b;
        return (uint32_t)(sa * sb);
    }
    return (uint32_t)a * (uint32_t)b;
}

uint32_t LynxGrb444ToRgb888(uint16_t grb) {
    const uint32_t g = ((grb >> 8) & 0x0Fu) * 0x11u;
    const uint32_t b = ((grb >> 4) & 0x0Fu) * 0x11u;
    const uint32_t r = (grb & 0x0Fu) * 0x11u;
    return (r << 16) | (g << 8) | b;
}

uint32_t WonderSwanMap20(uint8_t bank, uint16_t offset) {
    return (((uint32_t)bank << 16) | (uint32_t)offset) & 0x0FFFFFu;
}

uint32_t WonderSwanRgb444To888(uint16_t rgb) {
    const uint32_t r = ((rgb >> 8) & 0x0Fu) * 0x11u;
    const uint32_t g = ((rgb >> 4) & 0x0Fu) * 0x11u;
    const uint32_t b = (rgb & 0x0Fu) * 0x11u;
    return (r << 16) | (g << 8) | b;
}

bool WonderSwanLineCmpIrq(uint8_t line, uint8_t line_cmp, bool irq_en) {
    return irq_en && (line == line_cmp);
}

uint32_t PippinReadBe32(const uint8_t bytes[4]) {
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
           (uint32_t)bytes[3];
}

bool Wave3JudgeHandhelds(uint32_t suzy_prod, uint32_t lynx_green, uint32_t ws_phys, bool ws_irq,
                         uint32_t pippin_word, char *out, size_t out_size) {
    if (suzy_prod != 2000000u || lynx_green != 0x00FF00u) {
        snprintf(out, out_size, "Lynx Suzy/Mikey wrong (prod=%u green=0x%06X)", (unsigned)suzy_prod,
                 (unsigned)lynx_green);
        return false;
    }
    if (ws_phys != 0x041234u || !ws_irq) {
        snprintf(out, out_size, "WonderSwan bank/LINE_CMP wrong (phys=0x%06X irq=%d)", (unsigned)ws_phys,
                 ws_irq ? 1 : 0);
        return false;
    }
    if (pippin_word != 0x11223344u) {
        snprintf(out, out_size, "Pippin BE32 word was 0x%08X, expected 0x11223344", (unsigned)pippin_word);
        return false;
    }
    snprintf(out, out_size, "Lynx, WonderSwan and Pippin hardware rules matched");
    return true;
}
