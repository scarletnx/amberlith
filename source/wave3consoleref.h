// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Portable Wave-3 console hardware and HLE reference judges (Dreamcast, NES, GB/GBC, SMS/SG-1000,
/// 3DO, CD-i, PC-FX, Virtual Boy, Neo Geo, PC Engine, Lynx, WonderSwan, Pippin). Pure C11 with no
/// heap allocation and no 128-bit integer requirement, so every frontend and host build shares the
/// exact same verdicts.

// ---- Dreamcast (Holly / PVR2 / Store Queue / AICA) ----

#define DC_HOLLY_SBREV 0x0000000Bu
#define DC_PVR_ID 0x17FD11DBu
#define DC_SPG_VBLANK_INT ((21u << 16) | 480u)
#define DC_SPG_LOAD ((524u << 16) | 857u)
#define DC_HOLLY_INTEVT_IML6 0x320u

bool DcJudgeHollyIds(uint32_t sbrev, uint32_t pvr_id, uint32_t spg_vblank, uint32_t spg_load,
                     char *out, size_t out_size);
uint32_t DcHollyIrqLevel(uint32_t istnrm, uint32_t iml6nrm, uint32_t *intevt_out);
uint32_t DcStoreQueueTranslate(uint32_t qacr, uint32_t sq_addr);
uint16_t DcRgb888To565(uint32_t rgb888);
int32_t DcAicaScalePcm(int16_t sample, uint8_t mvol, uint8_t disdl);

// ---- NES (2A03 Bus / Controller / APU Frame Counter) ----

uint16_t NesMirrorAddr(uint16_t addr);
uint8_t NesReadControllerBit(uint8_t buttons, uint8_t shift_idx, uint8_t open_bus);
bool NesApuFrameIrqFlag(uint32_t cycle_after_reset, bool irq_inhibit);
bool NesJudgeBusAndApu(uint16_t ram_alias, uint16_t ppu_alias, uint8_t open_bus_after_4015,
                       uint8_t pad_byte, bool irq_at_29827, bool irq_at_29828, char *out,
                       size_t out_size);

// ---- GB / GBC (DMG Boot / Timer Obscure Overflow / CGB Extensions) ----

typedef struct {
    uint16_t sys;
    uint8_t tima;
    uint8_t tma;
    uint8_t tac;
    uint8_t if_reg;
    uint8_t overflow_state; // 0=idle, 1=cycle A (zeroed), 2=cycle B (reloaded)
} GbTimerState;

void GbTimerInit(GbTimerState *st, uint16_t sys, uint8_t tima, uint8_t tma, uint8_t tac);
void GbTimerStepMcycle(GbTimerState *st);
void GbTimerWriteTima(GbTimerState *st, uint8_t val);
void GbTimerWriteTma(GbTimerState *st, uint8_t val);
void GbTimerWriteDiv(GbTimerState *st);
void GbTimerWriteTac(GbTimerState *st, uint8_t val);
bool GbJudgeDmgTimer(const GbTimerState *st, uint8_t want_tima, uint8_t want_if, char *out,
                     size_t out_size);
uint8_t GbcReadVbk(uint8_t bank);
uint8_t GbcReadSvbk(uint8_t bank);
uint8_t GbcAdvanceBcps(uint8_t bcps);
uint8_t GbcKey1StopSwitch(uint8_t key1);
uint8_t GbcHdma5Step(uint8_t hdma5, bool hblank_mode);

// ---- SMS / SG-1000 (Sega Mapper / Mode 4 VDP / CRAM) ----

uint32_t SmsCramToRgb888(uint8_t cram6);
uint8_t SmsPlanarTilePixel(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3, uint8_t x);
uint32_t SmsMapAddress(uint16_t addr, const uint8_t slot_banks[3], uint8_t ram_ctrl,
                       bool *is_sram_out);
uint16_t Sg1000MirrorRam(uint16_t addr);
bool SmsJudgeMode4AndMapper(uint32_t blue, uint32_t yellow, uint32_t red, uint32_t green,
                            uint8_t spr_winner, bool sram_active, char *out, size_t out_size);

// ---- 3DO (Big-Endian Bus / MADAM SPORT / CLIO / VDL / Opera) ----

uint32_t ThreeDoSportMaskedCopy(uint32_t dst, uint32_t src, uint32_t mask);
void ThreeDoClioRoute(bool timer_underflow, bool int0_en, bool fiq_route, bool *irq_out,
                      bool *fiq_out);
