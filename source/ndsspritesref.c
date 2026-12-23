// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stddef.h>

#include "ndsspritesref.h"

// OAM attribute 0: Y, rotation/scaling, double size or disable, mode, mosaic, 256 colours, shape
#define AFFINE 0x0100u
#define DOUBLE 0x0200u
#define DISABLE 0x0200u
#define BITMAP 0x0C00u
#define MOSAIC 0x1000u
#define COLOURS256 0x2000u
#define SQUARE 0x0000u
#define WIDE 0x4000u
#define TALL 0x8000u
// Attribute 1: X, the group (bits 9 to 13) or the flips (bits 12 and 13), size (bits 14 and 15)
#define GROUP(g) ((g) << 9)
#define HFLIP 0x1000u
#define VFLIP 0x2000u
#define SIZE(s) ((s) << 14)
// Attribute 2: tile, priority, palette number (a bitmap sprite's alpha)
#define ATTR2(tile, priority, palette) \
    (uint16_t)((tile) | ((priority) << 10) | ((uint32_t)(palette) << 12))
#define OBJ(a0, a1, a2) { (uint16_t)(a0), (uint16_t)(a1), a2 }

// DISPCNT's sprite mapping bits
#define TILE_1D (1u << 4)
#define TILE_BOUNDARY(n) ((uint32_t)(n) << 20)
#define BITMAP_256_WIDE (1u << 5)
#define BITMAP_1D (1u << 6)
#define BITMAP_1D_256 (1u << 22)

// MOSAIC: sprite blocks 4 dots wide, 8 high; the backgrounds' fields differ and do nothing here
#define MOSAIC_4_BY_8 0x7321u

