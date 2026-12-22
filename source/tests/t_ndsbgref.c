// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>

#include "../check.h"
#include "../ndsbgref.h"
#include "../ndscaptureref.h"
#include "../report.h"
#include "tests.h"

// The DS background suite's model against dots worked out by hand from GBATEK, and the judge
// refusing the screens of machines that have a rule wrong. Colour n of the palettes is
// (n * 0x1D35 + 0x0421) & 0x7FFF; the backdrop, colour 0, is 0x0421. A map entry at column c, row r
// of block b is tile (3 + c + 33 r + 257 b) & 1023, palette (c + 3 r) & 15 and, with flips,
// (c + r) & 3 in bits 10 and 11. Dot c, r of 16-colour tile t is 1 + (c + 4 r + 7 t + ...) % 15,
// of a 256-colour one 1 + (c + 8 r + 5 t + ...) % 255, and with holes the low 4 or 8 bits of the
// same sum; the terms left out are t >> 4 and t >> 8 on some rows. The affine map's tile at c, r is
// (3 + c + 17 r) & 255.

static const char *const SUITE = "reference";

#define ONE 0x100
#define BACKDROP 0x0421u

typedef struct {
    uint32_t x;
    uint32_t y;
    uint16_t colour;
} Dot;

/// How many of @p dots the model gives another colour.
static uint32_t Wrong(const NdsBgScene *scene, const Dot *dots, uint32_t count) {
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < count; ++i) {
        wrong += NdsBgExpected(scene, dots[i].x, dots[i].y) != dots[i].colour ? 1u : 0u;
    }
    return wrong;
}

#define WRONG(scene, dots) Wrong((scene), (dots), sizeof(dots) / sizeof((dots)[0]))

/// Whether the judge of @p right refuses the screen @p machine would show.
static bool Refused(const NdsBgScene *right, const NdsBgScene *machine) {
    for (uint32_t i = 0; i < NDSCAPTURE_WIDTH * NDSCAPTURE_HEIGHT; ++i) {
        g_nds_bank[i] = (uint16_t)(NdsBgExpected(machine, i % NDSCAPTURE_WIDTH,
                                             i / NDSCAPTURE_WIDTH) |
                               0x8000u);
    }
    char said[192];
    return !NdsCaptureJudgePicture(g_nds_bank, NdsBgExpected, right, said, sizeof(said));
}

static NdsBgScene Text(NdsBgKind kind) {
    return (NdsBgScene){ .kind = kind, .char_block = 1u, .screen_block = 1u };
}

static NdsBgScene Affine(uint32_t size, int32_t step) {
    return (NdsBgScene){ .kind = NDSBG_AFFINE, .bg = 2u, .size = size, .char_block = 1u,
                         .screen_block = 1u, .pa = step, .pd = step };
}

static void CheckRegisters(void) {
    NdsBgScene text = Text(NDSBG_TEXT16);
    const bool plain =
        NdsBgDisplayControl(&text) == 0x00010100u && NdsBgControl(&text) == 0x0104u;
    text.char_block = 5u;
    text.screen_block = 29u;
    const bool bases = NdsBgControl(&text) == 0x1D14u;
    text.char_64k = 1u;
    text.screen_64k = 1u;
    const bool far = NdsBgDisplayControl(&text) == 0x09010100u;
    const NdsBgScene affine = Affine(1u, ONE);
    const NdsBgScene bitmap = { .kind = NDSBG_BITMAP, .bg = 3u, .size = 1u, .screen_block = 1u,
                                .screen_64k = 1u };
    const NdsBgScene direct = { .kind = NDSBG_DIRECT, .bg = 3u, .size = 1u, .bit13 = true };
    const NdsBgScene palettes = { .kind = NDSBG_TEXT256, .bg = 1u, .ext_palettes = true };
    const bool others = NdsBgDisplayControl(&affine) == 0x00010402u &&
                        NdsBgControl(&affine) == 0x4104u &&
                        NdsBgDisplayControl(&bitmap) == 0x08010805u &&
                        NdsBgControl(&bitmap) == 0x4180u && NdsBgControl(&direct) == 0x6084u &&
                        NdsBgDisplayControl(&palettes) == 0x40010200u;
    CHECK_TRUE(SUITE, "ndsbg: DISPCNT and BGxCNT hold each scene's mode, bases and bits",
               CHECK_NONE, plain && bases && far && others,
               "plain %d, bases %d, 64K %d, others %d", plain, bases, far, others);
}

