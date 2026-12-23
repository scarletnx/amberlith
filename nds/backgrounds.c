// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The DS's background suite (docs/families/Graphics.md#ndsbg): engine A shows one background over
// the backdrop, the capture unit writes the screen into bank D (shot.h) and source/ndsbgref.c says
// what each dot must be. Each case's scene is what fills VRAM and the registers and what the model
// reads. Banks: B is engine A's background, D takes the capture, E holds the extended palettes.

#include "backgrounds.h"

#include <nds.h>
#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "ndsbgref.h"
#include "report.h"
#include "shot.h"

#define BGS_REG16(address) (*(volatile uint16_t *)(uintptr_t)(address))
#define BGS_REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))
#define BGS_VRAMCNT(bank) (*(volatile uint8_t *)(uintptr_t)(0x04000240u + (bank)))

#define BGS_BGCNT(bg) BGS_REG16(0x04000008u + (bg) * 2u)
#define BGS_HOFS(bg) BGS_REG16(0x04000010u + (bg) * 4u)
#define BGS_VOFS(bg) BGS_REG16(0x04000012u + (bg) * 4u)
// BG2's block, BG3's 16 bytes on: PA to PD, then the reference point
#define BGS_AFFINE(bg) (0x04000020u + ((bg) - 2u) * 0x10u)

// Engine A's background palette
#define BGS_PALETTE ((volatile uint16_t *)(uintptr_t)0x05000000u)
// Bank E where the processor sees it
#define BGS_BANK_E ((volatile uint16_t *)(uintptr_t)0x06880000u)

#define BANK_PICTURE 1u
#define BANK_EXT 4u
#define VRAM_CPU 0x80u
#define VRAM_ENGINE_A_BG 0x81u
#define VRAM_ENGINE_A_EXT 0x84u
#define PALETTE_COLOURS 256u

// The character and screen base most scenes use: 16 KiB and 2 KiB in
#define TILES_AT 1u
#define MAP_AT 1u
#define ONE 0x100

static const char *const SUITE = "ndsbg";

static struct {
    uint16_t palette[PALETTE_COLOURS];
} g_backgrounds;

/// Stores @p scene's VRAM and palettes and sets its registers; false when no V-Blank came.
static bool Prepare(const NdsBgScene *scene) {
    NdsShotMapToCpu(BANK_PICTURE);
    volatile uint16_t *const picture = NdsShotBank(BANK_PICTURE);
    for (uint32_t address = 0; address < NDSBG_VRAM_BYTES; address += 2u) {
        picture[address / 2u] = NdsBgHalf(scene, address);
    }
    BGS_VRAMCNT(BANK_PICTURE) = VRAM_ENGINE_A_BG;
    if (scene->ext_palettes) {
        BGS_VRAMCNT(BANK_EXT) = VRAM_CPU;
        for (uint32_t i = 0; i < NDSBG_EXT_COLOURS; ++i) {
            BGS_BANK_E[i] = NdsBgColour(PALETTE_COLOURS + i);
        }
        BGS_VRAMCNT(BANK_EXT) = VRAM_ENGINE_A_EXT;
    }
    if (!NdsShotWaitVblank()) {
        return false;
    }
    for (uint32_t i = 0; i < PALETTE_COLOURS; ++i) {
        BGS_PALETTE[i] = NdsBgColour(i);
    }
    if (scene->behind) {
        BGS_BGCNT(0u) = NdsBgBehindControl();
    }
    const uint32_t bg = scene->bg;
    BGS_BGCNT(bg) = NdsBgControl(scene);
    BGS_HOFS(bg) = (uint16_t)scene->hofs;
    BGS_VOFS(bg) = (uint16_t)scene->vofs;
    if (scene->kind != NDSBG_TEXT16 && scene->kind != NDSBG_TEXT256) {
        const uint32_t at = BGS_AFFINE(bg);
        BGS_REG16(at) = (uint16_t)scene->pa;
        BGS_REG16(at + 2u) = (uint16_t)scene->pb;
        BGS_REG16(at + 4u) = (uint16_t)scene->pc;
        BGS_REG16(at + 6u) = (uint16_t)scene->pd;
        BGS_REG32(at + 8u) = (uint32_t)scene->ref_x;
        BGS_REG32(at + 12u) = (uint32_t)scene->ref_y;
    }
    return true;
}