const NdsSpritesCase NDSSPRITES_CASES[] = {
    { "each of the twelve shapes and sizes shows a sprite of its own width and height", 1u, { {
        .count = 12u,
        .obj = {
            // 8x8, 16x16, 32x32, 64x64
            OBJ(SQUARE | 0, SIZE(0) | 0, ATTR2(0, 0, 1)),
            OBJ(SQUARE | 0, SIZE(1) | 16, ATTR2(33, 0, 1)),
            OBJ(SQUARE | 0, SIZE(2) | 40, ATTR2(66, 0, 1)),
            OBJ(SQUARE | 0, SIZE(3) | 80, ATTR2(99, 0, 1)),
            // 16x8, 32x8, 32x16, 64x32
            OBJ(WIDE | 72, SIZE(0) | 0, ATTR2(132, 0, 1)),
            OBJ(WIDE | 72, SIZE(1) | 24, ATTR2(165, 0, 1)),
            OBJ(WIDE | 72, SIZE(2) | 64, ATTR2(198, 0, 1)),
            OBJ(WIDE | 72, SIZE(3) | 104, ATTR2(231, 0, 1)),
            // 8x16, 8x32, 16x32, 32x64
            OBJ(TALL | 112, SIZE(0) | 0, ATTR2(264, 0, 1)),
            OBJ(TALL | 112, SIZE(1) | 16, ATTR2(297, 0, 1)),
            OBJ(TALL | 112, SIZE(2) | 32, ATTR2(330, 0, 1)),
            OBJ(TALL | 112, SIZE(3) | 56, ATTR2(363, 0, 1)),
        },
    } } },
    { "a 16-colour sprite takes its colours from the 16 its palette number names", 1u, { {
        .count = 3u,
        .obj = {
            OBJ(40, SIZE(2) | 16, ATTR2(4, 0, 0)),
            OBJ(40, SIZE(2) | 80, ATTR2(4, 0, 5)),
            OBJ(40, SIZE(2) | 144, ATTR2(4, 0, 15)),
        },
    } } },
    { "a 256-colour sprite takes its colours from all 256, whatever its palette number", 1u, { {
        .content = NDSSPRITES_TILES256,
        .count = 3u,
        .obj = {
            OBJ(COLOURS256 | 16, SIZE(3) | 16, ATTR2(0, 0, 0)),
            OBJ(COLOURS256 | 40, SIZE(2) | 100, ATTR2(10, 0, 7)),
            OBJ(COLOURS256 | 80, SIZE(1) | 150, ATTR2(64, 0, 15)),
        },
    } } },
    { "colour 0 of a sprite is transparent: the sprite behind or the backdrop shows", 2u, { {
        .count = 2u,
        .obj = {
            OBJ(40, SIZE(2) | 40, ATTR2(4, 0, 2)),
            OBJ(48, SIZE(2) | 52, ATTR2(72, 0, 3)),
        },
    }, {
        .content = NDSSPRITES_TILES256,
        .count = 2u,
        .obj = {
            OBJ(COLOURS256 | 40, SIZE(2) | 40, ATTR2(4, 0, 0)),
            OBJ(COLOURS256 | 48, SIZE(2) | 52, ATTR2(72, 0, 0)),
        },
    } } },
    { "the flip bits mirror a whole sprite, left to right, top to bottom or both", 1u, { {
        .count = 4u,
        .obj = {
            OBJ(TALL | 48, SIZE(2) | 16, ATTR2(5, 0, 1)),
            OBJ(TALL | 48, SIZE(2) | HFLIP | 64, ATTR2(5, 0, 1)),
            OBJ(TALL | 48, SIZE(2) | VFLIP | 112, ATTR2(5, 0, 1)),
            OBJ(TALL | 48, SIZE(2) | HFLIP | VFLIP | 160, ATTR2(5, 0, 1)),
        },
    } } },
    { "X wraps at 512 and Y at 256, so a sprite can be partly off the left or the top edge", 1u, { {
        .count = 4u,
        .obj = {
            // X 496 is 16 dots left of the screen, Y 240 is 16 lines above it
            OBJ(40, SIZE(2) | 496, ATTR2(4, 0, 1)),
            OBJ(40, SIZE(2) | 240, ATTR2(4, 0, 2)),
            OBJ(240, SIZE(2) | 100, ATTR2(4, 0, 3)),
            OBJ(232, SIZE(3) | 480, ATTR2(8, 0, 4)),
        },
    } } },
    { "a 128-line sprite area at Y 160 shows both at the screen's bottom and at its top", 1u, { {
        .count = 1u,
        .obj = { OBJ(AFFINE | DOUBLE | 160, SIZE(3) | GROUP(3) | 64, ATTR2(8, 0, 1)) },
        .matrix = { { .group = 3u, .p = { 0x80, 0, 0, 0x80 } } },
    } } },
    { "in 2D mapping each row of a sprite's tiles is 32 tile numbers after the one above", 2u, { {
        .count = 2u,
        .obj = {
            OBJ(32, SIZE(2) | 32, ATTR2(4, 0, 1)),
            OBJ(32, SIZE(3) | 96, ATTR2(136, 0, 1)),
        },
    }, {
        .content = NDSSPRITES_TILES256,
        .count = 2u,
        .obj = {
            OBJ(COLOURS256 | 32, SIZE(2) | 32, ATTR2(4, 0, 0)),
            OBJ(COLOURS256 | 32, SIZE(3) | 96, ATTR2(136, 0, 0)),
        },
    } } },
    { "in 1D mapping tiles follow each other from the tile number times 32, 64, 128 or 256 bytes",
      4u, { {
        .mapping = TILE_1D | TILE_BOUNDARY(0),
        .count = 2u,
        .obj = {
            OBJ(32, SIZE(2) | 32, ATTR2(3, 0, 1)),
            OBJ(32, SIZE(3) | 96, ATTR2(65, 0, 1)),
        },
    }, {
        .mapping = TILE_1D | TILE_BOUNDARY(1),
        .count = 2u,
        .obj = {
            OBJ(32, SIZE(2) | 32, ATTR2(3, 0, 1)),
            OBJ(32, SIZE(3) | 96, ATTR2(65, 0, 1)),
        },
    }, {
        .mapping = TILE_1D | TILE_BOUNDARY(2),
        .count = 2u,
        .obj = {
            OBJ(32, SIZE(2) | 32, ATTR2(3, 0, 1)),
            OBJ(32, SIZE(3) | 96, ATTR2(65, 0, 1)),
        },
    }, {
        .mapping = TILE_1D | TILE_BOUNDARY(3),
        .count = 2u,
        .obj = {
            OBJ(32, SIZE(2) | 32, ATTR2(3, 0, 1)),
            OBJ(32, SIZE(3) | 96, ATTR2(65, 0, 1)),
        },
    } } },
    { "where sprites of one priority overlap the lower OAM number is in front", 1u, { {
        .count = 3u,
        .obj = {
            OBJ(40, SIZE(2) | 60, ATTR2(4, 2, 1)),
            OBJ(56, SIZE(2) | 76, ATTR2(4, 2, 2)),
            OBJ(72, SIZE(2) | 92, ATTR2(4, 2, 3)),
        },
    } } },
    { "a sprite of a lower priority number is in front, whatever the OAM numbers", 1u, { {
        .count = 4u,
        .obj = {
            OBJ(40, SIZE(2) | 60, ATTR2(4, 3, 1)),
            OBJ(56, SIZE(2) | 76, ATTR2(4, 1, 2)),
            OBJ(72, SIZE(2) | 92, ATTR2(4, 2, 3)),
            OBJ(56, SIZE(2) | 100, ATTR2(4, 0, 4)),
        },
    } } },
    { "a sprite with its disable bit set and no rotation is not displayed", 1u, { {
        .count = 3u,
        .obj = {
            OBJ(DISABLE | 40, SIZE(2) | 60, ATTR2(4, 0, 1)),
            OBJ(48, SIZE(2) | 68, ATTR2(4, 0, 2)),
            OBJ(DISABLE | 40, SIZE(2) | 150, ATTR2(4, 0, 3)),
        },
    } } },
    { "a rotation/scaling sprite with the identity matrix shows its tiles as they are", 1u, { {
        .count = 2u,
        .obj = {
            OBJ(AFFINE | 40, SIZE(2) | GROUP(1) | 40, ATTR2(4, 0, 1)),
            OBJ(AFFINE | TALL | 40, SIZE(2) | GROUP(1) | 100, ATTR2(5, 0, 2)),
        },
        .matrix = { { .group = 1u, .p = { 0x100, 0, 0, 0x100 } } },
    } } },
    { "a matrix of one half doubles a sprite and one of 2 halves it, about its centre", 1u, { {
        .count = 2u,
        .obj = {
            OBJ(AFFINE | 40, SIZE(2) | GROUP(5) | 40, ATTR2(4, 0, 1)),
            OBJ(AFFINE | 40, SIZE(3) | GROUP(31) | 120, ATTR2(136, 0, 2)),
        },
        .matrix = {
            { .group = 5u, .p = { 0x80, 0, 0, 0x80 } },
            { .group = 31u, .p = { 0x200, 0, 0, 0x200 } },
        },
    } } },
    { "a quarter-turn matrix turns a sprite about its centre, what leaves its area unseen", 1u, { {
        .count = 3u,
        .obj = {
            OBJ(AFFINE | 40, SIZE(2) | GROUP(2) | 40, ATTR2(4, 0, 1)),
            OBJ(AFFINE | TALL | 40, SIZE(2) | GROUP(2) | 100, ATTR2(5, 0, 2)),
            OBJ(AFFINE | WIDE | 100, SIZE(2) | GROUP(2) | 40, ATTR2(8, 0, 3)),
        },
        .matrix = { { .group = 2u, .p = { 0, 0x100, -0x100, 0 } } },
    } } },
    { "the double-size bit gives a turned sprite an area twice as wide and high, centred in it", 1u,
      { {
        .count = 2u,
        .obj = {
            OBJ(AFFINE | DOUBLE | WIDE | 40, SIZE(2) | GROUP(2) | 40, ATTR2(8, 0, 1)),
            OBJ(AFFINE | DOUBLE | 40, SIZE(2) | GROUP(1) | 140, ATTR2(4, 0, 2)),
        },
        .matrix = {
            { .group = 1u, .p = { 0x100, 0, 0, 0x100 } },
            { .group = 2u, .p = { 0, 0x100, -0x100, 0 } },
        },
    } } },
    { "a bitmap sprite in 2D mapping shows colours from a bitmap 128 or 256 dots wide", 2u, { {
        .content = NDSSPRITES_BITMAP,
        .count = 2u,
        .obj = {
            OBJ(BITMAP | 32, SIZE(2) | 32, ATTR2(0x13, 0, 15)),
            OBJ(BITMAP | 32, SIZE(3) | 96, ATTR2(0x95, 0, 15)),
        },
    }, {
        .mapping = BITMAP_256_WIDE,
        .content = NDSSPRITES_BITMAP,
        .count = 2u,
        .obj = {
            OBJ(BITMAP | 32, SIZE(2) | 32, ATTR2(0x13, 0, 15)),
            OBJ(BITMAP | 32, SIZE(3) | 96, ATTR2(0x95, 0, 15)),
        },
    } } },
    { "a bitmap sprite in 1D mapping starts at its tile number times 128 or 256 bytes", 2u, { {
        .mapping = BITMAP_1D,
        .content = NDSSPRITES_BITMAP,
        .count = 2u,
        .obj = {
            OBJ(BITMAP | 32, SIZE(2) | 32, ATTR2(3, 0, 15)),
            OBJ(BITMAP | WIDE | 80, SIZE(3) | 96, ATTR2(65, 0, 15)),
        },
    }, {
        .mapping = BITMAP_1D | BITMAP_1D_256,
        .content = NDSSPRITES_BITMAP,
        .count = 2u,
        .obj = {
            OBJ(BITMAP | 32, SIZE(2) | 32, ATTR2(3, 0, 15)),
            OBJ(BITMAP | WIDE | 80, SIZE(3) | 96, ATTR2(65, 0, 15)),
        },
    } } },
    { "a bitmap sprite's dot with bit 15 clear is transparent", 1u, { {
        .mapping = BITMAP_1D,
        .content = NDSSPRITES_BITMAP,
        .count = 2u,
        .obj = {
            OBJ(BITMAP | 40, SIZE(3) | 40, ATTR2(3, 0, 15)),
            OBJ(BITMAP | 56, SIZE(3) | 64, ATTR2(131, 0, 15)),
        },
    } } },
    { "a mosaic sprite shows blocks of the sprite mosaic's size, each its upper-left dot", 1u, { {
        .mosaic = MOSAIC_4_BY_8,
        .count = 2u,
        .obj = {
            // At multiples of the block's size, so the screen's blocks are the sprite's
            OBJ(MOSAIC | 32, SIZE(2) | 64, ATTR2(4, 0, 1)),
            OBJ(32, SIZE(2) | 128, ATTR2(4, 0, 1)),
        },
    } } },
    { "a 256-colour sprite's tiles in 1D mapping follow each other 64 bytes apart", 4u,
      { {
        .mapping = TILE_1D | TILE_BOUNDARY(0),
        .content = NDSSPRITES_TILES256,
        .count = 2u,
        .obj = {
            OBJ(COLOURS256 | 32, SIZE(2) | 32, ATTR2(2, 0, 0)),
            OBJ(COLOURS256 | 32, SIZE(3) | 96, ATTR2(64, 0, 0)),
        },
    }, {
        .mapping = TILE_1D | TILE_BOUNDARY(1),
        .content = NDSSPRITES_TILES256,
        .count = 2u,
        .obj = {
            OBJ(COLOURS256 | 32, SIZE(2) | 32, ATTR2(2, 0, 0)),
            OBJ(COLOURS256 | 32, SIZE(3) | 96, ATTR2(64, 0, 0)),
        },
    }, {
        .mapping = TILE_1D | TILE_BOUNDARY(2),
        .content = NDSSPRITES_TILES256,
        .count = 2u,
        .obj = {
            OBJ(COLOURS256 | 32, SIZE(2) | 32, ATTR2(2, 0, 0)),
            OBJ(COLOURS256 | 32, SIZE(3) | 96, ATTR2(64, 0, 0)),
        },
    }, {
        .mapping = TILE_1D | TILE_BOUNDARY(3),
        .content = NDSSPRITES_TILES256,
        .count = 2u,
        .obj = {
            OBJ(COLOURS256 | 32, SIZE(2) | 32, ATTR2(2, 0, 0)),
            OBJ(COLOURS256 | 32, SIZE(3) | 96, ATTR2(64, 0, 0)),
        },
    } } },
    { "a turned sprite in 1D mapping takes its tiles in the order of the sprite unturned", 1u,
      { {
        .mapping = TILE_1D | TILE_BOUNDARY(1),
        .count = 2u,
        .obj = {
            OBJ(AFFINE | DOUBLE | WIDE | 40, SIZE(2) | GROUP(2) | 40, ATTR2(3, 0, 1)),
            OBJ(AFFINE | 40, SIZE(2) | GROUP(2) | 140, ATTR2(65, 0, 2)),
        },
        .matrix = { { .group = 2u, .p = { 0, 0x100, -0x100, 0 } } },
    } } },
    { "a turned 256-colour sprite takes its tiles by the 2D or the 1D mapping", 2u,
      { {
        .content = NDSSPRITES_TILES256,
        .count = 2u,
        .obj = {
            OBJ(AFFINE | DOUBLE | WIDE | COLOURS256 | 40, SIZE(2) | GROUP(2) | 40, ATTR2(8, 0, 0)),
            OBJ(AFFINE | COLOURS256 | 40, SIZE(2) | GROUP(2) | 140, ATTR2(136, 0, 0)),
        },
        .matrix = { { .group = 2u, .p = { 0, 0x100, -0x100, 0 } } },
    }, {
        .mapping = TILE_1D | TILE_BOUNDARY(1),
        .content = NDSSPRITES_TILES256,
        .count = 2u,
        .obj = {
            OBJ(AFFINE | DOUBLE | WIDE | COLOURS256 | 40, SIZE(2) | GROUP(2) | 40, ATTR2(4, 0, 0)),
            OBJ(AFFINE | COLOURS256 | 40, SIZE(2) | GROUP(2) | 140, ATTR2(66, 0, 0)),
        },
        .matrix = { { .group = 2u, .p = { 0, 0x100, -0x100, 0 } } },
    } } },
    { "a quarter-turn matrix turns a bitmap sprite about its centre, in 2D and 1D mapping", 2u,
      { {
        .content = NDSSPRITES_BITMAP,
        .count = 2u,
        .obj = {
            OBJ(AFFINE | DOUBLE | WIDE | BITMAP | 40, SIZE(2) | GROUP(2) | 40, ATTR2(0x12, 0, 15)),
            OBJ(AFFINE | BITMAP | 40, SIZE(2) | GROUP(2) | 140, ATTR2(0x88, 0, 15)),
        },
        .matrix = { { .group = 2u, .p = { 0, 0x100, -0x100, 0 } } },
    }, {
        .mapping = BITMAP_1D,
        .content = NDSSPRITES_BITMAP,
        .count = 2u,
        .obj = {
            OBJ(AFFINE | DOUBLE | WIDE | BITMAP | 40, SIZE(2) | GROUP(2) | 40, ATTR2(3, 0, 15)),
            OBJ(AFFINE | BITMAP | 40, SIZE(2) | GROUP(2) | 140, ATTR2(65, 0, 15)),
        },
        .matrix = { { .group = 2u, .p = { 0, 0x100, -0x100, 0 } } },
    } } },
    { "the flip bits mirror a whole bitmap sprite, in 2D and 1D mapping", 2u,
      { {
        .content = NDSSPRITES_BITMAP,
        .count = 4u,
        .obj = {
            OBJ(BITMAP | TALL | 48, SIZE(2) | 16, ATTR2(0x15, 0, 15)),
            OBJ(BITMAP | TALL | 48, SIZE(2) | HFLIP | 64, ATTR2(0x15, 0, 15)),
            OBJ(BITMAP | TALL | 48, SIZE(2) | VFLIP | 112, ATTR2(0x15, 0, 15)),
            OBJ(BITMAP | TALL | 48, SIZE(2) | HFLIP | VFLIP | 160, ATTR2(0x15, 0, 15)),
        },
    }, {
        .mapping = BITMAP_1D,
        .content = NDSSPRITES_BITMAP,
        .count = 4u,
        .obj = {
            OBJ(BITMAP | TALL | 48, SIZE(2) | 16, ATTR2(5, 0, 15)),
            OBJ(BITMAP | TALL | 48, SIZE(2) | HFLIP | 64, ATTR2(5, 0, 15)),
            OBJ(BITMAP | TALL | 48, SIZE(2) | VFLIP | 112, ATTR2(5, 0, 15)),
            OBJ(BITMAP | TALL | 48, SIZE(2) | HFLIP | VFLIP | 160, ATTR2(5, 0, 15)),
        },
    } } },
};

