// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ndsbgref.h"

/// A dot the background does not cover: the backdrop shows.
#define TRANSPARENT (-1)

// The background behind: a 16-colour text one whose map names tile 0 alone, every dot colour 1
#define BEHIND_COLOUR 1u
#define BEHIND_CHAR_BLOCK 2u
#define BEHIND_SCREEN_BLOCK 24u
#define BEHIND_TILE (BEHIND_CHAR_BLOCK * 0x4000u)
#define BEHIND_MAP (BEHIND_SCREEN_BLOCK * 0x800u)

uint16_t NdsBgColour(uint32_t n) {
    return (uint16_t)((n * 0x1D35u + 0x0421u) & 0x7FFFu);
}

// ---- GBATEK's sizes and bases ----

static bool IsText(const NdsBgScene *scene) {
    return scene->kind == NDSBG_TEXT16 || scene->kind == NDSBG_TEXT256;
}

static bool IsBitmap(const NdsBgScene *scene) {
    return scene->kind == NDSBG_BITMAP || scene->kind == NDSBG_DIRECT;
}

/// The background's dots across and down, by its kind and screen size.
static void Size(const NdsBgScene *scene, uint32_t *width, uint32_t *height) {
    const uint32_t size = scene->size & 3u;
    if (IsText(scene)) {
        *width = (size & 1u) != 0u ? 512u : 256u;
        *height = (size & 2u) != 0u ? 512u : 256u;
    } else if (IsBitmap(scene)) {
        static const uint32_t WIDTHS[] = { 128u, 256u, 512u, 512u };
        static const uint32_t HEIGHTS[] = { 128u, 256u, 256u, 512u };
        *width = WIDTHS[size];
        *height = HEIGHTS[size];
    } else {
        *width = 128u << size;
        *height = 128u << size;
    }
}

/// Where the map starts, or a bitmap: a bitmap's screen base is in 16 KiB steps, without DISPCNT's.
static uint32_t ScreenBase(const NdsBgScene *scene) {
    if (IsBitmap(scene)) {
        return scene->screen_block * 0x4000u;
    }
    return scene->screen_block * 0x800u + scene->screen_64k * 0x10000u;
}

static uint32_t CharBase(const NdsBgScene *scene) {
    return scene->char_block * 0x4000u + scene->char_64k * 0x10000u;
}

static uint32_t ScreenBytes(const NdsBgScene *scene) {
    uint32_t width;
    uint32_t height;
    Size(scene, &width, &height);
    switch (scene->kind) {
    case NDSBG_AFFINE:
        return width / 8u * (height / 8u);
    case NDSBG_BITMAP:
        return width * height;
    case NDSBG_DIRECT:
        return width * height * 2u;
    default:
        // Two bytes an entry
        return width / 8u * (height / 8u) * 2u;
    }
}

static uint32_t TileBytes(const NdsBgScene *scene) {
    switch (scene->kind) {
    case NDSBG_TEXT16:
        return 1024u * 32u;
    case NDSBG_TEXT256:
    case NDSBG_MAP16:
        return 1024u * 64u;
    case NDSBG_AFFINE:
        return 256u * 64u;
    default:
        return 0u;
    }
}

// ---- what the suite stores ----

/// Colour number of the dot at @p column, @p row of tile @p tile: neighbours in a row differ, the
/// rows differ, and the tile's number shows in it.
static uint32_t TileDot(const NdsBgScene *scene, uint32_t tile, uint32_t column, uint32_t row) {
    const uint32_t odd = (row & 1u) != 0u ? 1u : 0u;
    if (scene->kind == NDSBG_TEXT16) {
        const uint32_t v = column + 4u * row + 7u * tile + odd * (tile >> 4) +
                           ((row & 2u) != 0u ? tile >> 8 : 0u);
        return scene->holes ? v & 15u : 1u + v % 15u;
    }
    const uint32_t v = column + 8u * row + 5u * tile + odd * (tile >> 8);
    return scene->holes ? v & 255u : 1u + v % 255u;
}

/// The 16-bit map entry at tile @p column, @p row of 2 KiB block @p block: tile number, flips and a
/// palette number.
static uint16_t MapEntry(const NdsBgScene *scene, uint32_t column, uint32_t row, uint32_t block) {
    const uint32_t tile = (3u + column + 33u * row + 257u * block) & 0x3FFu;
    const uint32_t flips = scene->flips ? (column + row) & 3u : 0u;
    const uint32_t palette = (column + 3u * row) & 15u;
    return (uint16_t)(tile | (flips << 10) | (palette << 12));
}

/// The tile number at @p column, @p row of an affine background's 8-bit map.
static uint32_t AffineEntry(uint32_t column, uint32_t row) {
    return (3u + column + 17u * row) & 255u;
}

/// Byte @p offset of a 256-colour bitmap of @p width dots a line; a line's dots past 255 do
/// not repeat its first 256.
static uint32_t BitmapDot(uint32_t offset, uint32_t width) {
    const uint32_t x = offset % width;
    return (x + 37u * (x / 256u) + 11u * (offset / width)) & 255u;
}