/// One case: its @p count scenes shown and judged one after another, the first wrong one said.
static void Case(const char *name, const NdsBgScene *scenes, uint32_t count) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    char said[224] = "nothing was captured";
    bool passed = true;
    for (uint32_t i = 0; passed && i < count; ++i) {
        const NdsBgScene *const scene = &scenes[i];
        const volatile uint16_t *bank = nullptr;
        if (Prepare(scene)) {
            bank = NdsShotScreen(NdsBgDisplayControl(scene));
        }
        BGS_VRAMCNT(BANK_EXT) = VRAM_CPU;
        char judged[160] = "no V-Blank or no end of the capture came";
        passed = bank != nullptr &&
                 NdsCaptureJudgePicture(bank, NdsBgExpected, scene, judged, sizeof(judged));
        snprintf(said, sizeof(said), "screen %lu of %lu: %s", (unsigned long)(i + 1u),
                 (unsigned long)count, judged);
    }
    CHECK_TRUE(SUITE, name, CHECK_EXACT, passed, "%s", said);
}

// ---- text backgrounds ----

#define TEXT(colours, ...) \
    { .kind = (colours), .char_block = TILES_AT, .screen_block = MAP_AT, __VA_ARGS__ }

static void Text(void) {
    static const NdsBgScene SIXTEEN = TEXT(NDSBG_TEXT16, .hofs = 0u);
    Case("a 16-colour text background shows each dot in the palette its map entry names, the low "
         "4 bits on the left",
         &SIXTEEN, 1u);
    static const NdsBgScene HOLES[] = {
        TEXT(NDSBG_TEXT16, .holes = true),
        TEXT(NDSBG_TEXT256, .holes = true),
    };
    Case("a dot of colour 0 is transparent and shows the backdrop, colour 0 of the palette",
         HOLES, 2u);
    static const NdsBgScene WHOLE = TEXT(NDSBG_TEXT256, .hofs = 0u);
    Case("a 256-colour text background takes each dot's byte from the one palette, not the "
         "entry's palette number",
         &WHOLE, 1u);
    static const NdsBgScene FLIPPED[] = {
        TEXT(NDSBG_TEXT16, .flips = true),
        TEXT(NDSBG_TEXT256, .flips = true),
    };
    Case("a map entry's bit 10 flips its tile left to right and bit 11 top to bottom", FLIPPED,
         2u);
    static const NdsBgScene BLOCKS[] = {
        TEXT(NDSBG_TEXT16, .size = 1u, .hofs = 100u),
        TEXT(NDSBG_TEXT16, .size = 2u, .vofs = 150u),
        TEXT(NDSBG_TEXT16, .size = 3u, .hofs = 130u, .vofs = 170u),
    };
    Case("a wider or taller text background's 2 KiB map blocks go on to the right, then below",
         BLOCKS, 3u);
    static const NdsBgScene WRAPS[] = {
        TEXT(NDSBG_TEXT16, .hofs = 201u, .vofs = 155u),
        TEXT(NDSBG_TEXT16, .size = 3u, .hofs = 403u, .vofs = 421u),
    };
    Case("a scrolled text background wraps round from its right and lower edges", WRAPS, 2u);
    // Character block 5 takes bit 4 of BGxCNT, screen block 29 is 58 KiB in; then DISPCNT's two
    static const NdsBgScene BASES[] = {
        { .kind = NDSBG_TEXT16, .char_block = 5u, .screen_block = 29u },
        TEXT(NDSBG_TEXT16, .char_64k = 1u),
        { .kind = NDSBG_TEXT16, .char_block = TILES_AT, .screen_block = 31u, .screen_64k = 1u },
    };
    Case("tiles start at BGxCNT's 16 KiB steps and the map at its 2 KiB steps, each plus DISPCNT's "
         "64 KiB steps",
         BASES, 3u);
}

// ---- affine backgrounds ----

#define AFFINE(...) \
    { .kind = NDSBG_AFFINE, .bg = 2u, .char_block = TILES_AT, .screen_block = MAP_AT, __VA_ARGS__ }