const uint32_t NDSSPRITES_CASE_COUNT = sizeof(NDSSPRITES_CASES) / sizeof(NDSSPRITES_CASES[0]);

/// A 16-colour dot of the suite's tiles, @p dot counting the 4-bit dots from the bank's start.
static uint32_t Nibble(uint32_t dot) {
    const uint32_t x = dot % 8u;
    const uint32_t y = (dot / 8u) % 8u;
    const uint32_t tile = dot / 64u;
    return (x + 2u * y) % 7u == 3u ? 0u : 1u + (x + 3u * y + 7u * tile) % 15u;
}

/// A 256-colour dot of the suite's tiles, byte @p at of the bank.
static uint32_t Byte(uint32_t at) {
    const uint32_t x = at % 8u;
    const uint32_t y = (at / 8u) % 8u;
    return (x + 2u * y) % 7u == 3u ? 0u : 1u + (at * 37u + at / 256u) % 255u;
}

uint16_t NdsSpritesVram(NdsSpritesContent content, uint32_t index) {
    if (content == NDSSPRITES_BITMAP) {
        // An odd factor gives each index a colour of its own; every 13th dot is clear
        const uint32_t alpha = index % 13u == 5u ? 0u : 0x8000u;
        return (uint16_t)(((index * 0x2F6Bu + 0x1234u) & 0x7FFFu) | alpha);
    }
    const uint32_t at = index * 2u;
    if (content == NDSSPRITES_TILES256) {
        return (uint16_t)(Byte(at) | (Byte(at + 1u) << 8));
    }
    // The lower 4 bits of a byte are its left dot
    const uint32_t dot = at * 2u;
    return (uint16_t)(Nibble(dot) | (Nibble(dot + 1u) << 4) | (Nibble(dot + 2u) << 8) |
                      (Nibble(dot + 3u) << 12));
}

