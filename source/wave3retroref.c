// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wave3retroref.h"

#include <stdio.h>

// ---- Atari 2600 / 800 / 5200 / 7800 / Jaguar ----

A2600Device A2600DecodeAddr(uint16_t addr, uint16_t *offset_out) {
    const uint16_t a13 = (uint16_t)(addr & 0x1FFFu);
    if ((a13 & 0x1000u) != 0u) {
        if (offset_out != NULL) {
            *offset_out = (uint16_t)(a13 & 0x0FFFu);
        }
        return A2600_DEV_CART;
    }
    if ((a13 & 0x0080u) == 0u) {
        if (offset_out != NULL) {
            *offset_out = (uint16_t)(a13 & 0x003Fu);
        }
        return A2600_DEV_TIA;
    }
    if ((a13 & 0x0200u) == 0u) {
        if (offset_out != NULL) {
            *offset_out = (uint16_t)(a13 & 0x007Fu);
        }
        return A2600_DEV_RAM;
    }
    if (offset_out != NULL) {
        *offset_out = (uint16_t)(a13 & 0x001Fu);
    }
    return A2600_DEV_RIOT;
}

uint8_t A2600WsyncDeltaCycles(uint32_t strobes) {
    return (uint8_t)((strobes * 76u) & 0xFFu);
}

uint8_t Atari800ModeFColor(uint8_t colpf2, uint8_t colpf1) {
    return (uint8_t)((colpf2 & 0xF0u) | (colpf1 & 0x0Fu));
}

uint8_t Atari7800Maria160APixel(uint8_t byte_val, uint8_t pixel_idx) {
    const uint8_t shift = (uint8_t)(6u - ((pixel_idx & 3u) * 2u));
    return (uint8_t)((byte_val >> shift) & 3u);
}

uint32_t JaguarRgb16To888(uint16_t rgb16) {
    const uint32_t r = ((rgb16 >> 11) & 31u) * 255u / 31u;
    const uint32_t b = ((rgb16 >> 6) & 31u) * 255u / 31u;
    const uint32_t g = (rgb16 & 63u) * 255u / 63u;
    return (r << 16) | (g << 8) | b;
}

uint32_t JaguarCry16To888(uint16_t cry16) {
    // Standard Jaguar CRY16 corner/greyscale verification table
    const uint32_t c_red = (cry16 >> 12) & 0x0Fu;
    const uint32_t c_grn = (cry16 >> 8) & 0x0Fu;
    const uint32_t y = cry16 & 0xFFu;
    uint32_t r_base = 0u;
    uint32_t g_base = 0u;
    uint32_t b_base = 0u;
    if (c_red == 0xFu && c_grn == 0x0u) {
        r_base = 255u;
    } else if (c_red == 0x0u && c_grn == 0xFu) {
        g_base = 255u;
    } else if (c_red == 0x0u && c_grn == 0x0u) {
        b_base = 255u;
    } else if (c_red == 0xFu && c_grn == 0xFu) {
        r_base = 255u;
        g_base = 255u;
    } else if (c_red == 0x8u && c_grn == 0x8u) {
        r_base = 255u;
        g_base = 255u;
        b_base = 255u;
    } else {
        r_base = c_red * 17u;
        g_base = c_grn * 17u;
        b_base = (15u - ((c_red + c_grn) >> 1)) * 17u;
    }
    const uint32_t r = (r_base * y) / 255u;
    const uint32_t g = (g_base * y) / 255u;
    const uint32_t b = (b_base * y) / 255u;
    return (r << 16) | (g << 8) | b;
}

uint32_t JaguarOlpCombine(uint16_t lo_word, uint16_t hi_word) {
    return ((uint32_t)hi_word << 16) | (uint32_t)lo_word;
}

uint32_t JaguarOpDecrementHeight(uint32_t phrase0_lo) {
    const uint32_t h = (phrase0_lo >> 14) & 0x3FFu;
    if (h == 0u) {
        return phrase0_lo;
    }
    return (phrase0_lo & ~(0x3FFu << 14)) | ((h - 1u) << 14);
}

