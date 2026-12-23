// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>

#include "../check.h"
#include "../ndscaptureref.h"
#include "../ndsspritesref.h"
#include "../report.h"
#include "tests.h"

// The DS sprite suite's model against dots worked out by hand from GBATEK's "LCD OBJ" chapters and
// "DS Video OBJs", and pictures a wrong machine would leave, refused by the judge.
//
// The tiles: 4-bit dot d is at column d % 8, row d / 8 % 8 of 32-byte tile d / 64; it is 0 where
// (column + 2 row) % 7 is 3 and 1 + (column + 3 row + 7 tile) % 15 elsewhere. Palette entry i is
// (i * 0x1235 + 0x0421) & 0x7FFF, so a 16-colour dot c of palette number n is entry 16 n + c.

static const char *const SUITE = "reference";

/// The backdrop's colour.
#define BACK 0x2A52u

/// The cases by what they are about, in the order of NDSSPRITES_CASES.
enum {
    SIZES, PALETTES, COLOURS, ZERO, FLIPS, WRAP, TALL_AREA, MAP_2D, MAP_1D, ORDER, PRIORITY,
    DISABLED, IDENTITY, SCALE, QUARTER, DOUBLED, BITMAP_2D, BITMAP_1D, BIT15, MOSAIC, MAP_1D_256,
    TURN_1D, TURN_256, TURN_BITMAP, FLIP_BITMAP, CASES,
};

static bool Is(int of, int scene, uint32_t x, uint32_t y, uint32_t colour) {
    return NdsSpritesDot(&NDSSPRITES_CASES[of].scene[scene], x, y) == colour;
}

static void CheckTiles(void) {
    // 8x8 tile 0: dot 1 is 2, entry 18; dot 3 is a hole. 16x16 tile 33: its dot 9,8 is in tile
    // 33 + 32 + 1, 1 + (1 + 7 * 66) % 15 = 14, entry 30
    const bool small = Is(SIZES, 0, 1, 0, 0x4BDB) && Is(SIZES, 0, 3, 0, BACK) &&
                       Is(SIZES, 0, 8, 0, BACK) && Is(SIZES, 0, 25, 8, 0x2657);
    // 32x64 tile 363: dot 24,57 is in tile 363 + 7 * 32 + 3 = 590, row 1, value 9, entry 25
    const bool large = Is(SIZES, 0, 80, 169, 0x4B4E) && Is(SIZES, 0, 88, 112, BACK) &&
                       Is(SIZES, 0, 56, 176, BACK);
    // 256 colours: byte 0 is 1; byte 1089 (tile 34, its dot 1) is 1 + (1089 * 37 + 4) % 255 = 8;
    // byte 3 is a hole
    const bool wide = Is(COLOURS, 0, 16, 16, 0x1656) && Is(COLOURS, 0, 25, 24, 0x15C9) &&
                      Is(COLOURS, 0, 19, 16, BACK);
    // Tile 4 in 256 colours: byte 128 is 147
    const bool wide_2d = Is(MAP_2D, 1, 32, 32, 0x7890);
    CHECK_TRUE(SUITE, "ndssprites: sizes, 16 and 256 colours and 2D tile numbers by hand",
               CHECK_NONE, small && large && wide && wide_2d, "small %d, large %d, 256 %d, in 2D %d",
               small, large, wide, wide_2d);
}

static void CheckPlaces(void) {
    // Tile 5's first dot is 1 + 35 % 15 = 6, entry 22, at each flip's corner
    const bool flips = Is(FLIPS, 0, 16, 48, 0x14AF) && Is(FLIPS, 0, 79, 48, 0x14AF) &&
                       Is(FLIPS, 0, 112, 79, 0x14AF) && Is(FLIPS, 0, 175, 79, 0x14AF);
    // Dot 16,0 of the sprite at X 496: tile 6, value 13, entry 29. Dot 32,24 of the one at 480,232:
    // tile 108, value 7, entry 71. Row 16 of the one at Y 240: tile 68, value 12, entry 60
    const bool wraps = Is(WRAP, 0, 0, 40, 0x1422) && Is(WRAP, 0, 0, 0, 0x10D4) &&
                       Is(WRAP, 0, 100, 0, 0x488D);
    // The area's line 0 is at 160 (dot 0,0, tile 8, 12, entry 28) and its line 96 at the top (dot
    // 0,48, tile 200, 6, entry 22); line 100 is past it
    const bool both = Is(TALL_AREA, 0, 64, 160, 0x01ED) && Is(TALL_AREA, 0, 64, 0, 0x14AF) &&
                      Is(TALL_AREA, 0, 64, 100, BACK);
    CHECK_TRUE(SUITE, "ndssprites: flips, wrapping and the 128-line area by hand", CHECK_NONE,
               flips && wraps && both, "flips %d, wraps %d, both edges %d", flips, wraps, both);
}