uint16_t NdsSpritesPalette(uint32_t index) {
    return (uint16_t)((index * 0x1235u + 0x0421u) & 0x7FFFu);
}

uint16_t NdsSpritesBackdrop(void) {
    return 0x2A52u;
}

static uint32_t VramHalf(const NdsSpritesScene *scene, uint32_t address) {
    return NdsSpritesVram(scene->content, (address % NDSSPRITES_VRAM_BYTES) / 2u);
}

static uint32_t VramByte(const NdsSpritesScene *scene, uint32_t address) {
    return (VramHalf(scene, address) >> ((address & 1u) * 8u)) & 0xFFu;
}

/// The whole part, rounded down, of @p value 256ths.
static int32_t Whole(int32_t value) {
    return value >= 0 ? value / 256 : -((255 - value) / 256);
}

/// The dot @p u, @p v of a bitmap sprite @p width dots wide: false when bit 15 is clear.
static bool BitmapDot(const NdsSpritesScene *scene, uint32_t tile, uint32_t width, uint32_t u,
                      uint32_t v, uint16_t *colour) {
    uint32_t address;
    if ((scene->mapping & BITMAP_1D) != 0u) {
        const uint32_t boundary = (scene->mapping & BITMAP_1D_256) != 0u ? 256u : 128u;
        address = tile * boundary + (v * width + u) * 2u;
    } else {
        const bool wide = (scene->mapping & BITMAP_256_WIDE) != 0u;
        const uint32_t mask = wide ? 0x1Fu : 0x0Fu;
        const uint32_t source_width = wide ? 256u : 128u;
        address = (tile & mask) * 0x10u + (tile & ~mask) * 0x80u + (v * source_width + u) * 2u;
    }
    const uint32_t dot = VramHalf(scene, address);
    *colour = (uint16_t)(dot & 0x7FFFu);
    return (dot & 0x8000u) != 0u;
}

