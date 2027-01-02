// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../wave3consoleref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *start) {
    return strncmp(text, start, strlen(start)) == 0;
}

static void CheckDreamcast(void) {
    char said[160];
    const bool right = DcJudgeHollyIds(DC_HOLLY_SBREV, DC_PVR_ID, DC_SPG_VBLANK_INT, DC_SPG_LOAD,
                                       said, sizeof(said));
    const bool bad_rev = !DcJudgeHollyIds(0x0Au, DC_PVR_ID, DC_SPG_VBLANK_INT, DC_SPG_LOAD, said,
                                          sizeof(said)) &&
                         StartsWith(said, "Holly SB_SBREV was 0x0000000A");
    uint32_t intevt = 0;
    const uint32_t lvl_set = DcHollyIrqLevel(0x00000008u, 0x00000008u, &intevt);
    const bool irq_ok = (lvl_set == 6u) && (intevt == DC_HOLLY_INTEVT_IML6) &&
                        (DcHollyIrqLevel(0u, 0x00000008u, &intevt) == 0u) && (intevt == 0u);
    const bool sq_ok = (DcStoreQueueTranslate(4u << 2, 0xE0000000u) == 0x10000000u);
    const bool rgb_ok = (DcRgb888To565(0xFF0000u) == 0xF800u) &&
                        (DcRgb888To565(0x00FF00u) == 0x07E0u) &&
                        (DcRgb888To565(0x0000FFu) == 0x001Fu);
    const bool aica_ok = (DcAicaScalePcm(0x4000, 15u, 15u) == 0x4000);
    CHECK_TRUE(SUITE,
               "dc: Holly IDs, SPG timings, IML6 IRQ, Store Queue, RGB565 and AICA PCM match",
               CHECK_NONE, right && bad_rev && irq_ok && sq_ok && rgb_ok && aica_ok,
               "right %d bad_rev %d irq %d sq %d rgb %d aica %d", right, bad_rev, irq_ok, sq_ok,
               rgb_ok, aica_ok);
}

static void CheckNes(void) {
    char said[160];
    const uint16_t ram_a = NesMirrorAddr(0x0801u);
    const uint16_t ram_b = NesMirrorAddr(0x1801u);
    const uint16_t ppu_a = NesMirrorAddr(0x3FFBu);
    uint8_t pad = 0;
    for (uint8_t i = 0; i < 8u; ++i) {
        pad = (uint8_t)(pad | ((NesReadControllerBit(0x09u, i, 0xE0u) & 1u) << i));
    }
    const bool past8 = (NesReadControllerBit(0x09u, 8u, 0xE0u) == 0xE1u);
    const bool irq27 = NesApuFrameIrqFlag(29827u, false);
    const bool irq28 = NesApuFrameIrqFlag(29828u, false);
    const bool right =
        NesJudgeBusAndApu(ram_a, ppu_a, 0xC3u, pad, irq27, irq28, said, sizeof(said)) &&
        (ram_b == 0x0001u) && past8;
    const bool bad_irq =
        !NesJudgeBusAndApu(ram_a, ppu_a, 0xC3u, pad, true, true, said, sizeof(said)) &&
        StartsWith(said, "APU frame counter IRQ timing wrong");
    CHECK_TRUE(SUITE,
               "nes: 2A03 RAM/PPU mirrors, open bus, controller shift and cycle 29828 IRQ match",
               CHECK_NONE, right && bad_irq, "right %d bad_irq %d", right, bad_irq);
}