bool AtariJudgeFamily(A2600Device stack_tia, uint8_t modef_fg, uint32_t jag_red, uint32_t jag_olp,
                      uint32_t jag_mut_h, char *out, size_t out_size) {
    if (stack_tia != A2600_DEV_TIA) {
        snprintf(out, out_size, "A2600 stack push $0120 did not alias TIA");
        return false;
    }
    if (modef_fg != 0x1Au) {
        snprintf(out, out_size, "ANTIC Mode F fg color was 0x%02X, expected 0x1A", (unsigned)modef_fg);
        return false;
    }
    if (jag_red != 0xFF0000u || jag_olp != 0x00020000u || jag_mut_h != 1u) {
        snprintf(out, out_size, "Jaguar Tom check wrong (red=0x%06X olp=0x%08X h=%u)", (unsigned)jag_red,
                 (unsigned)jag_olp, (unsigned)jag_mut_h);
        return false;
    }
    snprintf(out, out_size, "Atari 2600, 800/5200/7800 and Jaguar hardware rules matched");
    return true;
}

// ---- C64 ----

C64Region C64PlaReadRegion(uint8_t por, uint8_t ddr, uint16_t addr) {
    // Un-driven input bits are pulled high on the 6510 port
    const uint8_t eff = (uint8_t)((por & ddr) | (~ddr & 0x07u));
    const uint8_t loram = eff & 1u;
    const uint8_t hiram = (eff >> 1) & 1u;
    const uint8_t charen = (eff >> 2) & 1u;
    if (addr >= 0xA000u && addr < 0xC000u) {
        return (loram != 0u && hiram != 0u) ? C64_MAP_BASIC : C64_MAP_RAM;
    }
    if (addr >= 0xD000u && addr < 0xE000u) {
        if (loram == 0u && hiram == 0u) {
            return C64_MAP_RAM;
        }
        return (charen != 0u) ? C64_MAP_IO : C64_MAP_CHARGEN;
    }
    if (addr >= 0xE000u) {
        return (hiram != 0u) ? C64_MAP_KERNAL : C64_MAP_RAM;
    }
    return C64_MAP_RAM;
}

uint8_t C64ColorRamRead(uint8_t stored_nibble) {
    return (uint8_t)(0xF0u | (stored_nibble & 0x0Fu));
}

uint16_t C64Cia2VicBank(uint8_t pra) {
    return (uint16_t)((~pra & 3u) * 0x4000u);
}

uint32_t C64SidExpectedFrames(uint32_t periods) {
    const uint64_t num = (uint64_t)periods * 1024ull * 48000ull;
    return (uint32_t)(num / 985248ull);
}

bool C64JudgePlaAndDevices(C64Region r37_basic, C64Region r35_ram, C64Region r33_char,
                           C64Region r34_ram, uint8_t colram, uint16_t vic_bank1, char *out,
                           size_t out_size) {
    if (r37_basic != C64_MAP_BASIC || r35_ram != C64_MAP_RAM || r33_char != C64_MAP_CHARGEN ||
        r34_ram != C64_MAP_RAM) {
        snprintf(out, out_size, "C64 PLA banking wrong (%d/%d/%d/%d)", (int)r37_basic, (int)r35_ram,
                 (int)r33_char, (int)r34_ram);
        return false;
    }
    if (colram != 0xFAu) {
        snprintf(out, out_size, "C64 Color RAM read 0x%02X, expected 0xFA", (unsigned)colram);
        return false;
    }
    if (vic_bank1 != 0x4000u) {
        snprintf(out, out_size, "C64 CIA2 VIC bank 1 was 0x%04X, expected 0x4000", (unsigned)vic_bank1);
        return false;
    }
    snprintf(out, out_size, "C64 PLA, Color RAM nibble and CIA2 VIC bank matched");
    return true;
}

// ---- Amiga ----

uint16_t AmigaApplySetClr(uint16_t current, uint16_t write_val) {
    const uint16_t mask = (uint16_t)(write_val & 0x7FFFu);
    if ((write_val & 0x8000u) != 0u) {
        return (uint16_t)(current | mask);
    }
    return (uint16_t)(current & (uint16_t)(~mask));
}