uint32_t ThreeDoVdlRgb555(uint16_t px, const uint8_t clut_r[32], const uint8_t clut_g[32],
                          const uint8_t clut_b[32]);
void ThreeDoLrformSplit(uint32_t word, uint16_t *row0_out, uint16_t *row1_out);
bool ThreeDoJudgeOperaHeader(const uint8_t *buf, size_t len, char *out, size_t out_size);

// ---- CD-i (SCC68070 DMA Non-Recursive Guard / RGB555) ----

typedef struct {
    uint32_t mar;
    uint32_t dar;
    uint16_t mtc;
    uint8_t ccr;
    uint8_t csr;
    uint32_t xfers;
    bool active;
} CdiDmaChan;

void CdiDmaStart(CdiDmaChan *ch, uint32_t ccr_addr, uint8_t src_byte);
bool CdiJudgeDmaNonRecursive(const CdiDmaChan *ch, char *out, size_t out_size);
uint32_t CdiRgb555To888(uint16_t px);

// ---- PC-FX (Backup RAM Gate / HuC6261 YUV844 / Dual VDC / KING / ICU) ----

uint32_t PcfxYuv844ToRgb888(uint16_t yuv);
uint32_t PcfxCompositePixel(uint32_t vdca_rgb, uint8_t vdca_prio, uint32_t vdcb_rgb,
                            uint8_t vdcb_prio, uint32_t backdrop_rgb);
uint32_t PcfxKingNextAddr(uint32_t addr, uint32_t inc_reg);
uint8_t PcfxIcuResolveLevel(uint8_t pending_mask, uint8_t unmask_mask, const uint8_t prio[8]);
bool PcfxJudgeSubsystems(uint32_t yuv_grey, uint32_t comp_overlap, uint8_t icu_preempt,
                         uint8_t icu_after_ack, uint8_t bram_locked_val, char *out,
                         size_t out_size);

// ---- Virtual Boy (V810 Mirrors / VIP Stereo / VSU 15-bit Noise LFSR) ----

#define VB_V810_RESET_PC 0xFFFFFFF0u

uint32_t VbAnaglyphOverlap(int32_t gx, int32_t gp, int32_t width, int32_t px);
uint16_t VbVsuLfsrStep(uint16_t reg, uint8_t tap_idx);
uint32_t VbVsuNoiseExpectedShifts(uint32_t samples, uint32_t freq);
bool VbJudgeStereoAndNoise(uint32_t left_px, uint32_t mid_px, uint32_t right_px,
                           uint32_t lfsr_mismatches, char *out, size_t out_size);

// ---- Neo Geo (RGB666 Dark/Shadow / SRAM Lock / LSPC2 / Z80 Bank) ----

uint32_t NeoGeoColorToRgb888(uint16_t pal, bool shadow_mode);
uint8_t NeoGeoStatusB(bool aes_mode);
uint8_t NeoGeoP1CntActiveLow(uint8_t pressed_mask);
uint32_t NeoGeoZ80BankOffset(uint8_t port_hi, uint32_t window_size, uint32_t rom_size);
bool NeoGeoJudgePaletteAndStatus(uint32_t red, uint32_t green, uint32_t shadow_green,
                                 uint8_t mvs_status, uint8_t aes_status, char *out,
                                 size_t out_size);

// ---- PC Engine (HuC6280 MPR MMU / HuC6260 GRB333 / HuC6270 DMA) ----

uint32_t PceMprTranslate(const uint8_t mpr[8], uint16_t addr);
uint32_t PceGrb333ToRgb888(uint16_t grb);
uint32_t PceVdcDmaWordCount(uint16_t lenr);
bool PceJudgeMmuAndVce(uint32_t phys_addr, uint32_t blue, uint32_t red, uint32_t green,
                       uint32_t dma_words, char *out, size_t out_size);

// ---- Handhelds & Misc (Lynx / WonderSwan / Pippin) ----

uint32_t LynxSuzyMul16(uint16_t a, uint16_t b, bool is_signed);
uint32_t LynxGrb444ToRgb888(uint16_t grb);
uint32_t WonderSwanMap20(uint8_t bank, uint16_t offset);
uint32_t WonderSwanRgb444To888(uint16_t rgb);
bool WonderSwanLineCmpIrq(uint8_t line, uint8_t line_cmp, bool irq_en);
uint32_t PippinReadBe32(const uint8_t bytes[4]);
bool Wave3JudgeHandhelds(uint32_t suzy_prod, uint32_t lynx_green, uint32_t ws_phys, bool ws_irq,
                         uint32_t pippin_word, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
