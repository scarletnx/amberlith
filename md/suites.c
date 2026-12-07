// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mega Drive hardware test suites:
//   md_cpu   - 68000 ALU, MULU/DIVU, BCD (ABCD/SBCD/NBCD), RAM mirror, TRAP #0
//   md_vdp   - VRAM/CRAM/VSRAM, odd-address swap, 68k/fill/copy DMA, HV counter, H/V-int, sprite flags
//   md_z80   - Z80 busreq/reset, RAM mirror, Z80 execution + 68k bank window, VBlank IRQ (IM 1)
//   md_sound - YM2612 Timer A & Timer B overflow/status/reset, PSG writes
//   md_io    - Version register, 3-button/6-button TH protocol idle & phase 5/6/7 ID

#include <stdint.h>

#include "md_io.h"

/* Known constant in ROM for Z80 bank-window read test */
const uint8_t MD_ROM_MAGIC[4] = { 0x5A, 0xA5, 0x3C, 0xC3 };

static void WaitVBlankFrames(uint32_t n) {
    uint32_t start = g_vint_count;
    while ((g_vint_count - start) < n) {
        __asm__ volatile("nop");
    }
}

/* ---- md_cpu ------------------------------------------------------------------------------------ */

void RunMdCpu(void) {
    /* MULU.W & MULS.W */
    uint32_t mulu_r = 0;
    __asm__ volatile("move.l #0x00001234, %0\n\tmulu.w #0x0010, %0" : "=d"(mulu_r));
    MdCheck("md_cpu", "mulu_w", mulu_r == 0x12340u, mulu_r, 0x12340u);

    int32_t muls_r = 0;
    __asm__ volatile("move.l #0xFFFFFFFE, %0\n\tmuls.w #3, %0" : "=d"(muls_r));
    MdCheck("md_cpu", "muls_w", muls_r == -6, (uint32_t)muls_r, (uint32_t)-6);

    /* DIVU.W: 100 / 7 = Q 14 (0x000E), R 2 (0x0002) -> 0x0002000E */
    uint32_t divu_r = 100u;
    __asm__ volatile("divu.w #7, %0" : "+d"(divu_r));
    MdCheck("md_cpu", "divu_w", divu_r == 0x0002000Eu, divu_r, 0x0002000Eu);

    /* ABCD: 0x19 + 0x28 = 0x47 */
    uint32_t abcd_a = 0x19u, abcd_b = 0x28u;
    __asm__ volatile("move #0, %%ccr\n\tabcd %1, %0" : "+d"(abcd_b) : "d"(abcd_a) : "cc");
    MdCheck("md_cpu", "abcd_19_28", (abcd_b & 0xFFu) == 0x47u, abcd_b & 0xFFu, 0x47u);

    /* SBCD: 0x47 - 0x19 = 0x28 */
    uint32_t sbcd_a = 0x19u, sbcd_b = 0x47u;
    __asm__ volatile("move #0, %%ccr\n\tsbcd %1, %0" : "+d"(sbcd_b) : "d"(sbcd_a) : "cc");
    MdCheck("md_cpu", "sbcd_47_19", (sbcd_b & 0xFFu) == 0x28u, sbcd_b & 0xFFu, 0x28u);

    /* NBCD: 0 - 0x25 = 0x75 */
    uint32_t nbcd_v = 0x25u;
    __asm__ volatile("move #0, %%ccr\n\tnbcd %0" : "+d"(nbcd_v) : : "cc");
    MdCheck("md_cpu", "nbcd_25", (nbcd_v & 0xFFu) == 0x75u, nbcd_v & 0xFFu, 0x75u);

    /* Work RAM mirror: 0xFF8000 == 0xE08000 */
    volatile uint16_t *ram_hi = (volatile uint16_t *)0xFF8000;
    volatile uint16_t *ram_lo = (volatile uint16_t *)0xE08000;
    *ram_hi = 0xA55Au;
    uint16_t mir = *ram_lo;
    MdCheck("md_cpu", "wram_mirror", mir == 0xA55Au, mir, 0xA55Au);

    /* TRAP #0 exception & RTE */
    uint32_t before = g_trap0_count;
    __asm__ volatile("trap #0");
    uint32_t delta = g_trap0_count - before;
    MdCheck("md_cpu", "trap0_rte", delta == 1u, delta, 1u);
}

/* ---- md_vdp ------------------------------------------------------------------------------------ */