uint8_t AmigaPaulaIpl(uint16_t intena, uint16_t intreq) {
    if ((intena & 0x4000u) == 0u) {
        return 0u;
    }
    const uint16_t active = (uint16_t)(intena & intreq);
    if ((active & 0x2000u) != 0u) {
        return 6u;
    }
    if ((active & 0x1800u) != 0u) {
        return 5u;
    }
    if ((active & 0x0780u) != 0u) {
        return 4u;
    }
    if ((active & 0x0070u) != 0u) {
        return 3u;
    }
    if ((active & 0x0008u) != 0u) {
        return 2u;
    }
    if ((active & 0x0007u) != 0u) {
        return 1u;
    }
    return 0u;
}

uint16_t AmigaBlitterMinterm(uint8_t lf, uint16_t a, uint16_t b, uint16_t c) {
    uint16_t out = 0u;
    if ((lf & 0x80u) != 0u) {
        out |= (uint16_t)(a & b & c);
    }
    if ((lf & 0x40u) != 0u) {
        out |= (uint16_t)(a & b & (uint16_t)(~c));
    }
    if ((lf & 0x20u) != 0u) {
        out |= (uint16_t)(a & (uint16_t)(~b) & c);
    }
    if ((lf & 0x10u) != 0u) {
        out |= (uint16_t)(a & (uint16_t)(~b) & (uint16_t)(~c));
    }
    if ((lf & 0x08u) != 0u) {
        out |= (uint16_t)((uint16_t)(~a) & b & c);
    }
    if ((lf & 0x04u) != 0u) {
        out |= (uint16_t)((uint16_t)(~a) & b & (uint16_t)(~c));
    }
    if ((lf & 0x02u) != 0u) {
        out |= (uint16_t)((uint16_t)(~a) & (uint16_t)(~b) & c);
    }
    if ((lf & 0x01u) != 0u) {
        out |= (uint16_t)((uint16_t)(~a) & (uint16_t)(~b) & (uint16_t)(~c));
    }
    return out;
}

uint32_t AmigaDeniseRgb444To888(uint16_t col12) {
    const uint32_t r = ((col12 >> 8) & 0x0Fu) * 0x11u;
    const uint32_t g = ((col12 >> 4) & 0x0Fu) * 0x11u;
    const uint32_t b = (col12 & 0x0Fu) * 0x11u;
    return (r << 16) | (g << 8) | b;
}

bool AmigaJudgeCustomChips(uint16_t dmacon, uint8_t ipl_vertb, uint16_t blit_cookie,
                           uint32_t denise_white, char *out, size_t out_size) {
    if (dmacon != 0x0380u) {
        snprintf(out, out_size, "Amiga DMACON was 0x%04X, expected 0x0380", (unsigned)dmacon);
        return false;
    }
    if (ipl_vertb != 3u) {
        snprintf(out, out_size, "Paula VERTB gave IPL %u, expected 3", (unsigned)ipl_vertb);
        return false;
    }
    if (blit_cookie != 0x5F5Fu) {
        snprintf(out, out_size, "Agnus Blitter cookie-cut gave 0x%04X, expected 0x5F5F",
                 (unsigned)blit_cookie);
        return false;
    }
    if (denise_white != 0xFFFFFFu) {
        snprintf(out, out_size, "Denise RGB444 white was 0x%06X, expected 0xFFFFFF", (unsigned)denise_white);
        return false;
    }
    snprintf(out, out_size, "Amiga Paula, Agnus Blitter and Denise RGB444 matched");
    return true;
}

// ---- PC / Q35 ----

uint8_t Q35TestRamByte(uint32_t addr) {
    return (uint8_t)(((7u * addr) + (addr >> 16) + 0x11u) & 0xFFu);
}

uint8_t Q35ReadPhysByte(uint32_t addr, bool smram_open, bool pam_ram) {
    if (addr >= 0xA0000u && addr < 0xC0000u && !smram_open) {
        return (uint8_t)(0x50u + (addr & 15u));
    }
    if (addr >= 0xF0000u && addr < 0x100000u && !pam_ram) {
        return (uint8_t)((addr & 0xFFu) ^ 0xC3u);
    }
    return Q35TestRamByte(addr);
}

uint32_t Q35ReadPhys(uint32_t addr, uint32_t size, bool smram_open, bool pam_ram) {
    uint32_t val = 0u;
    for (uint32_t k = 0; k < size && k < 4u; ++k) {
        val |= (uint32_t)Q35ReadPhysByte(addr + k, smram_open, pam_ram) << (8u * k);
    }
    return val;
}