/// Halfword @p index of a direct-colour bitmap: bit 15 clear on every seventh dot or so.
static uint16_t DirectDot(uint32_t index, uint32_t width) {
    const uint32_t x = index % width;
    const uint32_t y = index / width;
    const uint32_t colour = (index * 0x6255u + 0x3619u) & 0x7FFFu;
    return (uint16_t)(colour | ((x + 3u * y) % 7u == 0u ? 0u : 0x8000u));
}

static uint16_t ScreenHalf(const NdsBgScene *scene, uint32_t offset) {
    uint32_t width;
    uint32_t height;
    Size(scene, &width, &height);
    const uint32_t columns = width / 8u;
    switch (scene->kind) {
    case NDSBG_TEXT16:
    case NDSBG_TEXT256: {
        // Blocks of 32 by 32 entries
        const uint32_t entry = offset % 0x800u / 2u;
        return MapEntry(scene, entry % 32u, entry / 32u, offset / 0x800u);
    }
    case NDSBG_MAP16:
        return MapEntry(scene, offset / 2u % columns, offset / 2u / columns, 0u);
    case NDSBG_AFFINE: {
        const uint32_t left = AffineEntry(offset % columns, offset / columns);
        const uint32_t right = AffineEntry((offset + 1u) % columns, (offset + 1u) / columns);
        return (uint16_t)(left | (right << 8));
    }
    case NDSBG_BITMAP:
        return (uint16_t)(BitmapDot(offset, width) | (BitmapDot(offset + 1u, width) << 8));
    default:
        return DirectDot(offset / 2u, width);
    }
}

static uint16_t TileHalf(const NdsBgScene *scene, uint32_t offset) {
    if (scene->kind == NDSBG_TEXT16) {
        // 32 bytes a tile, 4 a row, the left dot in the low 4 bits
        const uint32_t tile = offset / 32u;
        const uint32_t row = offset % 32u / 4u;
        const uint32_t column = offset % 4u * 2u;
        uint32_t half = 0;
        for (uint32_t i = 0; i < 4u; ++i) {
            half |= TileDot(scene, tile, column + i, row) << (4u * i);
        }
        return (uint16_t)half;
    }
    const uint32_t tile = offset / 64u;
    const uint32_t row = offset % 64u / 8u;
    const uint32_t column = offset % 8u;
    return (uint16_t)(TileDot(scene, tile, column, row) |
                      (TileDot(scene, tile, column + 1u, row) << 8));
}

uint16_t NdsBgHalf(const NdsBgScene *scene, uint32_t address) {
    if (scene->behind) {
        if (address >= BEHIND_MAP && address - BEHIND_MAP < 0x800u) {
            return 0u;
        }
        if (address >= BEHIND_TILE && address - BEHIND_TILE < 32u) {
            return (uint16_t)(BEHIND_COLOUR * 0x1111u);
        }
    }
    const uint32_t screen = ScreenBase(scene);
    if (address >= screen && address - screen < ScreenBytes(scene)) {
        return ScreenHalf(scene, address - screen);
    }
    const uint32_t tiles = CharBase(scene);
    if (address >= tiles && address - tiles < TileBytes(scene)) {
        return TileHalf(scene, address - tiles);
    }
    return (uint16_t)(address * 0x4F1Du + 0x1234u);
}

// ---- the registers ----

uint32_t NdsBgDisplayControl(const NdsBgScene *scene) {
    // Text in mode 0; BG2 and BG3 are both affine in mode 2 and both extended in mode 5; BG0 is
    // text in each
    const uint32_t mode = IsText(scene) ? 0u : scene->kind == NDSBG_AFFINE ? 2u : 5u;
    // Display mode 1, the graphics
    return mode | (1u << (8u + scene->bg)) | ((scene->behind ? 1u : 0u) << 8) | (1u << 16) |
           (scene->char_64k << 24) | (scene->screen_64k << 27) |
           ((scene->ext_palettes ? 1u : 0u) << 30);
}

uint16_t NdsBgControl(const NdsBgScene *scene) {
    uint32_t control = (scene->char_block << 2) | (scene->screen_block << 8) |
                       ((scene->bit13 ? 1u : 0u) << 13) | (scene->size << 14);
    // Bit 7: 256 colours in a text background, a bitmap in an extended one; bit 2 then direct
    // colour
    if (scene->kind == NDSBG_TEXT256 || IsBitmap(scene)) {
        control |= 1u << 7;
    }
    if (scene->kind == NDSBG_DIRECT) {
        control |= 1u << 2;
    }
    return (uint16_t)control;
}

uint16_t NdsBgBehindControl(void) {
    // Priority 1, below the scene's background at 0: on a tie BG0 would lie on top
    return (uint16_t)(1u | (BEHIND_CHAR_BLOCK << 2) | (BEHIND_SCREEN_BLOCK << 8));
}

// ---- what the screen shows ----