static void CheckStored(void) {
    // Map entries 3 and 4 (palette 1) at 2 KiB, tile 3's first four dots, 7 to 10, at 16 KiB + 96
    NdsBgScene text = Text(NDSBG_TEXT16);
    const bool near = NdsBgHalf(&text, 0x800u) == 0x0003u && NdsBgHalf(&text, 0x802u) == 0x1004u &&
                      NdsBgHalf(&text, 0x4060u) == 0xA987u;
    // Screen block 31 and DISPCNT's 64 KiB: the map at 126 KiB, not at 62
    text.screen_block = 31u;
    text.screen_64k = 1u;
    bool far = NdsBgHalf(&text, 0x1F800u) == 0x0003u && NdsBgHalf(&text, 0xF800u) != 0x0003u;
    // DISPCNT's 64 KiB for the tiles: tile 3 at 80 KiB + 96, not at 16 KiB
    text = Text(NDSBG_TEXT16);
    text.char_64k = 1u;
    far = far && NdsBgHalf(&text, 0x14060u) == 0xA987u && NdsBgHalf(&text, 0x4060u) != 0xA987u;
    // A bitmap's screen base is 16 KiB a step and DISPCNT's is not added: dots 0 and 1 are 0, 1
    const NdsBgScene bitmap = { .kind = NDSBG_BITMAP, .bg = 3u, .size = 1u, .screen_block = 1u,
                                .screen_64k = 1u };
    const bool flat = NdsBgHalf(&bitmap, 0x4000u) == 0x0100u &&
                      NdsBgHalf(&bitmap, 0x4100u) == 0x0C0Bu &&
                      NdsBgHalf(&bitmap, 0x14000u) != 0x0100u;
    CHECK_TRUE(SUITE, "ndsbg: maps, tiles and bitmaps are stored at GBATEK's bases", CHECK_NONE,
               near && far && flat, "near %d, 64K %d, bitmap %d", near, far, flat);
}

static void CheckText(void) {
    NdsBgScene sixteen = Text(NDSBG_TEXT16);
    // Tile 3 dots 7 and 8; tile 4 row 2 dot 1 in palette 1: colour 24; tile 36 in palette 3: 61
    static const Dot PLAIN[] = {
        { 0u, 0u, 0x5094u }, { 1u, 0u, 0x6DC9u }, { 9u, 2u, 0x4119u }, { 0u, 8u, 0x79C2u }
    };
    const uint32_t plain = WRONG(&sixteen, PLAIN);
    // Tile 3 with holes: (c + 4 r + 21) & 15 is 0 at c 7, r 1 and 15 left of it; tile 4, palette 1:
    // (c + 28) & 15 is 0 at c 4
    NdsBgScene holes = sixteen;
    holes.holes = true;
    static const Dot HOLES[] = {
        { 6u, 1u, 0x3A3Cu }, { 7u, 1u, BACKDROP }, { 12u, 0u, BACKDROP }
    };
    const uint32_t clear = WRONG(&holes, HOLES);
    // 256 colours: colour 16, then 21 whatever the entry's palette 1
    NdsBgScene whole = Text(NDSBG_TEXT256);
    static const Dot WHOLE[] = { { 0u, 0u, 0x5771u }, { 8u, 0u, 0x697Au } };
    const uint32_t bytes = WRONG(&whole, WHOLE);
    // Tile 51, column 15 of row 1: 5 * 51 = 255, so its second dot is 256, colour 0
    whole.holes = true;
    static const Dot NOTHING[] = { { 120u, 8u, 0x1BECu }, { 121u, 8u, BACKDROP } };
    const uint32_t none = WRONG(&whole, NOTHING);
    // Entry 1 flips across (tile 4 dot 7), entry 2 down (tile 5 row 7), entry 3 both (tile 6)
    NdsBgScene flipped = sixteen;
    flipped.flips = true;
    static const Dot FLIPPED[] = { { 8u, 0u, 0x06AFu }, { 16u, 0u, 0x1F95u },
                                   { 24u, 0u, 0x55B0u } };
    const uint32_t flips = WRONG(&flipped, FLIPPED);
    const bool refused = Refused(&flipped, &sixteen);
    CHECK_TRUE(SUITE, "ndsbg: a text background's colours, colour 0 and flips are GBATEK's",
               CHECK_NONE, plain + clear + bytes + none + flips == 0u && refused,
               "wrong dots: 16 colours %lu, holes %lu, 256 colours %lu and %lu, flips %lu; flips "
               "ignored refused %d",
               (unsigned long)plain, (unsigned long)clear, (unsigned long)bytes,
               (unsigned long)none, (unsigned long)flips, refused);
}