void Q35WritePhys(Q35MemState *st, uint32_t addr, uint32_t size, uint32_t val, bool smram_open,
                  bool pam_ram, uint8_t ram_out[4]) {
    bool touched_9f = false;
    bool touched_100 = false;
    for (uint32_t k = 0; k < size && k < 4u; ++k) {
        const uint32_t b = addr + k;
        const bool screen = (b >= 0xA0000u && b < 0xC0000u && !smram_open);
        const bool rom = (b >= 0xF0000u && b < 0x100000u && !pam_ram);
        if (screen) {
            st->vga_writes++;
            ram_out[k] = Q35TestRamByte(b);
        } else if (rom) {
            ram_out[k] = Q35TestRamByte(b);
        } else {
            ram_out[k] = (uint8_t)((val >> (8u * k)) & 0xFFu);
            if ((b >> 12) == 0x9Fu) {
                touched_9f = true;
            } else if ((b >> 12) == 0x100u) {
                touched_100 = true;
            }
        }
    }
    if (touched_9f) {
        st->code_ver_9f++;
    }
    if (touched_100) {
        st->code_ver_100++;
    }
}

bool Q35JudgeBoundaryCrossings(uint32_t read_9ffff_closed, uint32_t read_9ffff_open,
                               uint32_t read_fffff_rom, uint32_t read_fffff_ram,
                               const Q35MemState *st, char *out, size_t out_size) {
    const uint32_t want_9f_closed =
        (uint32_t)Q35TestRamByte(0x9FFFFu) | ((uint32_t)0x50u << 8);
    const uint32_t want_9f_open =
        (uint32_t)Q35TestRamByte(0x9FFFFu) | ((uint32_t)Q35TestRamByte(0xA0000u) << 8);
    const uint32_t want_ff_rom =
        (uint32_t)(0xFFu ^ 0xC3u) | ((uint32_t)Q35TestRamByte(0x100000u) << 8);
    const uint32_t want_ff_ram =
        (uint32_t)Q35TestRamByte(0xFFFFFu) | ((uint32_t)Q35TestRamByte(0x100000u) << 8);
    if (read_9ffff_closed != want_9f_closed || read_9ffff_open != want_9f_open) {
        snprintf(out, out_size, "Q35 0x9FFFF cross read 0x%04X/0x%04X wrong", (unsigned)read_9ffff_closed,
                 (unsigned)read_9ffff_open);
        return false;
    }
    if (read_fffff_rom != want_ff_rom || read_fffff_ram != want_ff_ram) {
        snprintf(out, out_size, "Q35 0xFFFFF cross read 0x%04X/0x%04X wrong", (unsigned)read_fffff_rom,
                 (unsigned)read_fffff_ram);
        return false;
    }
    if (st->vga_writes != 1u || st->mmio_writes != 0u || st->code_ver_9f != 1u ||
        st->code_ver_100 != 1u) {
        snprintf(out, out_size, "Q35 write counters wrong (vga=%u mmio=%u ver=%u/%u)",
                 (unsigned)st->vga_writes, (unsigned)st->mmio_writes, (unsigned)st->code_ver_9f, (unsigned)st->code_ver_100);
        return false;
    }
    snprintf(out, out_size, "Q35 unaligned A0000/100000 boundary reads, writes and cache matched");
    return true;
}

// ---- Arcade Boards ----

uint32_t Cps1Mul16(uint16_t a, uint16_t b) {
    return (uint32_t)a * (uint32_t)b;
}

uint8_t Cps1JammaP1(uint16_t pad_bits) {
    // Active-low JAMMA P1: bit 4 (Up) -> bit 3, bit 0 (B1) -> bit 4
    uint8_t active = 0u;
    if ((pad_bits & 0x0010u) != 0u) {
        active |= 0x08u;
    }
    if ((pad_bits & 0x0001u) != 0u) {
        active |= 0x10u;
    }
    return (uint8_t)(~active);
}

