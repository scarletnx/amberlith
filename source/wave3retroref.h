// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Portable Wave-3 retro computer, Atari family, PC/Q35, and arcade board hardware/HLE judges
/// (Atari 2600/800/5200/7800/Jaguar, C64, Amiga, PC/Q35, CPS-1, Sega System 16B, CAVE 1st-Gen,
/// Midway 8080, Namco Z80, Galaxian-class, TKG4, Taito F2, Toaplan 1, Williams 6809). Pure C11.

// ---- Atari 2600 / 800 / 5200 / 7800 / Jaguar ----

typedef enum {
    A2600_DEV_TIA = 0,
    A2600_DEV_RAM = 1,
    A2600_DEV_RIOT = 2,
    A2600_DEV_CART = 3
} A2600Device;

A2600Device A2600DecodeAddr(uint16_t addr, uint16_t *offset_out);
uint8_t A2600WsyncDeltaCycles(uint32_t strobes);
uint8_t Atari800ModeFColor(uint8_t colpf2, uint8_t colpf1);
uint8_t Atari7800Maria160APixel(uint8_t byte_val, uint8_t pixel_idx);
uint32_t JaguarRgb16To888(uint16_t rgb16);
uint32_t JaguarCry16To888(uint16_t cry16);
uint32_t JaguarOlpCombine(uint16_t lo_word, uint16_t hi_word);
uint32_t JaguarOpDecrementHeight(uint32_t phrase0_lo);
bool AtariJudgeFamily(A2600Device stack_tia, uint8_t modef_fg, uint32_t jag_red, uint32_t jag_olp,
                      uint32_t jag_mut_h, char *out, size_t out_size);

// ---- C64 (6510 PLA / Color RAM / CIA1-2 / VIC-II / SID) ----

typedef enum {
    C64_MAP_RAM = 0,
    C64_MAP_BASIC = 1,
    C64_MAP_KERNAL = 2,
    C64_MAP_IO = 3,
    C64_MAP_CHARGEN = 4
} C64Region;

C64Region C64PlaReadRegion(uint8_t por, uint8_t ddr, uint16_t addr);
uint8_t C64ColorRamRead(uint8_t stored_nibble);
uint16_t C64Cia2VicBank(uint8_t pra);
uint32_t C64SidExpectedFrames(uint32_t periods);
bool C64JudgePlaAndDevices(C64Region r37_basic, C64Region r35_ram, C64Region r33_char,
                           C64Region r34_ram, uint8_t colram, uint16_t vic_bank1, char *out,
                           size_t out_size);

// ---- Amiga (Paula SET/CLR / Agnus Blitter / Copper / Denise) ----

uint16_t AmigaApplySetClr(uint16_t current, uint16_t write_val);
uint8_t AmigaPaulaIpl(uint16_t intena, uint16_t intreq);
uint16_t AmigaBlitterMinterm(uint8_t lf, uint16_t a, uint16_t b, uint16_t c);
uint32_t AmigaDeniseRgb444To888(uint16_t col12);
bool AmigaJudgeCustomChips(uint16_t dmacon, uint8_t ipl_vertb, uint16_t blit_cookie,
                           uint32_t denise_white, char *out, size_t out_size);

// ---- PC / Q35 (Unaligned Physical Memory Boundary Crossings) ----

typedef struct {
    uint32_t vga_writes;
    uint32_t mmio_writes;
    uint32_t code_ver_9f;
    uint32_t code_ver_100;
} Q35MemState;

uint8_t Q35TestRamByte(uint32_t addr);
uint8_t Q35ReadPhysByte(uint32_t addr, bool smram_open, bool pam_ram);
uint32_t Q35ReadPhys(uint32_t addr, uint32_t size, bool smram_open, bool pam_ram);
void Q35WritePhys(Q35MemState *st, uint32_t addr, uint32_t size, uint32_t val, bool smram_open,
                  bool pam_ram, uint8_t ram_out[4]);
bool Q35JudgeBoundaryCrossings(uint32_t read_9ffff_closed, uint32_t read_9ffff_open,
                               uint32_t read_fffff_rom, uint32_t read_fffff_ram,
                               const Q35MemState *st, char *out, size_t out_size);

// ---- Arcade Boards (CPS-1 / System 16B / CAVE / Midway 8080 / Williams / Taito F2 / etc.) ----

uint32_t Cps1Mul16(uint16_t a, uint16_t b);
uint8_t Cps1JammaP1(uint16_t pad_bits);
uint32_t SegaS16PalToRgb888(uint16_t s16_pal);
int32_t CaveValidateRomSize(size_t size, bool has_header, uint8_t tile_banks);
uint8_t Midway8080BarrelShift(uint8_t lo, uint8_t hi, uint8_t shift_amt);
void Midway8080RotateCoord(uint32_t vram_x, uint32_t vram_y, uint32_t *scr_x, uint32_t *scr_y);
uint8_t WilliamsSc2BlitPixel(uint8_t dst, uint8_t src, bool solid, bool keep_zero);
uint32_t TaitoF2Rgb555To888(uint16_t pal);
uint32_t GalaxianStarfieldStep(uint32_t lfsr17);
uint16_t NamcoZ80TileVramOffset(uint32_t col, uint32_t row);
bool ArcadeJudgeBoards(uint32_t cps_prod, uint8_t cps_jamma, uint32_t s16_blue,
                       int32_t cave_reject, uint8_t midway_shifted, uint8_t williams_px, char *out,
                       size_t out_size);

#ifdef __cplusplus
}
#endif
