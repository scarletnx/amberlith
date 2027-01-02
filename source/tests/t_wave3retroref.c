// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../wave3retroref.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *start) {
    return strncmp(text, start, strlen(start)) == 0;
}

static void CheckAtariFamily(void) {
    char said[160];
    uint16_t off = 0;
    const A2600Device dev_tia = A2600DecodeAddr(0x0120u, &off);
    const bool tia_ok = (dev_tia == A2600_DEV_TIA) && (off == 0x20u);
    const A2600Device dev_ram = A2600DecodeAddr(0x01A0u, &off);
    const bool ram_ok = (dev_ram == A2600_DEV_RAM) && (off == 0x20u);
    const bool wsync_ok = (A2600WsyncDeltaCycles(2u) == 152u);
    const uint8_t modef_fg = Atari800ModeFColor(0x1Eu, 0xCAu);
    const bool m7800_ok = (Atari7800Maria160APixel(0xE4u, 0u) == 3u) &&
                          (Atari7800Maria160APixel(0xE4u, 3u) == 0u);
    const uint32_t jag_red = JaguarRgb16To888(0xF800u);
    const bool jag_cry = (JaguarCry16To888(0xF0FFu) == 0xFF0000u) &&
                         (JaguarCry16To888(0x0FFFu) == 0x00FF00u) &&
                         (JaguarCry16To888(0x00FFu) == 0x0000FFu) &&
                         (JaguarCry16To888(0x88FFu) == 0xFFFFFFu);
    const uint32_t olp = JaguarOlpCombine(0x0000u, 0x0002u);
    const uint32_t mut_lo = JaguarOpDecrementHeight(0x020080C0u);
    const uint32_t mut_h = (mut_lo >> 14) & 0x3FFu;
    const bool right = AtariJudgeFamily(dev_tia, modef_fg, jag_red, olp, mut_h, said, sizeof(said));
    const bool bad = !AtariJudgeFamily(A2600_DEV_RAM, modef_fg, jag_red, olp, mut_h, said,
                                       sizeof(said)) &&
                     StartsWith(said, "A2600 stack push $0120 did not alias TIA");
    CHECK_TRUE(SUITE,
               "atari: A2600 TIA alias/WSYNC, 800/7800 ANTIC/MARIA and Jaguar Tom/CRY16/OP match",
               CHECK_NONE, tia_ok && ram_ok && wsync_ok && m7800_ok && jag_cry && right && bad,
               "tia %d ram %d wsync %d 7800 %d cry %d right %d bad %d", tia_ok, ram_ok, wsync_ok,
               m7800_ok, jag_cry, right, bad);
}

static void CheckC64(void) {
    char said[160];
    const C64Region r37 = C64PlaReadRegion(0x37u, 0x2Fu, 0xA000u);
    const C64Region r35 = C64PlaReadRegion(0x35u, 0x2Fu, 0xA000u);
    const C64Region r33 = C64PlaReadRegion(0x33u, 0x2Fu, 0xD008u);
    const C64Region r34 = C64PlaReadRegion(0x34u, 0x2Fu, 0xD020u);
    const uint8_t colram = C64ColorRamRead(0x3Au);
    const uint16_t bank1 = C64Cia2VicBank(0x02u);
    const uint16_t bank0 = C64Cia2VicBank(0x03u);
    const uint32_t sid_f = C64SidExpectedFrames(96u);
    const bool right =
        C64JudgePlaAndDevices(r37, r35, r33, r34, colram, bank1, said, sizeof(said)) &&
        (bank0 == 0x0000u) && (sid_f == 4789u);
    const bool bad =
        !C64JudgePlaAndDevices(r37, r35, r33, r34, 0x3Au, bank1, said, sizeof(said)) &&
        StartsWith(said, "C64 Color RAM read 0x3A");
    CHECK_TRUE(SUITE, "c64: 6510 PLA banking, Color RAM nibble, CIA2 VIC bank and SID period match",
               CHECK_NONE, right && bad, "right %d bad %d", right, bad);
}

static void CheckAmiga(void) {
    char said[160];
    uint16_t dmacon = AmigaApplySetClr(0x0000u, 0x83C0u);
    dmacon = AmigaApplySetClr(dmacon, 0x0040u);
    const uint8_t ipl_v = AmigaPaulaIpl(0xC020u, 0x0020u);
    const uint8_t ipl_p = AmigaPaulaIpl(0xC008u, 0x0008u);
    const uint16_t blit_cp = AmigaBlitterMinterm(0xF0u, 0xA55Au, 0x0000u, 0x0000u);
    const uint16_t blit_ck = AmigaBlitterMinterm(0xCAu, 0x0F0Fu, 0xFFFFu, 0x5555u);
    const uint32_t wht = AmigaDeniseRgb444To888(0x0FFFu);
    const bool right =
        AmigaJudgeCustomChips(dmacon, ipl_v, blit_ck, wht, said, sizeof(said)) &&
        (ipl_p == 2u) && (blit_cp == 0xA55Au);
    const bool bad =
        !AmigaJudgeCustomChips(dmacon, 2u, blit_ck, wht, said, sizeof(said)) &&
        StartsWith(said, "Paula VERTB gave IPL 2");
    CHECK_TRUE(SUITE, "amiga: Paula SET/CLR & IPL, Agnus Blitter minterms and Denise RGB444 match",
               CHECK_NONE, right && bad, "right %d bad %d", right, bad);
}