static void Affine(void) {
    static const NdsBgScene IDENTITY = AFFINE(.size = 1u, .pa = ONE, .pd = ONE);
    Case("an affine background with PA and PD 1 shows its 8-bit map's tiles dot for dot",
         &IDENTITY, 1u);
    static const NdsBgScene SCALED[] = {
        AFFINE(.size = 1u, .pa = ONE / 2, .pd = ONE / 2),
        AFFINE(.size = 2u, .pa = ONE * 2, .pd = ONE * 2),
    };
    Case("PA and PD of a half magnify by two, and of two show every other dot", SCALED, 2u);
    static const NdsBgScene TURNED = AFFINE(.size = 1u, .pb = -ONE, .pc = ONE, .ref_x = 200 * ONE);
    Case("PA to PD of 0, -1, 1 and 0 turn the background a quarter, PB and PD stepping each line",
         &TURNED, 1u);
    // From -2.5, -16.5
    static const NdsBgScene FRACTION =
        AFFINE(.size = 1u, .pa = ONE / 2, .pd = ONE / 2, .ref_x = -5 * ONE / 2,
               .ref_y = -33 * ONE / 2);
    Case("the reference point is signed, in 256ths of a dot, and its fraction carries into the "
         "steps",
         &FRACTION, 1u);
    static const NdsBgScene OUTSIDE =
        AFFINE(.pa = ONE, .pd = ONE, .ref_x = -64 * ONE, .ref_y = -32 * ONE);
    Case("outside its area an affine background with bit 13 clear is transparent", &OUTSIDE, 1u);
    static const NdsBgScene ROUND =
        AFFINE(.pa = ONE, .pd = ONE, .ref_x = -64 * ONE, .ref_y = -32 * ONE, .bit13 = true);
    Case("outside its area an affine background with bit 13 set wraps round", &ROUND, 1u);
    // Its map is 16 KiB, past the tiles at 32 KiB; by sixes the screen reaches both far edges
    static const NdsBgScene LARGEST = { .kind = NDSBG_AFFINE, .bg = 2u, .size = 3u,
                                        .char_block = TILES_AT, .screen_block = 16u,
                                        .pa = 6 * ONE, .pd = 6 * ONE };
    Case("an affine background of size 3 is 1024x1024 dots, 128 tiles a line of its map", &LARGEST,
         1u);
    // Colour 0 of the one palette is the backdrop's, so only a layer behind tells the two apart
    static const NdsBgScene HOLES =
        AFFINE(.size = 1u, .holes = true, .behind = true, .pa = ONE, .pd = ONE);
    Case("a dot of colour 0 in an affine background is transparent and shows the background behind",
         &HOLES, 1u);
    // A quarter turn the other way: no scene gives BG2 these registers
    static const NdsBgScene THIRD = { .kind = NDSBG_AFFINE, .bg = 3u, .size = 1u,
                                      .char_block = TILES_AT, .screen_block = MAP_AT, .pb = ONE,
                                      .pc = -ONE, .ref_y = 200 * ONE };
    Case("BG3 shows an affine background in mode 2, placed by its own affine registers", &THIRD,
         1u);
}

// ---- extended backgrounds ----

static void Extended(void) {
    // Turned a quarter, so that it takes both the affine registers and many of the map's entries
    static const NdsBgScene MAP16 = {
        .kind = NDSBG_MAP16, .bg = 3u, .size = 1u, .char_block = TILES_AT, .screen_block = MAP_AT,
        .flips = true, .pb = -ONE, .pc = ONE, .ref_x = 200 * ONE
    };
    Case("an extended background's 16-bit map gives tile numbers past 255 and flips, placed by "
         "the affine registers",
         &MAP16, 1u);
    // DISPCNT's screen base set, which a bitmap does not use
    static const NdsBgScene BITMAP = {
        .kind = NDSBG_BITMAP, .bg = 3u, .size = 1u, .screen_block = 1u, .screen_64k = 1u,
        .pa = ONE, .pd = ONE
    };
    Case("an extended 256-colour bitmap starts at its screen base in 16 KiB steps, DISPCNT's not "
         "added",
         &BITMAP, 1u);
    static const NdsBgScene DIRECT = {
        .kind = NDSBG_DIRECT, .bg = 3u, .size = 1u, .pa = ONE, .pd = ONE
    };
    Case("a direct-colour bitmap shows a dot with bit 15 set and is transparent where it is clear",
         &DIRECT, 1u);
}