static void CheckGbAndGbc(void) {
    char said[160];
    // Pan Docs worked example: SYS=0x2B*4, TAC=0xFD, TIMA=0xFE, TMA=0x23
    GbTimerState st;
    GbTimerInit(&st, (uint16_t)(4u * 0x2Bu), 0xFEu, 0x23u, 0xFDu);
    static const uint8_t WANT_TIMA[7] = { 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0x00u, 0x23u, 0x23u };
    static const uint8_t WANT_IF[7] = { 0xE0u, 0xE0u, 0xE0u, 0xE0u, 0xE0u, 0xE4u, 0xE4u };
    bool seq_ok = true;
    for (uint32_t i = 0; i < 7u; ++i) {
        GbTimerStepMcycle(&st);
        if (!GbJudgeDmgTimer(&st, WANT_TIMA[i], WANT_IF[i], said, sizeof(said))) {
            seq_ok = false;
        }
    }
    // Cycle A write cancels reload and interrupt
    GbTimerInit(&st, (uint16_t)(4u * 0x2Fu), 0xFFu, 0x23u, 0x05u);
    GbTimerStepMcycle(&st);
    GbTimerWriteTima(&st, 0x80u);
    GbTimerStepMcycle(&st);
    const bool cyc_a = (st.tima == 0x80u) && ((st.if_reg & 4u) == 0u);
    // Cycle B TIMA write lost, TMA write copied
    GbTimerInit(&st, (uint16_t)(4u * 0x2Fu), 0xFFu, 0x23u, 0x05u);
    GbTimerStepMcycle(&st);
    GbTimerStepMcycle(&st);
    GbTimerWriteTima(&st, 0x80u);
    const bool cyc_b_tima = (st.tima == 0x23u);
    GbTimerWriteTma(&st, 0x42u);
    const bool cyc_b_tma = (st.tima == 0x42u);
    // DIV write & TAC off falling-edge glitch tick
    GbTimerInit(&st, 0x0008u, 0x10u, 0x00u, 0x05u);
    GbTimerWriteDiv(&st);
    const bool div_glitch = (st.tima == 0x11u);
    GbTimerInit(&st, 0x0008u, 0x10u, 0x00u, 0x05u);
    GbTimerWriteTac(&st, 0x01u);
    const bool tac_glitch = (st.tima == 0x11u);
    // Wrong timer rejected by judge
    const bool bad_timer = !GbJudgeDmgTimer(&st, 0x10u, 0xE0u, said, sizeof(said)) &&
                           StartsWith(said, "DMG timer TIMA=0x11");
    // CGB registers
    const bool cgb_ok = (GbcReadVbk(0u) == 0xFEu) && (GbcReadSvbk(0u) == 0xF9u) &&
                        (GbcAdvanceBcps(GbcAdvanceBcps(0x82u)) == 0xC4u) &&
                        (GbcKey1StopSwitch(0x01u) == 0xFEu) && (GbcHdma5Step(0x01u, false) == 0xFFu) &&
                        (GbcHdma5Step(0x02u, true) == 0x01u);
    CHECK_TRUE(SUITE,
               "gb: DMG timer obscure overflow (cycles A/B, DIV/TAC glitch) and CGB registers match",
               CHECK_NONE,
               seq_ok && cyc_a && cyc_b_tima && cyc_b_tma && div_glitch && tac_glitch &&
                   bad_timer && cgb_ok,
               "seq %d cycA %d cycB %d/%d div %d tac %d bad %d cgb %d", seq_ok, cyc_a, cyc_b_tima,
               cyc_b_tma, div_glitch, tac_glitch, bad_timer, cgb_ok);
}

static void CheckSmsAndSg1000(void) {
    char said[160];
    const uint8_t banks[3] = { 0u, 1u, 1u };
    bool is_sram = false;
    const uint32_t mapped_rom = SmsMapAddress(0x8500u, banks, 0x00u, &is_sram);
    const bool rom_ok = (mapped_rom == 0x4500u) && !is_sram;
    const uint32_t mapped_sram = SmsMapAddress(0x8010u, banks, 0x08u, &is_sram);
    const bool sram_ok = (mapped_sram == 0x0010u) && is_sram;
    const uint32_t blue = SmsCramToRgb888(0x30u);
    const uint32_t yellow = SmsCramToRgb888(0x0Fu);
    const uint32_t red = SmsCramToRgb888(0x03u);
    const uint32_t green = SmsCramToRgb888(0x0Cu);
    const bool tile_ok = (SmsPlanarTilePixel(0xFFu, 0x00u, 0x00u, 0x00u, 0u) == 1u) &&
                         (SmsPlanarTilePixel(0x00u, 0xFFu, 0x00u, 0x00u, 7u) == 2u);
    const bool sg_ok = (Sg1000MirrorRam(0xC410u) == 0x0010u);
    const bool right = SmsJudgeMode4AndMapper(blue, yellow, red, green, 0u, is_sram, said,
                                              sizeof(said));
    const bool bad_spr = !SmsJudgeMode4AndMapper(blue, yellow, red, green, 1u, is_sram, said,
                                                 sizeof(said)) &&
                         StartsWith(said, "SMS sprite priority picked entry 1");
    CHECK_TRUE(SUITE,
               "sms: Sega 3-slot mapper, Mode 4 CRAM/planar tiles, SAT priority and SG-1000 mirror",
               CHECK_NONE, rom_ok && sram_ok && tile_ok && sg_ok && right && bad_spr,
               "rom %d sram %d tile %d sg %d right %d bad_spr %d", rom_ok, sram_ok, tile_ok, sg_ok,
               right, bad_spr);
}