/// The dot @p u, @p v of a tiled sprite @p width dots wide: false when its colour is 0.
static bool TileDot(const NdsSpritesScene *scene, const NdsSpritesObj *obj, uint32_t width,
                    uint32_t u, uint32_t v, uint16_t *colour) {
    const bool colours256 = (obj->attr0 & COLOURS256) != 0u;
    const uint32_t tile_bytes = colours256 ? 64u : 32u;
    const uint32_t tile = obj->attr2 & 0x3FFu;
    uint32_t start;
    if ((scene->mapping & TILE_1D) != 0u) {
        const uint32_t boundary = 32u << ((scene->mapping >> 20) & 3u);
        start = tile * boundary + ((v / 8u) * (width / 8u) + u / 8u) * tile_bytes;
    } else {
        // 32 tile numbers a row; a 256-colour tile takes two of them, from an even one in every case
        start = (tile + (v / 8u) * 32u + (u / 8u) * (tile_bytes / 32u)) * 32u;
    }
    const uint32_t x = u % 8u;
    const uint32_t y = v % 8u;
    uint32_t index;
    if (colours256) {
        index = VramByte(scene, start + y * 8u + x);
        *colour = NdsSpritesPalette(index);
        return index != 0u;
    }
    index = (VramByte(scene, start + y * 4u + x / 2u) >> ((x & 1u) * 4u)) & 15u;
    *colour = NdsSpritesPalette((uint32_t)(obj->attr2 >> 12) * 16u + index);
    return index != 0u;
}