static void CheckPriorities(void) {
    // At 76,56 OBJ 0 has its dot 16,16 (tile 70, 11, entry 27), OBJ 1 its first (tile 4, 14, 46)
    const bool number = Is(ORDER, 0, 76, 56, 0x6FB8);
    const bool field = Is(PRIORITY, 0, 76, 56, 0x49A7);
    const bool disabled = Is(DISABLED, 0, 60, 40, BACK) && Is(DISABLED, 0, 68, 48, 0x49A7);
    // Bitmap sprite OBJ 0's dot 8,0 (index 192 + 8 = 200, 200 % 13 = 5) is clear over the backdrop
    const bool clear = Is(BIT15, 0, 48, 40, BACK);
    CHECK_TRUE(SUITE, "ndssprites: OAM order, the priority field, disable and bit 15 by hand",
               CHECK_NONE, number && field && disabled && clear,
               "number %d, field %d, disabled %d, bit 15 %d", number, field, disabled, clear);
}

static void CheckMatrices(void) {
    // Identity: tile 4's first dot, 14, entry 30
    const bool same = Is(IDENTITY, 0, 40, 40, 0x2657);
    // One half: dots 40 and 41 are both texel 8,8 (tile 37, 5, entry 21). Two: dot 16,16
    // of the area is texel 0,0 (tile 136, 8, entry 40), and dot 0,0 is left of the sprite
    const bool scaled = Is(SCALE, 0, 40, 40, 0x027A) && Is(SCALE, 0, 41, 40, 0x027A) &&
                        Is(SCALE, 0, 136, 56, 0x5C69) && Is(SCALE, 0, 120, 40, BACK);
    // PB 1, PC -1: dot 1,0 is texel 16 + -16, 16 - -15 = 0,31 (tile 100, 2, entry 18); dot 0,0
    // would be row 32
    const bool turned = Is(QUARTER, 0, 41, 40, 0x4BDB) && Is(QUARTER, 0, 40, 40, BACK);
    // The 64x32 area's dot 25,0 is texel 16 - 16, 8 + 7 = 0,15 (tile 40, 2, entry 18)
    const bool doubled = Is(DOUBLED, 0, 65, 40, 0x4BDB) && Is(DOUBLED, 0, 156, 56, 0x49A7) &&
                         Is(DOUBLED, 0, 140, 40, BACK);
    CHECK_TRUE(SUITE, "ndssprites: matrices and the double-size area by hand", CHECK_NONE,
               same && scaled && turned && doubled, "identity %d, scaled %d, turned %d, double %d",
               same, scaled, turned, doubled);
}

static void CheckBitmaps(void) {
    // Tile 0x13 in 2D: byte 3 * 16 + 16 * 128 = 2096 with 128 dots a line, 19 * 16 = 304 with 256;
    // index i's colour is (i * 0x2F6B + 0x1234) & 0x7FFF
    const bool two = Is(BITMAP_2D, 0, 32, 32, 0x303C) && Is(BITMAP_2D, 1, 32, 32, 0x39BC) &&
                     Is(BITMAP_2D, 0, 32, 33, 0x65BC) && Is(BITMAP_2D, 1, 32, 33, BACK);
    // Tile 3 in 1D: byte 384 or 768
    const bool one = Is(BITMAP_1D, 0, 32, 32, 0x2274) && Is(BITMAP_1D, 1, 32, 32, 0x32B4);
    // At 64,56 OBJ 0 has its dot 24,16, index 192 + 16 * 64 + 24 = 1240, clear as 1240 % 13 = 5, so
    // OBJ 1's first dot shows: index 131 * 128 / 2 = 8384
    const bool behind = Is(BIT15, 0, 64, 56, 0x0274);
    CHECK_TRUE(SUITE, "ndssprites: bitmap sprites' addresses and bit 15 by hand", CHECK_NONE,
               two && one && behind, "2D %d, 1D %d, behind %d", two, one, behind);
}

static void CheckMosaic(void) {
    // Block 4x8 at 64,32: dot 67,39 takes texel 0,0 (entry 30), dot 68,32 texel 4,0 (1 + 32 % 15 =
    // 3, entry 19); the sprite without the bit keeps texel 1,0 (15, entry 31)
    const bool blocks = Is(MOSAIC, 0, 67, 39, 0x2657) && Is(MOSAIC, 0, 68, 32, 0x5E10) &&
                        Is(MOSAIC, 0, 129, 32, 0x388C);
    CHECK_TRUE(SUITE, "ndssprites: a mosaic block takes its upper-left dot, by hand", CHECK_NONE,
               blocks, "blocks %d", blocks);
}