static uint32_t Byte(const NdsBgScene *scene, uint32_t address) {
    const uint32_t half = NdsBgHalf(scene, address & ~1u);
    return (address & 1u) != 0u ? half >> 8 : half & 255u;
}

/// The colour of dot @p column, @p row of the tile a 16-bit map entry names.
static int32_t EntryDot(const NdsBgScene *scene, uint16_t entry, uint32_t column, uint32_t row) {
    const uint32_t tile = entry & 0x3FFu;
    const uint32_t palette = entry >> 12;
    if ((entry & (1u << 10)) != 0u) {
        column = 7u - column;
    }
    if ((entry & (1u << 11)) != 0u) {
        row = 7u - row;
    }
    if (scene->kind == NDSBG_TEXT16) {
        const uint32_t both = Byte(scene, CharBase(scene) + tile * 32u + row * 4u + column / 2u);
        const uint32_t number = (column & 1u) != 0u ? both >> 4 : both & 15u;
        return number == 0u ? TRANSPARENT : NdsBgColour(palette * 16u + number);
    }
    const uint32_t number = Byte(scene, CharBase(scene) + tile * 64u + row * 8u + column);
    if (number == 0u) {
        return TRANSPARENT;
    }
    if (!scene->ext_palettes) {
        // The one palette of 256, the entry's palette number not used
        return NdsBgColour(number);
    }
    // Slot n for BGn, but BG0 and BG1 take slot 2 and 3 by BGxCNT's bit 13
    const uint32_t slot = scene->bg < 2u && scene->bit13 ? scene->bg + 2u : scene->bg;
    return NdsBgColour(256u + slot * 4096u + palette * 256u + number);
}

/// A text background: scrolled, and always wrapping round.
static int32_t TextDot(const NdsBgScene *scene, uint32_t x, uint32_t y) {
    uint32_t width;
    uint32_t height;
    Size(scene, &width, &height);
    const uint32_t across = (x + scene->hofs) % width;
    const uint32_t down = (y + scene->vofs) % height;
    // SC0 upper left, then SC1 to the right, or below when there is no right; SC2, SC3 below
    const uint32_t block = across / 256u + down / 256u * (width / 256u);
    const uint32_t address = ScreenBase(scene) + block * 0x800u +
                             (down % 256u / 8u * 32u + across % 256u / 8u) * 2u;
    const uint16_t entry = NdsBgHalf(scene, address);
    return EntryDot(scene, entry, across % 8u, down % 8u);
}

/// The whole dots of a value in 256ths, downwards also for a negative one.
static int32_t Whole(int32_t value) {
    return value >= 0 ? value / 256 : -((255 - value) / 256);
}

/// An affine or extended background: PA and PC step along a line, PB and PD down the lines.
static int32_t AffineDot(const NdsBgScene *scene, uint32_t x, uint32_t y) {
    uint32_t width;
    uint32_t height;
    Size(scene, &width, &height);
    int32_t across = Whole(scene->ref_x + scene->pa * (int32_t)x + scene->pb * (int32_t)y);
    int32_t down = Whole(scene->ref_y + scene->pc * (int32_t)x + scene->pd * (int32_t)y);
    const bool outside =
        across < 0 || down < 0 || across >= (int32_t)width || down >= (int32_t)height;
    if (outside && !scene->bit13) {
        return TRANSPARENT;
    }
    // Every size is a power of two, so the unsigned remainder wraps a negative place too
    const uint32_t u = (uint32_t)across % width;
    const uint32_t v = (uint32_t)down % height;
    const uint32_t base = ScreenBase(scene);
    if (scene->kind == NDSBG_AFFINE) {
        const uint32_t tile = Byte(scene, base + v / 8u * (width / 8u) + u / 8u);
        const uint32_t number = Byte(scene, CharBase(scene) + tile * 64u + v % 8u * 8u + u % 8u);
        return number == 0u ? TRANSPARENT : NdsBgColour(number);
    }
    if (scene->kind == NDSBG_MAP16) {
        const uint16_t entry = NdsBgHalf(scene, base + (v / 8u * (width / 8u) + u / 8u) * 2u);
        return EntryDot(scene, entry, u % 8u, v % 8u);
    }
    if (scene->kind == NDSBG_BITMAP) {
        const uint32_t number = Byte(scene, base + v * width + u);
        return number == 0u ? TRANSPARENT : NdsBgColour(number);
    }
    const uint16_t dot = NdsBgHalf(scene, base + (v * width + u) * 2u);
    return (dot & 0x8000u) == 0u ? TRANSPARENT : dot & 0x7FFF;
}

uint16_t NdsBgExpected(const void *context, uint32_t x, uint32_t y) {
    const NdsBgScene *const scene = context;
    const int32_t dot = IsText(scene) ? TextDot(scene, x, y) : AffineDot(scene, x, y);
    if (dot == TRANSPARENT) {
        return NdsBgColour(scene->behind ? BEHIND_COLOUR : 0u);
    }
    return (uint16_t)dot;
}