/// What OBJ @p obj has at screen dot @p x, @p y: false when it shows nothing there.
static bool ObjDot(const NdsSpritesScene *scene, const NdsSpritesObj *obj, uint32_t x, uint32_t y,
                   uint16_t *colour) {
    // Width and height by shape (square, horizontal, vertical) and size
    static const uint8_t WIDTHS[3][4] = { { 8, 16, 32, 64 }, { 16, 32, 32, 64 }, { 8, 8, 16, 32 } };
    static const uint8_t HEIGHTS[3][4] = { { 8, 16, 32, 64 }, { 8, 8, 16, 32 },
                                           { 16, 32, 32, 64 } };
    const bool affine = (obj->attr0 & AFFINE) != 0u;
    if (!affine && (obj->attr0 & DISABLE) != 0u) {
        return false;
    }
    const uint32_t shape = obj->attr0 >> 14;
    const uint32_t size = obj->attr1 >> 14;
    const uint32_t width = WIDTHS[shape][size];
    const uint32_t height = HEIGHTS[shape][size];
    const uint32_t twice = affine && (obj->attr0 & DOUBLE) != 0u ? 2u : 1u;
    // Mosaic blocks count from the screen's upper-left dot
    if ((obj->attr0 & MOSAIC) != 0u) {
        x -= x % (((scene->mosaic >> 8) & 15u) + 1u);
        y -= y % (((scene->mosaic >> 12) & 15u) + 1u);
    }
    const uint32_t column = (x - (obj->attr1 & 0x1FFu)) & 511u;
    const uint32_t line = (y - (obj->attr0 & 0xFFu)) & 255u;
    if (column >= width * twice || line >= height * twice) {
        return false;
    }
    uint32_t u = column;
    uint32_t v = line;
    if (affine) {
        static const int16_t NONE[4] = { 0, 0, 0, 0 };
        const int16_t *p = NONE;
        const uint32_t group = (obj->attr1 >> 9) & 31u;
        for (uint32_t i = 0; i < NDSSPRITES_MATRICES; ++i) {
            if (scene->matrix[i].group == group) {
                p = scene->matrix[i].p;
                break;
            }
        }
        // From the area's centre by the matrix, from the sprite's centre
        const int32_t dx = (int32_t)column - (int32_t)(width * twice / 2u);
        const int32_t dy = (int32_t)line - (int32_t)(height * twice / 2u);
        const int32_t sx = Whole(p[0] * dx + p[1] * dy) + (int32_t)(width / 2u);
        const int32_t sy = Whole(p[2] * dx + p[3] * dy) + (int32_t)(height / 2u);
        if (sx < 0 || sy < 0 || sx >= (int32_t)width || sy >= (int32_t)height) {
            return false;
        }
        u = (uint32_t)sx;
        v = (uint32_t)sy;
    } else {
        if ((obj->attr1 & HFLIP) != 0u) {
            u = width - 1u - u;
        }
        if ((obj->attr1 & VFLIP) != 0u) {
            v = height - 1u - v;
        }
    }
    if ((obj->attr0 & BITMAP) == BITMAP) {
        return BitmapDot(scene, obj->attr2 & 0x3FFu, width, u, v, colour);
    }
    return TileDot(scene, obj, width, u, v, colour);
}

uint16_t NdsSpritesDot(const void *context, uint32_t x, uint32_t y) {
    const NdsSpritesScene *const scene = context;
    uint16_t shown = NdsSpritesBackdrop();
    uint32_t best = 4u;
    for (uint32_t i = 0; i < scene->count; ++i) {
        const uint32_t priority = (scene->obj[i].attr2 >> 10) & 3u;
        uint16_t colour = 0;
        // A lower priority number wins; among equals the lower OAM number, met first
        if (priority < best && ObjDot(scene, &scene->obj[i], x, y, &colour)) {
            best = priority;
            shown = colour;
        }
    }
    return shown;
}