/// 256 colours in 1D mapping, turned sprites by each mapping, and turned and flipped bitmaps.
static void CheckMappings(void) {
    // 32x32 tile 2: dot 0,8 is 4 tiles of 64 bytes on, byte 2 * 32 + 256 = 320 by 32 bytes and
    // 2 * 256 + 256 = 768 by 256. 64x64 tile 64: dot 0,8 is 8 tiles on, 64 * 256 + 512 = 16896
    const bool linear = Is(MAP_1D_256, 0, 32, 40, 0x7B51) && Is(MAP_1D_256, 3, 32, 40, 0x31F0) &&
                        Is(MAP_1D_256, 3, 96, 40, 0x3C6F);
    // The 32x16 sprite in its 64x32 area: dot c,l is texel l,40 - c. Dot 40,0 is texel 0,0 (tile
    // 3 * 2 = 6, 13, entry 29), 32,8 is 8,8 (tile 6 + 4 + 1, 3, entry 19), 24,0 is below it.
    // The 32x32 one: dot 1,0 is texel 0,31 (tile 65 * 2 + 12, 11, entry 43)
    const bool turned = Is(TURN_1D, 0, 80, 40, 0x1422) && Is(TURN_1D, 0, 72, 48, 0x5E10) &&
                        Is(TURN_1D, 0, 64, 40, BACK) && Is(TURN_1D, 0, 141, 40, 0x1308);
    // The same texels in 256 colours. 2D: bytes 8 * 32 = 256, (8 + 32 + 2) * 32 = 1344 and
    // (136 + 96) * 32 + 56 = 7480. 1D: 4 * 64 = 256, 256 + 5 * 64 = 576 and
    // 66 * 64 + 12 * 64 + 56 = 5048
    const bool turned_256 = Is(TURN_256, 0, 80, 40, 0x4A34) && Is(TURN_256, 0, 72, 48, 0x27FE) &&
                            Is(TURN_256, 0, 141, 40, 0x31F0) && Is(TURN_256, 1, 80, 40, 0x4A34) &&
                            Is(TURN_256, 1, 72, 48, 0x2F2F) && Is(TURN_256, 1, 141, 40, 0x3049);
    // Texels 0,0, 8,7 and 0,31 of the bitmaps. 2D: (2 * 16 + 16 * 128) / 2 = 1040, + 7 * 128 + 8 =
    // 1944, (8 * 16 + 128 * 128) / 2 + 31 * 128 = 12224. 1D: 3 * 64 = 192, + 7 * 32 + 8 = 424,
    // 65 * 64 + 31 * 32 = 5152
    const bool turned_bitmap = Is(TURN_BITMAP, 0, 80, 40, 0x34E4) &&
                               Is(TURN_BITMAP, 0, 73, 48, 0x26BC) &&
                               Is(TURN_BITMAP, 0, 141, 40, 0x4774) &&
                               Is(TURN_BITMAP, 1, 80, 40, 0x2274) &&
                               Is(TURN_BITMAP, 1, 73, 48, 0x1B6C) &&
                               Is(TURN_BITMAP, 1, 141, 40, 0x5B94);
    // Texel 0,0 at each flip's corner: 2D (5 * 16 + 16 * 128) / 2 = 1064, 1D 5 * 64 = 320; the
    // mirrored one starts with texel 15,0
    const bool flipped = Is(FLIP_BITMAP, 0, 16, 48, 0x26EC) && Is(FLIP_BITMAP, 0, 79, 48, 0x26EC) &&
                         Is(FLIP_BITMAP, 0, 112, 79, 0x26EC) &&
                         Is(FLIP_BITMAP, 0, 175, 79, 0x26EC) &&
                         Is(FLIP_BITMAP, 1, 16, 48, 0x57F4) && Is(FLIP_BITMAP, 1, 79, 48, 0x57F4) &&
                         Is(FLIP_BITMAP, 1, 112, 79, 0x57F4) &&
                         Is(FLIP_BITMAP, 1, 175, 79, 0x57F4) &&
                         Is(FLIP_BITMAP, 0, 64, 48, 0x6E31) && Is(FLIP_BITMAP, 1, 64, 48, 0x1F39);
    CHECK_TRUE(SUITE, "ndssprites: 256 colours in 1D, turned sprites and flipped bitmaps by hand",
               CHECK_NONE, linear && turned && turned_256 && turned_bitmap && flipped,
               "1D 256 %d, turned %d, turned 256 %d, turned bitmap %d, flipped bitmap %d", linear,
               turned, turned_256, turned_bitmap, flipped);
}