void RunMdVdp(void) {
    VdpReg(0, 0x04u);   /* mode 5 */
    VdpReg(1, 0x54u);   /* display on, DMA on, mode 5, V-int off */
    VdpReg(12, 0x81u);  /* H40 */
    VdpReg(15, 2u);     /* auto-inc 2 */

    /* VRAM write/read + auto-increment */
    VdpCmd(1u, 0x0100u);
    VDP_DATA = 0x1234u;
    VDP_DATA = 0x5678u;
    VdpCmd(0u, 0x0100u);
    uint16_t v0 = VDP_DATA;
    uint16_t v1 = VDP_DATA;
    MdCheck("md_vdp", "vram_rw", v0 == 0x1234u && v1 == 0x5678u, ((uint32_t)v0 << 16) | v1, 0x12345678u);

    /* Odd-address VRAM byte-swap write */
    VdpCmd(1u, 0x0105u);
    VDP_DATA = 0xABCDu;
    VdpCmd(0u, 0x0104u);
    uint16_t vodd = VDP_DATA;
    MdCheck("md_vdp", "vram_odd_swap", vodd == 0xCDABu, vodd, 0xCDABu);

    /* CRAM write/read (masked to 0x0EEE) */
    VdpCmd(3u, 0x0002u);
    VDP_DATA = 0x0E42u;
    VdpCmd(8u, 0x0002u);
    uint16_t cr = (uint16_t)(VDP_DATA & 0x0EEEu);
    MdCheck("md_vdp", "cram_rw", cr == 0x0E42u, cr, 0x0E42u);

    /* VSRAM write/read */
    VdpCmd(5u, 0x0000u);
    VDP_DATA = 0x0123u;
    VdpCmd(4u, 0x0000u);
    uint16_t vs = (uint16_t)(VDP_DATA & 0x07FFu);
    MdCheck("md_vdp", "vsram_rw", vs == 0x0123u, vs, 0x0123u);

    /* 68000 -> VRAM DMA */
    volatile uint16_t *src = (volatile uint16_t *)0xFF8100;
    src[0] = 0xDEADu;
    src[1] = 0xBEEFu;
    VdpReg(15, 2u);
    VdpReg(19, 2u);
    VdpReg(20, 0u);
    VdpReg(21, 0x80u);  /* (0xFF8100 >> 1) = 0x7FC080 */
    VdpReg(22, 0xC0u);
    VdpReg(23, 0x7Fu);
    VdpCmd(0x21u, 0x0200u);
    VdpCmd(0u, 0x0200u);
    uint16_t d0 = VDP_DATA;
    uint16_t d1 = VDP_DATA;
    MdCheck("md_vdp", "dma_68k_vram", d0 == 0xDEADu && d1 == 0xBEEFu, ((uint32_t)d0 << 16) | d1, 0xDEADBEEFu);

    /* VRAM Fill DMA */
    VdpReg(15, 1u);
    VdpReg(19, 4u);
    VdpReg(20, 0u);
    VdpReg(23, 0x80u);
    VdpCmd(0x21u, 0x0300u);
    VDP_DATA = 0xAA55u;
    while (VDP_CTRL & 2u) {}
    VdpReg(15, 2u);
    VdpCmd(0u, 0x0302u);
    uint16_t df = VDP_DATA;
    MdCheck("md_vdp", "dma_fill", df == 0xAAAAu, df, 0xAAAAu);

    /* VRAM Copy DMA (copy 2 bytes from 0x0200 -> 0x0400; CD5=1, CD4=1 -> code 0x30) */
    VdpReg(15, 1u);
    VdpReg(19, 2u);
    VdpReg(20, 0u);
    VdpReg(21, 0x00u);
    VdpReg(22, 0x02u);
    VdpReg(23, 0xC0u);
    VdpCmd(0x30u, 0x0400u);
    while (VDP_CTRL & 2u) {}
    VdpReg(15, 2u);
    VdpCmd(0u, 0x0400u);
    uint16_t dc = VDP_DATA;
    MdCheck("md_vdp", "dma_copy", dc == 0xDEADu, dc, 0xDEADu);

    /* HV counter changes over time */
    uint16_t hv0 = VDP_HV;
    uint16_t hv1 = hv0;
    for (uint32_t i = 0; i < 4000u && hv1 == hv0; ++i) {
        hv1 = VDP_HV;
    }
    MdCheck("md_vdp", "hv_counter_moves", hv1 != hv0, hv1, hv0);

    /* V-int (level 6) and H-int (level 4) firing */
    g_vint_count = 0;
    g_hint_count = 0;
    VdpReg(10, 15u);    /* H-int every 16 lines (~14 per frame) */
    VdpReg(0, 0x14u);   /* IE1 (H-int) on */
    VdpReg(1, 0x64u);   /* display on, IE0 (V-int) on */
    __asm__ volatile("move.w #0x2000, %sr");
    WaitVBlankFrames(3u);
    __asm__ volatile("move.w #0x2700, %sr");
    VdpReg(0, 0x04u);
    VdpReg(1, 0x44u);
    MdCheck("md_vdp", "vint_fired", g_vint_count >= 3u, g_vint_count, 3u);
    MdCheck("md_vdp", "hint_fired", g_hint_count >= 20u, g_hint_count, 20u);
}