static void CheckThreeDo(void) {
    char said[160];
    const bool sport_ok =
        (ThreeDoSportMaskedCopy(0x00000000u, 0x12345678u, 0xFFFF0000u) == 0x12340000u);
    bool irq = false;
    bool fiq = false;
    ThreeDoClioRoute(true, true, false, &irq, &fiq);
    const bool clio_irq = irq && !fiq;
    ThreeDoClioRoute(true, true, true, &irq, &fiq);
    const bool clio_fiq = !irq && fiq;
    uint8_t clut_r[32];
    uint8_t clut_g[32];
    uint8_t clut_b[32];
    for (uint32_t i = 0; i < 32u; ++i) {
        const uint8_t v = (uint8_t)((i * 255u) / 31u);
        clut_r[i] = v;
        clut_g[i] = v;
        clut_b[i] = v;
    }
    clut_r[31] = 0xAAu;
    uint16_t row0 = 0;
    uint16_t row1 = 0;
    ThreeDoLrformSplit(0x03E07C00u, &row0, &row1);
    const bool vdl_ok = (ThreeDoVdlRgb555(row0, clut_r, clut_g, clut_b) == 0x00FF00u) &&
                        (ThreeDoVdlRgb555(row1, clut_r, clut_g, clut_b) == 0xAA0000u);
    uint8_t hdr[132];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 0x01u;
    for (uint32_t i = 1; i <= 5u; ++i) {
        hdr[i] = 0x5Au;
    }
    hdr[78] = 0x08u; // 2048 big-endian
    const bool opera_ok = ThreeDoJudgeOperaHeader(hdr, sizeof(hdr), said, sizeof(said));
    hdr[78] = 0x04u;
    const bool opera_bad = !ThreeDoJudgeOperaHeader(hdr, sizeof(hdr), said, sizeof(said)) &&
                           StartsWith(said, "Opera block size was 1024");
    CHECK_TRUE(SUITE,
               "threedo: MADAM SPORT mask, CLIO IRQ/FIQ, VDL CLUT/LRFORM and Opera header match",
               CHECK_NONE, sport_ok && clio_irq && clio_fiq && vdl_ok && opera_ok && opera_bad,
               "sport %d irq %d fiq %d vdl %d opera %d/%d", sport_ok, clio_irq, clio_fiq, vdl_ok,
               opera_ok, opera_bad);
}

static void CheckCdi(void) {
    char said[160];
    CdiDmaChan ch = { 0x1000u, 0x80004007u, 1u, 0u, 0u, 0u, false };
    CdiDmaStart(&ch, 0x80004007u, 0x80u);
    const bool dma_ok = CdiJudgeDmaNonRecursive(&ch, said, sizeof(said));
    ch.xfers = 2u;
    const bool dma_bad = !CdiJudgeDmaNonRecursive(&ch, said, sizeof(said)) &&
                         StartsWith(said, "CD-i SCC68070 DMA state wrong");
    const bool rgb_ok = (CdiRgb555To888(0x7C00u) == 0xFF0000u) &&
                        (CdiRgb555To888(0x03E0u) == 0x00FF00u) &&
                        (CdiRgb555To888(0x001Fu) == 0x0000FFu);
    CHECK_TRUE(SUITE, "cdi: SCC68070 DMA non-recursive self-write and RGB555 decode match",
               CHECK_NONE, dma_ok && dma_bad && rgb_ok, "dma %d/%d rgb %d", dma_ok, dma_bad,
               rgb_ok);
}