static void CheckBlocks(void) {
    // 512x256 scrolled 100: screen x 156 starts block 1, tile 260; x 155 ends block 0's row
    NdsBgScene wide = Text(NDSBG_TEXT16);
    wide.size = 1u;
    wide.hofs = 100u;
    static const Dot WIDE[] = { { 155u, 0u, 0x150Fu }, { 156u, 0u, 0x335Fu } };
    NdsBgScene tall = Text(NDSBG_TEXT16);
    tall.size = 2u;
    tall.vofs = 150u;
    static const Dot TALL[] = { { 0u, 106u, 0x335Fu } };
    // 512x512 scrolled 130, 170: block 1 tile 953, block 2 tile 533, block 3 tile 774
    NdsBgScene four = Text(NDSBG_TEXT16);
    four.size = 3u;
    four.hofs = 130u;
    four.vofs = 170u;
    static const Dot FOUR[] = {
        { 126u, 0u, 0x4F79u }, { 0u, 86u, 0x1D07u }, { 126u, 86u, 0x78F5u }
    };
    const uint32_t blocks = WRONG(&wide, WIDE) + WRONG(&tall, TALL) + WRONG(&four, FOUR);
    // Past 255 and past 511 both ways the first tile comes again
    NdsBgScene small = Text(NDSBG_TEXT16);
    small.hofs = 201u;
    small.vofs = 155u;
    static const Dot SMALL[] = { { 54u, 101u, 0x150Fu }, { 55u, 101u, 0x5094u } };
    NdsBgScene large = four;
    large.hofs = 403u;
    large.vofs = 421u;
    static const Dot LARGE[] = { { 109u, 91u, 0x5094u } };
    const uint32_t wraps = WRONG(&small, SMALL) + WRONG(&large, LARGE);
    // A scroll a dot short, and the second block below where it belongs to the right
    NdsBgScene short_by_one = wide;
    short_by_one.hofs = 99u;
    NdsBgScene below = wide;
    below.size = 2u;
    const bool refused = Refused(&wide, &short_by_one) && Refused(&wide, &below);
    CHECK_TRUE(SUITE, "ndsbg: a text background's map blocks and wrap are GBATEK's", CHECK_NONE,
               blocks == 0u && wraps == 0u && refused,
               "wrong dots: blocks %lu, wrap %lu; refused %d", (unsigned long)blocks,
               (unsigned long)wraps, refused);
}