/* ---- md_z80 ------------------------------------------------------------------------------------ */

void RunMdZ80(void) {
    /* Request Z80 bus and release reset */
    Z80_BUSREQ = 0x0100u;
    Z80_RESET  = 0x0100u;
    uint32_t guard = 0;
    while ((Z80_BUSREQ & 0x0100u) != 0u && guard < 10000u) {
        ++guard;
    }
    MdCheck("md_z80", "busreq_granted", (Z80_BUSREQ & 0x0100u) == 0u, Z80_BUSREQ, 0u);

    /* Z80 RAM mirror: A00042 == A02042 */
    Z80_RAM[0x0042] = 0x77u;
    uint8_t zmir = Z80_RAM[0x2042];
    MdCheck("md_z80", "zram_mirror", zmir == 0x77u, zmir, 0x77u);

    /* Upload Z80 program that:
     *   - sets bank register (6000h) to bank of MD_ROM_MAGIC (addr >> 15)
     *   - reads MD_ROM_MAGIC[0] via 8000h | (addr & 7FFFh)
     *   - stores it at Z80 RAM 1000h
     *   - sets IM 1, EI, increments 1001h in VBlank IRQ handler (0038h), HALTs
     */
    uint32_t magic_addr = (uint32_t)(uintptr_t)&MD_ROM_MAGIC[0];
    uint16_t bank = (uint16_t)(magic_addr >> 15);
    uint16_t win  = (uint16_t)(0x8000u | (magic_addr & 0x7FFFu));

    for (uint32_t i = 0; i < 0x1010u; ++i) {
        Z80_RAM[i] = 0x00u;
    }

    uint32_t p = 0;
    Z80_RAM[p++] = 0x31u; Z80_RAM[p++] = 0xF0u; Z80_RAM[p++] = 0x1Fu; /* LD SP, 1FF0h */
    Z80_RAM[p++] = 0x21u; Z80_RAM[p++] = 0x00u; Z80_RAM[p++] = 0x60u; /* LD HL, 6000h */
    for (int bit = 0; bit < 9; ++bit) {
        Z80_RAM[p++] = 0x36u;                                         /* LD (HL), bit */
        Z80_RAM[p++] = (uint8_t)((bank >> bit) & 1u);
    }
    Z80_RAM[p++] = 0x3Au; Z80_RAM[p++] = (uint8_t)(win & 0xFFu); Z80_RAM[p++] = (uint8_t)(win >> 8); /* LD A, (win) */
    Z80_RAM[p++] = 0x32u; Z80_RAM[p++] = 0x00u; Z80_RAM[p++] = 0x10u; /* LD (1000h), A */
    Z80_RAM[p++] = 0xEDu; Z80_RAM[p++] = 0x56u;                       /* IM 1 */
    Z80_RAM[p++] = 0xFBu;                                             /* EI */
    Z80_RAM[p++] = 0x76u;                                             /* HALT */
    Z80_RAM[p++] = 0x18u; Z80_RAM[p++] = 0xFDu;                       /* JR -3 (EI; HALT loop) */

    /* IM 1 VBlank IRQ handler at 0038h: LD HL, 1001h; INC (HL); EI; RETI */
    uint32_t h = 0x38u;
    Z80_RAM[h++] = 0x21u; Z80_RAM[h++] = 0x01u; Z80_RAM[h++] = 0x10u;
    Z80_RAM[h++] = 0x34u;
    Z80_RAM[h++] = 0xFBu;
    Z80_RAM[h++] = 0xEDu; Z80_RAM[h++] = 0x4Du;

    /* Reset Z80 and let it run for 3 VBlanks */
    Z80_RESET  = 0x0000u;
    Z80_BUSREQ = 0x0000u;
    for (volatile int i = 0; i < 64; ++i) {}
    Z80_RESET  = 0x0100u;

    VdpReg(1, 0x64u);
    __asm__ volatile("move.w #0x2000, %sr");
    WaitVBlankFrames(3u);
    __asm__ volatile("move.w #0x2700, %sr");
    VdpReg(1, 0x44u);

    Z80_BUSREQ = 0x0100u;
    while ((Z80_BUSREQ & 0x0100u) != 0u) {}
    uint8_t got_magic = Z80_RAM[0x1000];
    uint8_t got_irqs  = Z80_RAM[0x1001];
    MdCheck("md_z80", "z80_bank_read_rom", got_magic == 0x5Au, got_magic, 0x5Au);
    MdCheck("md_z80", "z80_vblank_irq", got_irqs >= 2u, got_irqs, 2u);
}