/// Whether the judge refuses, for @p right, the screen a machine that showed @p wrong leaves.
static bool Refused(const NdsSpritesScene *right, const NdsSpritesScene *wrong) {
    char said[192];
    for (uint32_t i = 0; i < NDSCAPTURE_WIDTH * NDSCAPTURE_HEIGHT; ++i) {
        g_nds_bank[i] = (uint16_t)(NdsSpritesDot(wrong, i % NDSCAPTURE_WIDTH, i / NDSCAPTURE_WIDTH) |
                               0x8000u);
    }
    return !NdsCaptureJudgePicture(g_nds_bank, NdsSpritesDot, right, said, sizeof(said));
}

static void CheckRefused(void) {
    const NdsSpritesScene *right = &NDSSPRITES_CASES[FLIPS].scene[0];
    NdsSpritesScene wrong = *right;
    for (uint32_t i = 0; i < wrong.count; ++i) {
        wrong.obj[i].attr1 &= (uint16_t)~0x2000u;
    }
    const bool flip = Refused(right, &wrong);

    // The GBA's rule: the OAM number alone orders sprites
    right = &NDSSPRITES_CASES[PRIORITY].scene[0];
    wrong = *right;
    for (uint32_t i = 0; i < wrong.count; ++i) {
        wrong.obj[i].attr2 &= (uint16_t)~0x0C00u;
    }
    const bool field = Refused(right, &wrong);

    right = &NDSSPRITES_CASES[ORDER].scene[0];
    wrong = *right;
    wrong.obj[0] = right->obj[2];
    wrong.obj[2] = right->obj[0];
    const bool reversed = Refused(right, &wrong);

    // The boundary one step short
    right = &NDSSPRITES_CASES[MAP_1D].scene[1];
    wrong = *right;
    wrong.mapping = NDSSPRITES_CASES[MAP_1D].scene[0].mapping;
    const bool boundary = Refused(right, &wrong);

    right = &NDSSPRITES_CASES[BITMAP_2D].scene[1];
    wrong = *right;
    wrong.mapping = 0;
    const bool width = Refused(right, &wrong);

    // The turn the other way
    right = &NDSSPRITES_CASES[QUARTER].scene[0];
    wrong = *right;
    wrong.matrix[0].p[1] = -0x100;
    wrong.matrix[0].p[2] = 0x100;
    const bool turn = Refused(right, &wrong);

    // Sprites a dot to the right
    right = &NDSSPRITES_CASES[SIZES].scene[0];
    wrong = *right;
    for (uint32_t i = 0; i < wrong.count; ++i) {
        wrong.obj[i].attr1 += 1u;
    }
    const bool shifted = Refused(right, &wrong);

    right = &NDSSPRITES_CASES[MOSAIC].scene[0];
    wrong = *right;
    wrong.mosaic = 0;
    const bool mosaic = Refused(right, &wrong);
    const bool itself = !Refused(right, right);

    CHECK_TRUE(SUITE,
               "ndssprites: the judge refuses eight wrong machines' screens and takes a right one",
               CHECK_NONE,
               flip && field && reversed && boundary && width && turn && shifted && mosaic &&
                   itself,
               "flip %d, field %d, order %d, boundary %d, width %d, turn %d, shift %d, mosaic %d, "
               "right %d",
               flip, field, reversed, boundary, width, turn, shifted, mosaic, itself);
}

static void CheckTables(void) {
    // No palette entry is the backdrop's colour, so a sprite's dot never passes for no sprite
    bool distinct = NdsSpritesBackdrop() == BACK;
    for (uint32_t i = 0; i < 256u; ++i) {
        distinct = distinct && NdsSpritesPalette(i) != BACK;
    }
    CHECK_TRUE(SUITE, "ndssprites: twenty-five cases, and the backdrop is no sprite colour",
               CHECK_NONE, NDSSPRITES_CASE_COUNT == CASES && distinct, "cases %lu, distinct %d",
               (unsigned long)NDSSPRITES_CASE_COUNT, distinct);
}

void RunReferenceNdsSprites(void) {
    CheckTiles();
    CheckPlaces();
    CheckPriorities();
    CheckMatrices();
    CheckBitmaps();
    CheckMosaic();
    CheckMappings();
    CheckRefused();
    CheckTables();
}