static void CheckAffine(void) {
    // Tile 3 dot 0: colour 16; column 1, row 1 is tile 21, its dot 1,1 colour 115
    const NdsBgScene identity = Affine(1u, ONE);
    static const Dot IDENTITY[] = { { 0u, 0u, 0x5771u }, { 9u, 9u, 0x22F0u } };
    const NdsBgScene half = Affine(1u, ONE / 2);
    static const Dot HALF[] = { { 18u, 18u, 0x22F0u }, { 19u, 19u, 0x22F0u } };
    // Dot 4,4 takes 8,8: tile 21's first dot, colour 106
    const NdsBgScene twice = Affine(2u, ONE * 2);
    static const Dot TWICE[] = { { 4u, 4u, 0x1C13u } };
    // Dot x, y takes 200 - y, x: colours 141 (200,0), 149 (200,1) and 143 (199,0)
    NdsBgScene turned = Affine(1u, 0);
    turned.pb = -ONE;
    turned.pc = ONE;
    turned.ref_x = 200 * ONE;
    static const Dot TURNED[] = {
        { 0u, 0u, 0x1A52u }, { 1u, 0u, 0x03FAu }, { 0u, 1u, 0x54BCu }
    };
    const uint32_t steps = WRONG(&identity, IDENTITY) + WRONG(&half, HALF) +
                           WRONG(&twice, TWICE) + WRONG(&turned, TURNED);
    // From -2.5, -16.5 by halves: dot 4 is at -0.5, outside, and dot 5 at 0
    NdsBgScene fraction = Affine(1u, ONE / 2);
    fraction.ref_x = -5 * ONE / 2;
    fraction.ref_y = -33 * ONE / 2;
    static const Dot FRACTION[] = {
        { 4u, 33u, BACKDROP }, { 5u, 32u, BACKDROP }, { 5u, 33u, 0x5771u },
        { 6u, 33u, 0x5771u }, { 7u, 33u, 0x74A6u }
    };
    const uint32_t signs = WRONG(&fraction, FRACTION);
    NdsBgScene whole = fraction;
    whole.ref_x = -3 * ONE;
    whole.ref_y = -17 * ONE;
    const bool dropped = Refused(&fraction, &whole);
    // 128x128 from -64, -32: its corners at 64,32 and 191,159, and what lies past them
    NdsBgScene outside = Affine(0u, ONE);
    outside.ref_x = -64 * ONE;
    outside.ref_y = -32 * ONE;
    static const Dot OUTSIDE[] = {
        { 63u, 32u, BACKDROP }, { 64u, 32u, 0x5771u }, { 191u, 159u, 0x03FAu },
        { 192u, 159u, BACKDROP }
    };
    NdsBgScene round = outside;
    round.bit13 = true;
    static const Dot ROUND[] = { { 63u, 32u, 0x326Bu }, { 192u, 159u, 0x2900u } };
    const uint32_t area = WRONG(&outside, OUTSIDE) + WRONG(&round, ROUND);
    const bool overflow = Refused(&outside, &round) && Refused(&round, &outside);
    CHECK_TRUE(SUITE, "ndsbg: an affine background's steps, reference point and overflow bit",
               CHECK_NONE, steps + signs + area == 0u && dropped && overflow,
               "wrong dots: steps %lu, fraction %lu, area %lu; fraction dropped refused %d, "
               "overflow %d",
               (unsigned long)steps, (unsigned long)signs, (unsigned long)area, dropped, overflow);
}