/* ---- md_sound ---------------------------------------------------------------------------------- */

void RunMdSound(void) {
    /* Request Z80 bus to talk to YM2612 */
    Z80_BUSREQ = 0x0100u;
    Z80_RESET  = 0x0100u;
    while ((Z80_BUSREQ & 0x0100u) != 0u) {}

    /* Timer A = 1020 (4 * 1008 master clocks), Timer B = 255 (16 * 1008 master clocks) */
    YM_ADDR0 = 0x24u; YM_DATA0 = 0xFFu;
    YM_ADDR0 = 0x25u; YM_DATA0 = 0x00u;
    YM_ADDR0 = 0x26u; YM_DATA0 = 0xFFu;
    YM_ADDR0 = 0x27u; YM_DATA0 = 0x3Fu; /* reset + load + enable both */

    uint8_t st = 0;
    for (uint32_t i = 0; i < 10000u && (st & 3u) != 3u; ++i) {
        st = YM_ADDR0;
    }
    MdCheck("md_sound", "ym2612_timers_ab_overflow", (st & 3u) == 3u, st & 3u, 3u);

    /* Reset Timer A flag (bit 4) -> only Timer B (bit 1) stays set */
    YM_ADDR0 = 0x27u; YM_DATA0 = 0x10u;
    uint8_t st2 = (uint8_t)(YM_ADDR0 & 3u);
    MdCheck("md_sound", "ym2612_timer_a_reset", st2 == 2u, st2, 2u);

    /* Reset Timer B flag (bit 5) -> both cleared */
    YM_ADDR0 = 0x27u; YM_DATA0 = 0x20u;
    uint8_t st3 = (uint8_t)(YM_ADDR0 & 3u);
    MdCheck("md_sound", "ym2612_timer_b_reset", st3 == 0u, st3, 0u);

    /* Silence all 4 PSG channels */
    PSG_PORT = 0x9Fu;
    PSG_PORT = 0xBFu;
    PSG_PORT = 0xDFu;
    PSG_PORT = 0xFFu;
    MdCheck("md_sound", "psg_silence_writes", 1, 1u, 1u);
}

/* ---- md_io ------------------------------------------------------------------------------------- */

void RunMdIo(void) {
    uint8_t ver = IO_VERSION;
    MdCheck("md_io", "version_no_exp_bit5", (ver & 0x20u) == 0x20u, ver, 0x20u);

    /* 6-button controller TH protocol on port 1 (idle: no buttons pressed) */
    IO_DATA1 = 0x40u;
    IO_CTRL1 = 0x40u;
    uint8_t p0 = (uint8_t)(IO_DATA1 & 0x7Fu);   /* TH=1 idle: 0x7F */
    IO_DATA1 = 0x00u;
    uint8_t p1 = (uint8_t)(IO_DATA1 & 0x7Fu);   /* TH=0 idle: 0x33 */
    IO_DATA1 = 0x40u;                           /* phase 2 */
    IO_DATA1 = 0x00u;                           /* phase 3 */
    IO_DATA1 = 0x40u;                           /* phase 4 */
    IO_DATA1 = 0x00u;                           /* phase 5: 6-btn ID (low nibble 0) */
    uint8_t p5 = (uint8_t)(IO_DATA1 & 0x0Fu);
    IO_DATA1 = 0x40u;                           /* phase 6: extra buttons idle (0x7F) */
    uint8_t p6 = (uint8_t)(IO_DATA1 & 0x7Fu);
    IO_DATA1 = 0x00u;                           /* phase 7: low nibble 0xF */
    uint8_t p7 = (uint8_t)(IO_DATA1 & 0x0Fu);

    MdCheck("md_io", "pad1_th1_idle", p0 == 0x7Fu, p0, 0x7Fu);
    MdCheck("md_io", "pad1_th0_idle", p1 == 0x33u, p1, 0x33u);
    MdCheck("md_io", "pad1_6btn_id", p5 == 0x00u && p6 == 0x7Fu && p7 == 0x0Fu,
            ((uint32_t)p5 << 16) | ((uint32_t)p6 << 8) | p7, 0x007F0Fu);
}