/// The extended backgrounds' area: its overflow bit and its sizes.
static void ExtendedAreas(void) {
#define AROUND(...) .pa = ONE, .pd = ONE, .ref_x = -64 * ONE, .ref_y = -32 * ONE, __VA_ARGS__
    static const NdsBgScene BITMAPS_END[] = {
        { .kind = NDSBG_BITMAP, .bg = 3u, .screen_block = 1u, AROUND(.bit13 = false) },
        { .kind = NDSBG_DIRECT, .bg = 3u, .screen_block = 1u, AROUND(.bit13 = false) },
    };
    Case("outside its area an extended bitmap with bit 13 clear is transparent", BITMAPS_END, 2u);
    static const NdsBgScene BITMAPS_WRAP[] = {
        { .kind = NDSBG_BITMAP, .bg = 3u, .screen_block = 1u, AROUND(.bit13 = true) },
        { .kind = NDSBG_DIRECT, .bg = 3u, .screen_block = 1u, AROUND(.bit13 = true) },
    };
    Case("outside its area an extended bitmap with bit 13 set wraps round", BITMAPS_WRAP, 2u);
    static const NdsBgScene MAP_ENDS = { .kind = NDSBG_MAP16, .bg = 3u, .char_block = TILES_AT,
                                         .screen_block = MAP_AT, AROUND(.bit13 = false) };
    Case("outside its area an extended background's 16-bit map with bit 13 clear is transparent",
         &MAP_ENDS, 1u);
    static const NdsBgScene MAP_WRAPS = { .kind = NDSBG_MAP16, .bg = 3u, .char_block = TILES_AT,
                                          .screen_block = MAP_AT, AROUND(.bit13 = true) };
    Case("outside its area an extended background's 16-bit map with bit 13 set wraps round",
         &MAP_WRAPS, 1u);
#undef AROUND
    // Each reaches the right and the lower edge. 512x256 in 256 colours fills bank B's 128 KiB;
    // 512x512 (256 KiB), and in direct colour 512x256 (256 KiB) and 512x512 (512 KiB), do not fit
    static const NdsBgScene BITMAPS[] = {
        { .kind = NDSBG_BITMAP, .bg = 3u, .screen_block = 2u, .pa = ONE, .pd = ONE },
        { .kind = NDSBG_DIRECT, .bg = 3u, .screen_block = 2u, .pa = ONE, .pd = ONE },
        { .kind = NDSBG_BITMAP, .bg = 3u, .size = 2u, .pa = 3 * ONE, .pd = 2 * ONE },
    };
    Case("an extended bitmap is 128x128 dots at size 0 and 512x256 at size 2", BITMAPS, 3u);
    // The largest map is 32 KiB, with the tiles after it
    static const NdsBgScene MAPS[] = {
        { .kind = NDSBG_MAP16, .bg = 3u, .char_block = TILES_AT, .screen_block = MAP_AT, .pa = ONE,
          .pd = ONE },
        { .kind = NDSBG_MAP16, .bg = 3u, .size = 2u, .char_block = TILES_AT,
          .screen_block = MAP_AT, .pa = 3 * ONE, .pd = 3 * ONE },
        { .kind = NDSBG_MAP16, .bg = 3u, .size = 3u, .char_block = 2u, .pa = 6 * ONE,
          .pd = 6 * ONE },
    };
    Case("an extended background's 16-bit map covers 128x128 dots at size 0, 512x512 at size 2 and "
         "1024x1024 at size 3",
         MAPS, 3u);
    // By halves from 40, 20: no scene gives BG3 these registers
#define SECOND(...) \
    { .bg = 2u, .size = 1u, .pa = ONE / 2, .pd = ONE / 2, .ref_x = 40 * ONE, .ref_y = 20 * ONE, \
      __VA_ARGS__ }
    static const NdsBgScene SECONDS[] = {
        SECOND(.kind = NDSBG_MAP16, .char_block = TILES_AT, .screen_block = MAP_AT, .flips = true),
        SECOND(.kind = NDSBG_BITMAP, .screen_block = 1u),
        SECOND(.kind = NDSBG_DIRECT),
    };
#undef SECOND
    Case("BG2 shows each kind of extended background in mode 5, placed by its own affine registers",
         SECONDS, 3u);
}

// ---- extended palettes ----

static void Palettes(void) {
    static const NdsBgScene NUMBERED[] = {
        TEXT(NDSBG_TEXT256, .bg = 1u, .holes = true, .ext_palettes = true),
        { .kind = NDSBG_MAP16, .bg = 3u, .size = 1u, .char_block = TILES_AT,
          .screen_block = MAP_AT, .holes = true, .ext_palettes = true, .pa = ONE, .pd = ONE },
    };
    Case("with extended palettes a 16-bit map's palette number picks one of 16 palettes of 256 "
         "in the background's slot",
         NUMBERED, 2u);
    static const NdsBgScene MOVED[] = {
        TEXT(NDSBG_TEXT256, .bg = 0u, .ext_palettes = true, .bit13 = true),
        TEXT(NDSBG_TEXT256, .bg = 1u, .ext_palettes = true, .bit13 = true),
    };
    Case("BG0CNT's and BG1CNT's bit 13 take the extended palette from slot 2 and slot 3", MOVED,
         2u);
}

void RunNdsBackgrounds(void) {
    NdsShotOpen();
    for (uint32_t i = 0; i < PALETTE_COLOURS; ++i) {
        g_backgrounds.palette[i] = BGS_PALETTE[i];
    }
    Text();
    Affine();
    Extended();
    ExtendedAreas();
    Palettes();
    if (NdsShotWaitVblank()) {
        for (uint32_t i = 0; i < PALETTE_COLOURS; ++i) {
            BGS_PALETTE[i] = g_backgrounds.palette[i];
        }
    }
    BGS_VRAMCNT(BANK_EXT) = VRAM_CPU;
    NdsShotClose();
}