static void CheckExtended(void) {
    // Turned a quarter: dot 0,0 is entry 25,0, tile 28 flipped across, colour 148; dot 80,0 is
    // entry 25,10, tile 358 flipped both ways, colour 70
    const NdsBgScene map = { .kind = NDSBG_MAP16, .bg = 3u, .size = 1u, .char_block = 1u,
                             .screen_block = 1u, .flips = true, .pb = -ONE, .pc = ONE,
                             .ref_x = 200 * ONE };
    static const Dot MAP[] = { { 0u, 0u, 0x66C5u }, { 80u, 0u, 0x009Fu } };
    // Byte x + 11 y
    const NdsBgScene bitmap = { .kind = NDSBG_BITMAP, .bg = 3u, .size = 1u, .screen_block = 1u,
                                .pa = ONE, .pd = ONE };
    static const Dot BITMAP[] = {
        { 0u, 0u, BACKDROP }, { 1u, 0u, 0x2156u }, { 3u, 0u, 0x5BC0u }, { 0u, 1u, 0x4568u }
    };
    // Halfword (i * 0x6255 + 0x3619) & 0x7FFF, bit 15 clear where (x + 3 y) % 7 is 0
    const NdsBgScene direct = { .kind = NDSBG_DIRECT, .bg = 3u, .size = 1u, .pa = ONE,
                                .pd = ONE };
    static const Dot DIRECT[] = {
        { 0u, 0u, BACKDROP }, { 1u, 0u, 0x186Eu }, { 0u, 1u, 0x0B19u }, { 4u, 1u, BACKDROP }
    };
    const uint32_t maps = WRONG(&map, MAP);
    const uint32_t bitmaps = WRONG(&bitmap, BITMAP);
    const uint32_t directs = WRONG(&direct, DIRECT);
    NdsBgScene unflipped = map;
    unflipped.flips = false;
    NdsBgScene shifted = bitmap;
    shifted.ref_x = ONE;
    const bool refused = Refused(&map, &unflipped) && Refused(&bitmap, &shifted);
    CHECK_TRUE(SUITE, "ndsbg: the extended backgrounds' map entries and bitmaps are GBATEK's",
               CHECK_NONE, maps + bitmaps + directs == 0u && refused,
               "wrong dots: 16-bit map %lu, bitmap %lu, direct %lu; refused %d",
               (unsigned long)maps, (unsigned long)bitmaps, (unsigned long)directs, refused);
}

static void CheckPalettes(void) {
    // BG1, slot 1: colours 15 of palette 0 (n 4367) and 20 of palette 1 (n 4628)
    NdsBgScene text = Text(NDSBG_TEXT256);
    text.bg = 1u;
    text.holes = true;
    text.ext_palettes = true;
    static const Dot TEXT[] = {
        { 0u, 0u, 0x3F3Cu }, { 8u, 0u, 0x0645u }, { 121u, 8u, BACKDROP }
    };
    // The 16-bit map on BG3, slot 3: n 12559
    const NdsBgScene map = { .kind = NDSBG_MAP16, .bg = 3u, .size = 1u, .char_block = 1u,
                             .screen_block = 1u, .holes = true, .ext_palettes = true, .pa = ONE,
                             .pd = ONE };
    static const Dot MAP[] = { { 0u, 0u, 0x5F3Cu } };
    // BG0 and BG1 with bit 13: slots 2 and 3, colour 16 (n 8464 and 12560)
    NdsBgScene zero = Text(NDSBG_TEXT256);
    zero.ext_palettes = true;
    zero.bit13 = true;
    NdsBgScene one = zero;
    one.bg = 1u;
    static const Dot ZERO[] = { { 0u, 0u, 0x2C71u } };
    static const Dot ONE_MOVED[] = { { 0u, 0u, 0x7C71u } };
    const uint32_t wrong =
        WRONG(&text, TEXT) + WRONG(&map, MAP) + WRONG(&zero, ZERO) + WRONG(&one, ONE_MOVED);
    // The standard palette in their place, and bit 13 ignored
    NdsBgScene standard = text;
    standard.ext_palettes = false;
    NdsBgScene unmoved = zero;
    unmoved.bit13 = false;
    const bool refused = Refused(&text, &standard) && Refused(&zero, &unmoved);
    CHECK_TRUE(SUITE, "ndsbg: the extended palettes' slots and numbers are GBATEK's", CHECK_NONE,
               wrong == 0u && refused, "wrong dots %lu; refused %d", (unsigned long)wrong,
               refused);
}

void RunReferenceNdsBg(void) {
    CheckRegisters();
    CheckStored();
    CheckText();
    CheckBlocks();
    CheckAffine();
    CheckExtended();
    CheckPalettes();
}