static void CheckPcfx(void) {
    char said[160];
    const uint32_t yuv_blk = PcfxYuv844ToRgb888(0x0088u);
    const uint32_t yuv_gry = PcfxYuv844ToRgb888(0x8088u);
    const uint32_t yuv_wht = PcfxYuv844ToRgb888(0xFF88u);
    const uint32_t comp = PcfxCompositePixel(0xFF0000u, 1u, 0x00FF00u, 2u, 0x0000FFu);
    const uint32_t king = PcfxKingNextAddr(0x10u, 0x00040010u);
    const uint8_t prio[8] = { 0u, 1u, 0u, 0u, 0u, 6u, 0u, 0u };
    const uint8_t lvl_preempt = PcfxIcuResolveLevel(0x22u, 0x22u, prio);
    const uint8_t lvl_after = PcfxIcuResolveLevel(0x02u, 0x22u, prio);
    const bool right =
        PcfxJudgeSubsystems(yuv_gry, comp, lvl_preempt, lvl_after, 0x77u, said, sizeof(said)) &&
        (yuv_blk == 0x000000u) && (yuv_wht == 0xFFFFFFu) && (king == 0x11u);
    const bool bad =
        !PcfxJudgeSubsystems(yuv_gry, 0xFF0000u, lvl_preempt, lvl_after, 0x77u, said, sizeof(said)) &&
        StartsWith(said, "HuC6261 compositor picked 0xFF0000");
    CHECK_TRUE(SUITE, "pcfx: HuC6261 YUV844, dual-VDC priority, KING KRAM inc and ICU preemption",
               CHECK_NONE, right && bad, "right %d bad %d", right, bad);
}

static void CheckVirtualBoy(void) {
    char said[160];
    const uint32_t left_px = VbAnaglyphOverlap(16, 2, 8, 15);
    const uint32_t mid_px = VbAnaglyphOverlap(16, 2, 8, 20);
    const uint32_t right_px = VbAnaglyphOverlap(16, 2, 8, 24);
    // Verify all 8 VSU LFSR taps stay within 15 bits and produce non-trivial cycles
    uint32_t mismatches = 0;
    for (uint8_t tap = 0; tap < 8u; ++tap) {
        uint16_t reg = 1u;
        for (uint32_t i = 0; i < 64u; ++i) {
            reg = VbVsuLfsrStep(reg, tap);
            if ((reg & 0x8000u) != 0u) {
                ++mismatches;
            }
        }
        if (reg == 1u) {
            ++mismatches;
        }
    }
    const bool clock_ok = (VbVsuNoiseExpectedShifts(4000u, 0u) == 22u) &&
                          (VbVsuNoiseExpectedShifts(4000u, 1948u) == 453u);
    const bool right = VbJudgeStereoAndNoise(left_px, mid_px, right_px, mismatches, said,
                                             sizeof(said));
    const bool bad = !VbJudgeStereoAndNoise(left_px, 0xFF0000u, right_px, 0u, said, sizeof(said)) &&
                     StartsWith(said, "VIP anaglyph pixels");
    CHECK_TRUE(SUITE, "vb: VIP stereo parallax anaglyph, VSU 8-tap LFSR and noise divider match",
               CHECK_NONE, right && bad && clock_ok, "right %d bad %d clock %d", right, bad,
               clock_ok);
}