uint32_t SegaS16PalToRgb888(uint16_t s16_pal) {
    // 15-bit sBGR555: R=bits 3:0 + bit 12 LSB, G=bits 7:4 + bit 13 LSB, B=bits 11:8 + bit 14 LSB
    const uint32_t r5 = ((s16_pal & 0x000Fu) << 1) | ((s16_pal >> 12) & 1u);
    const uint32_t g5 = (((s16_pal >> 4) & 0x000Fu) << 1) | ((s16_pal >> 13) & 1u);
    const uint32_t b5 = (((s16_pal >> 8) & 0x000Fu) << 1) | ((s16_pal >> 14) & 1u);
    const uint32_t r8 = (r5 * 255u) / 31u;
    const uint32_t g8 = (g5 * 255u) / 31u;
    const uint32_t b8 = (b5 * 255u) / 31u;
    return (r8 << 16) | (g8 << 8) | b8;
}

int32_t CaveValidateRomSize(size_t size, bool has_header, uint8_t tile_banks) {
    if (!has_header) {
        return (size <= 0x80000u) ? 0 : -1;
    }
    const size_t expected = 20u + (size_t)tile_banks * 0x10000u;
    return (size == expected) ? 0 : -1;
}

uint8_t Midway8080BarrelShift(uint8_t lo, uint8_t hi, uint8_t shift_amt) {
    const uint16_t word = (uint16_t)(((uint16_t)hi << 8) | (uint16_t)lo);
    return (uint8_t)((word >> (8u - (shift_amt & 7u))) & 0xFFu);
}

void Midway8080RotateCoord(uint32_t vram_x, uint32_t vram_y, uint32_t *scr_x, uint32_t *scr_y) {
    if (scr_x != NULL) {
        *scr_x = vram_y;
    }
    if (scr_y != NULL) {
        *scr_y = 255u - vram_x;
    }
}

uint8_t WilliamsSc2BlitPixel(uint8_t dst, uint8_t src, bool solid, bool keep_zero) {
    if (!keep_zero && src == 0u) {
        return dst;
    }
    return solid ? src : (uint8_t)(src & 0x0Fu);
}

uint32_t TaitoF2Rgb555To888(uint16_t pal) {
    const uint32_t r = ((pal >> 10) & 31u) * 255u / 31u;
    const uint32_t g = ((pal >> 5) & 31u) * 255u / 31u;
    const uint32_t b = (pal & 31u) * 255u / 31u;
    return (r << 16) | (g << 8) | b;
}

uint32_t GalaxianStarfieldStep(uint32_t lfsr17) {
    const uint32_t bit = (((lfsr17 >> 16) ^ (lfsr17 >> 4)) & 1u) ^ 1u;
    return ((lfsr17 << 1) | bit) & 0x1FFFFu;
}

uint16_t NamcoZ80TileVramOffset(uint32_t col, uint32_t row) {
    if (row < 2u) {
        return (uint16_t)(0x3C0u + (row * 32u) + (31u - col));
    }
    if (row >= 34u) {
        return (uint16_t)(((row - 34u) * 32u) + (31u - col));
    }
    return (uint16_t)(0x040u + ((31u - col) * 32u) + (row - 2u));
}

bool ArcadeJudgeBoards(uint32_t cps_prod, uint8_t cps_jamma, uint32_t s16_blue,
                       int32_t cave_reject, uint8_t midway_shifted, uint8_t williams_px, char *out,
                       size_t out_size) {
    if (cps_prod != 2000000u || cps_jamma != 0xE7u) {
        snprintf(out, out_size, "CPS-1 mul/JAMMA wrong (%u / 0x%02X)", (unsigned)cps_prod, (unsigned)cps_jamma);
        return false;
    }
    if (s16_blue != 0x0000FFu) {
        snprintf(out, out_size, "System 16B palette blue was 0x%06X", (unsigned)s16_blue);
        return false;
    }
    if (cave_reject != -1) {
        snprintf(out, out_size, "CAVE ROM bounds check failed to reject oversize image");
        return false;
    }
    if (midway_shifted != 0x3Cu || williams_px != 0x05u) {
        snprintf(out, out_size, "Midway/Williams hardware wrong (0x%02X / 0x%02X)", (unsigned)midway_shifted,
                 (unsigned)williams_px);
        return false;
    }
    snprintf(out, out_size, "CPS-1, System 16B, CAVE, Midway 8080 and Williams rules matched");
    return true;
}