static void CheckPcQ35(void) {
    char said[160];
    const uint32_t r_9f_cl = Q35ReadPhys(0x9FFFFu, 2u, false, false);
    const uint32_t r_9f_op = Q35ReadPhys(0x9FFFFu, 2u, true, false);
    const uint32_t r_ff_rom = Q35ReadPhys(0xFFFFFu, 2u, false, false);
    const uint32_t r_ff_ram = Q35ReadPhys(0xFFFFFu, 2u, false, true);
    Q35MemState st = { 0u, 0u, 0u, 0u };
    uint8_t ram_a[4] = { 0 };
    uint8_t ram_b[4] = { 0 };
    Q35WritePhys(&st, 0x9FFFFu, 2u, 0x8281u, false, false, ram_a);
    Q35WritePhys(&st, 0xFFFFFu, 2u, 0x8281u, false, false, ram_b);
    const bool writes_ok = (ram_a[0] == 0x81u) && (ram_a[1] == Q35TestRamByte(0xA0000u)) &&
                           (ram_b[0] == Q35TestRamByte(0xFFFFFu)) && (ram_b[1] == 0x82u);
    const bool right =
        Q35JudgeBoundaryCrossings(r_9f_cl, r_9f_op, r_ff_rom, r_ff_ram, &st, said, sizeof(said)) &&
        writes_ok;
    st.vga_writes = 0u;
    const bool bad =
        !Q35JudgeBoundaryCrossings(r_9f_cl, r_9f_op, r_ff_rom, r_ff_ram, &st, said, sizeof(said)) &&
        StartsWith(said, "Q35 write counters wrong");
    CHECK_TRUE(SUITE,
               "pcq35: unaligned A0000/100000 SMRAM and PAM boundary reads, writes and cache match",
               CHECK_NONE, right && bad, "right %d bad %d", right, bad);
}

static void CheckArcadeBoards(void) {
    char said[160];
    const uint32_t cps_prod = Cps1Mul16(1000u, 2000u);
    const uint8_t cps_jamma = Cps1JammaP1(0x0011u);
    const uint32_t s16_blu = SegaS16PalToRgb888(0x4F00u);
    const bool s16_all = (SegaS16PalToRgb888(0x30FFu) == 0xFFFF00u) &&
                         (SegaS16PalToRgb888(0x20F0u) == 0x00FF00u) &&
                         (SegaS16PalToRgb888(0x100Fu) == 0xFF0000u);
    const bool cave_ok = (CaveValidateRomSize(0x80000u, false, 0u) == 0) &&
                         (CaveValidateRomSize(0x10014u, true, 1u) == 0);
    const int32_t cave_rej = CaveValidateRomSize(0x80001u, false, 0u);
    const uint8_t mid_sh = Midway8080BarrelShift(0xC0u, 0x03u, 4u);
    uint32_t sx = 0u;
    uint32_t sy = 0u;
    Midway8080RotateCoord(10u, 20u, &sx, &sy);
    const bool mid_rot = (sx == 20u) && (sy == 245u);
    const uint8_t wil_px = WilliamsSc2BlitPixel(0x05u, 0x00u, false, false);
    const bool extras_ok = (TaitoF2Rgb555To888(0x7C00u) == 0xFF0000u) &&
                           (GalaxianStarfieldStep(0u) == 1u) &&
                           (NamcoZ80TileVramOffset(0u, 0u) == 0x3DFu);
    const bool right = ArcadeJudgeBoards(cps_prod, cps_jamma, s16_blu, cave_rej, mid_sh, wil_px,
                                         said, sizeof(said)) &&
                       s16_all && cave_ok && mid_rot && extras_ok;
    const bool bad =
        !ArcadeJudgeBoards(cps_prod, 0xFFu, s16_blu, cave_rej, mid_sh, wil_px, said, sizeof(said)) &&
        StartsWith(said, "CPS-1 mul/JAMMA wrong");
    CHECK_TRUE(SUITE,
               "arcade: CPS-1, System 16B, CAVE, Midway 8080, Williams, Taito F2, Galaxian, Namco",
               CHECK_NONE, right && bad, "right %d bad %d", right, bad);
}

void RunReferenceWave3Retro(void) {
    CheckAtariFamily();
    CheckC64();
    CheckAmiga();
    CheckPcQ35();
    CheckArcadeBoards();
}