static void CheckNeoGeo(void) {
    char said[160];
    const uint32_t red = NeoGeoColorToRgb888(0x4F00u, false);
    const uint32_t green = NeoGeoColorToRgb888(0x20F0u, false);
    const uint32_t shadow_green = NeoGeoColorToRgb888(0x20F0u, true);
    const uint8_t mvs = NeoGeoStatusB(false);
    const uint8_t aes = NeoGeoStatusB(true);
    const bool io_ok = (NeoGeoP1CntActiveLow(0x11u) == 0xEEu) &&
                       (NeoGeoZ80BankOffset(0x05u, 0x1000u, 0x8000u) == 0x5000u) &&
                       (NeoGeoZ80BankOffset(0x07u, 0x2000u, 0x8000u) == 0x6000u);
    const bool right =
        NeoGeoJudgePaletteAndStatus(red, green, shadow_green, mvs, aes, said, sizeof(said));
    const bool bad =
        !NeoGeoJudgePaletteAndStatus(red, green, 0x00FF00u, mvs, aes, said, sizeof(said)) &&
        StartsWith(said, "Neo Geo palette gave");
    CHECK_TRUE(SUITE, "neogeo: RGB666 dark/shadow palette, MVS/AES status, active-low IO, Z80 bank",
               CHECK_NONE, right && bad && io_ok, "right %d bad %d io %d", right, bad, io_ok);
}

static void CheckPce(void) {
    char said[160];
    const uint8_t mpr[8] = { 0xFFu, 0xF8u, 0u, 0u, 0u, 0u, 0u, 0u };
    const uint32_t phys = PceMprTranslate(mpr, 0x2010u);
    const uint32_t blue = PceGrb333ToRgb888(0x007u);
    const uint32_t red = PceGrb333ToRgb888(0x038u);
    const uint32_t green = PceGrb333ToRgb888(0x1C0u);
    const uint32_t words = PceVdcDmaWordCount(0u);
    const bool right = PceJudgeMmuAndVce(phys, blue, red, green, words, said, sizeof(said));
    const bool bad = !PceJudgeMmuAndVce(phys, blue, red, green, 0u, said, sizeof(said)) &&
                     StartsWith(said, "HuC6270 LENR=0 copied 0 words");
    CHECK_TRUE(SUITE, "pce: HuC6280 MPR MMU, HuC6260 GRB333 palette and HuC6270 DMA count match",
               CHECK_NONE, right && bad, "right %d bad %d", right, bad);
}

static void CheckHandheldsAndPippin(void) {
    char said[160];
    const uint32_t prod = LynxSuzyMul16(1000u, 2000u, false);
    const uint32_t sprod = LynxSuzyMul16((uint16_t)-10, 20u, true);
    const uint32_t lynx_grn = LynxGrb444ToRgb888(0x0F00u);
    const uint32_t ws_phys = WonderSwanMap20(0x04u, 0x1234u);
    const uint32_t ws_red = WonderSwanRgb444To888(0x0F00u);
    const bool ws_irq = WonderSwanLineCmpIrq(100u, 100u, true) &&
                        !WonderSwanLineCmpIrq(99u, 100u, true);
    const uint8_t be[4] = { 0x11u, 0x22u, 0x33u, 0x44u };
    const uint32_t pippin = PippinReadBe32(be);
    const bool right =
        Wave3JudgeHandhelds(prod, lynx_grn, ws_phys, ws_irq, pippin, said, sizeof(said)) &&
        (sprod == (uint32_t)-200) && (ws_red == 0xFF0000u);
    const bool bad =
        !Wave3JudgeHandhelds(prod, lynx_grn, 0x051234u, ws_irq, pippin, said, sizeof(said)) &&
        StartsWith(said, "WonderSwan bank/LINE_CMP wrong");
    CHECK_TRUE(SUITE, "wave3-handhelds: Lynx Suzy/Mikey, WonderSwan bank/LINE_CMP and Pippin BE32",
               CHECK_NONE, right && bad, "right %d bad %d", right, bad);
}

void RunReferenceWave3Consoles(void) {
    CheckDreamcast();
    CheckNes();
    CheckGbAndGbc();
    CheckSmsAndSg1000();
    CheckThreeDo();
    CheckCdi();
    CheckPcfx();
    CheckVirtualBoy();
    CheckNeoGeo();
    CheckPce();
    CheckHandheldsAndPippin();
}
