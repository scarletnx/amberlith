// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The cases of the DS's 3D rendering suite (nds/threed.c, docs/families/Graphics.md#nds3d): what
// each frame draws. source/nds3dref.c says what each dot of it must be.
//
// Colours that get blended differ by multiples of 2, 4 or 8 in each channel, by the alpha they are
// blended with, so that every blend comes out whole; the reference suite holds each scene to that.

#include "nds3dref.h"

#define RGB(r, g, b) ((uint16_t)((r) | ((g) << 5) | ((b) << 10)))
#define WHITE RGB(31u, 31u, 31u)
// Each channel one more than a multiple of 4
#define REAR RGB(5u, 13u, 21u)
#define PINK RGB(29u, 1u, 9u)
#define GREEN RGB(13u, 25u, 1u)
#define BASE RGB(9u, 29u, 1u)
#define FOG RGB(13u, 29u, 5u)
// Each channel 4 more than a multiple of 8, as the eighths palette's are
#define REAR_EIGHTHS RGB(4u, 20u, 12u)

#define FARTHEST 0x7FFFu
#define SOLID 31u
/// The rear plane of one colour, solid and as far as can be.
#define OVER(colour_) .rear = (colour_), .rear_alpha = SOLID, .rear_depth = FARTHEST
#define AT(left_, top_, right_, bottom_) \
    .at = { .left = (left_), .top = (top_), .right = (right_), .bottom = (bottom_) }

// The rectangles most scenes use: one of 128x96, and two of it that overlap from x 96 to 160
#define MIDDLE AT(64u, 48u, 192u, 144u)
#define LEFT AT(32u, 48u, 160u, 144u)
#define RIGHT AT(96u, 48u, 224u, 144u)
// Three columns
#define COLUMN_1 AT(32u, 24u, 80u, 168u)
#define COLUMN_2 AT(104u, 24u, 152u, 168u)
#define COLUMN_3 AT(176u, 24u, 224u, 168u)
// Nearer and farther than z 0, the volume's middle
#define NEAR_Z (-1024)
#define FAR_Z 1024

#define SCENES(array) .scenes = (array), .count = sizeof(array) / sizeof((array)[0])

// ---- the rear plane ----

static const Nds3dScene REAR_SCENES[] = {
    { OVER(RGB(31u, 0u, 1u)) },
    { OVER(RGB(0u, 31u, 2u)) },
    { OVER(RGB(3u, 17u, 28u)) },
};

static const Nds3dScene REAR_CLEAR_SCENES[] = {
    { .rear = REAR, .rear_alpha = 0u, .rear_depth = FARTHEST },
};

static const Nds3dScene REAR_BITMAP_SCENES[] = { { .rear_bitmap = true } };

// Past the bitmap's right edge from x 156 on, and past its lower one from line 166 on
static const Nds3dScene REAR_SCROLL_SCENES[] = {
    { .rear_bitmap = true, .rear_x = 100u, .rear_y = 90u },
};

static const Nds3dScene REAR_BITMAP_DEPTH_SCENES[] = {
    { .rear_bitmap = true,
      .quad_count = 1u,
      .quads = { { MIDDLE, .colour = PINK, .alpha = SOLID, .id = 1u } } },
};

static const Nds3dScene REAR_BITMAP_FOG_SCENES[] = {
    { .rear_bitmap = true, .fog = true, .fog_colour = FOG, .fog_alpha = SOLID, .fog_high = 127u },
};

static const Nds3dScene REAR_DEPTH_SCENES[] = {
    { .rear = REAR,
      .rear_alpha = SOLID,
      .rear_depth = 0u,
      .quad_count = 1u,
      .quads = { { MIDDLE, .colour = PINK, .alpha = SOLID, .id = 1u } } },
    { OVER(REAR),
      .quad_count = 1u,
      .quads = { { MIDDLE, .colour = PINK, .alpha = SOLID, .id = 1u } } },
};

// ---- polygons and depth ----

static const Nds3dScene COLOURS_SCENES[] = {
    { OVER(REAR),
      .quad_count = 6u,
      .quads = {
          { AT(16u, 24u, 64u, 72u), .colour = RGB(31u, 0u, 0u), .alpha = SOLID, .id = 1u },
          { AT(104u, 24u, 152u, 72u), .colour = RGB(0u, 31u, 0u), .alpha = SOLID, .id = 2u },
          { AT(192u, 24u, 240u, 72u), .colour = RGB(0u, 0u, 31u), .alpha = SOLID, .id = 3u },
          { AT(16u, 120u, 64u, 168u), .colour = WHITE, .alpha = SOLID, .id = 4u },
          { AT(104u, 120u, 152u, 168u), .colour = RGB(0u, 0u, 0u), .alpha = SOLID, .id = 5u },
          { AT(192u, 120u, 240u, 168u), .colour = RGB(1u, 18u, 7u), .alpha = SOLID, .id = 6u },
      } },
};

#define NEAR_LEFT { LEFT, .z = NEAR_Z, .colour = PINK, .alpha = SOLID, .id = 1u }
#define FAR_RIGHT { RIGHT, .z = FAR_Z, .colour = GREEN, .alpha = SOLID, .id = 2u }
static const Nds3dScene NEARER_SCENES[] = {
    { OVER(REAR), .quad_count = 2u, .quads = { NEAR_LEFT, FAR_RIGHT } },
    { OVER(REAR), .quad_count = 2u, .quads = { FAR_RIGHT, NEAR_LEFT } },
};

// The left one has the smaller w and the larger z over w
#define SMALL_W { LEFT, .z = 2048, .w = NDS3D_ONE, .colour = PINK, .alpha = SOLID, .id = 1u }
#define SMALL_Z { RIGHT, .z = -2048, .w = 2 * NDS3D_ONE, .colour = GREEN, .alpha = SOLID, .id = 2u }
static const Nds3dScene BUFFERS_SCENES[] = {
    { OVER(REAR), .w_buffer = true, .quad_count = 2u, .quads = { SMALL_W, SMALL_Z } },
    { OVER(REAR), .w_buffer = true, .quad_count = 2u, .quads = { SMALL_Z, SMALL_W } },
    { OVER(REAR), .quad_count = 2u, .quads = { SMALL_W, SMALL_Z } },
    { OVER(REAR), .quad_count = 2u, .quads = { SMALL_Z, SMALL_W } },
};

static const Nds3dScene LESS_SCENES[] = {
    { OVER(REAR),
      .quad_count = 2u,
      .quads = { { LEFT, .colour = PINK, .alpha = SOLID, .id = 1u },
                 { RIGHT, .colour = GREEN, .alpha = SOLID, .id = 2u } } },
};

// All of the same lines, so that no order by height comes in: over the first, one as deep, one
// nearer and one farther
static const Nds3dScene EQUAL_SCENES[] = {
    { OVER(REAR),
      .quad_count = 4u,
      .quads = {
          { AT(16u, 24u, 240u, 168u), .colour = PINK, .alpha = SOLID, .id = 1u },
          { COLUMN_1, .colour = GREEN, .alpha = SOLID, .id = 2u, .equal = true },
          { COLUMN_2, .z = NEAR_Z, .colour = BASE, .alpha = SOLID, .id = 3u, .equal = true },
          { COLUMN_3, .z = FAR_Z, .colour = WHITE, .alpha = SOLID, .id = 4u, .equal = true },
      } },
};

// ---- translucent polygons ----

// Alphas of 7, 15 and 23, so 8, 16 and 24 parts of 32, over the rear plane and a solid polygon
static const Nds3dScene MIXED_SCENES[] = {
    { OVER(REAR),
      .blending = true,
      .quad_count = 4u,
      .quads = {
          { AT(16u, 96u, 240u, 180u), .z = FAR_Z, .colour = BASE, .alpha = SOLID, .id = 1u },
          { COLUMN_1, .colour = PINK, .alpha = 7u, .id = 2u },
          { COLUMN_2, .colour = PINK, .alpha = 15u, .id = 3u },
          { COLUMN_3, .colour = PINK, .alpha = 23u, .id = 4u },
      } },
};

static const Nds3dScene SOLID_FIRST_SCENES[] = {
    { OVER(REAR),
      .blending = true,
      .quad_count = 2u,
      .quads = { { LEFT, .z = NEAR_Z, .colour = PINK, .alpha = 15u, .id = 1u },
                 { RIGHT, .z = FAR_Z, .colour = BASE, .alpha = SOLID, .id = 2u } } },
};

#define THIN_LEFT(id_, ...) { LEFT, .colour = PINK, .alpha = 15u, .id = (id_), __VA_ARGS__ }
#define THIN_RIGHT(id_, ...) { RIGHT, .colour = GREEN, .alpha = 15u, .id = (id_), __VA_ARGS__ }
static const Nds3dScene TWO_IDS_SCENES[] = {
    { OVER(REAR),
      .blending = true,
      .quad_count = 2u,
      .quads = { THIN_LEFT(1u, .z = 0), THIN_RIGHT(2u, .z = NEAR_Z) } },
};

static const Nds3dScene ONE_ID_SCENES[] = {
    { OVER(REAR),
      .blending = true,
      .quad_count = 2u,
      .quads = { THIN_LEFT(1u, .z = 0), THIN_RIGHT(1u, .z = NEAR_Z) } },
};

static const Nds3dScene DEPTH_KEPT_SCENES[] = {
    { OVER(REAR),
      .blending = true,
      .quad_count = 2u,
      .quads = { THIN_LEFT(1u, .z = NEAR_Z, .set_depth = true), THIN_RIGHT(2u, .z = FAR_Z) } },
    { OVER(REAR),
      .blending = true,
      .quad_count = 2u,
      .quads = { THIN_LEFT(1u, .z = NEAR_Z), THIN_RIGHT(2u, .z = FAR_Z) } },
};

static const Nds3dScene BLENDING_OFF_SCENES[] = {
    { OVER(REAR),
      .quad_count = 1u,
      .quads = { { MIDDLE, .colour = PINK, .alpha = 15u, .id = 1u } } },
};

static const Nds3dScene OVER_NOTHING_SCENES[] = {
    { .rear = REAR,
      .rear_alpha = 0u,
      .rear_depth = FARTHEST,
      .blending = true,
      .quad_count = 1u,
      .quads = { { MIDDLE, .colour = PINK, .alpha = 15u, .id = 1u } } },
};

#define THREE_ALPHAS                                              \
    .quad_count = 3u,                                             \
    .quads = { { COLUMN_1, .colour = PINK, .alpha = 15u, .id = 1u }, \
               { COLUMN_2, .colour = GREEN, .alpha = 23u, .id = 2u }, \
               { COLUMN_3, .colour = BASE, .alpha = SOLID, .id = 3u } }
static const Nds3dScene ALPHA_TEST_SCENES[] = {
    { OVER(REAR), .blending = true, .alpha_test = true, .alpha_ref = 14u, THREE_ALPHAS },
    { OVER(REAR), .blending = true, .alpha_test = true, .alpha_ref = 15u, THREE_ALPHAS },
    { OVER(REAR), .blending = true, .alpha_test = true, .alpha_ref = 31u, THREE_ALPHAS },
    { OVER(REAR), .blending = true, .alpha_ref = 31u, THREE_ALPHAS },
};

static const Nds3dScene WIRE_SCENES[] = {
    { OVER(REAR),
      .quad_count = 1u,
      .quads = { { MIDDLE, .colour = PINK, .alpha = 0u, .id = 1u, .rim = true,
                   .rim_colour = PINK } } },
};

// ---- textures ----

/// The scene's first texture, 8x8 texels of 16 by 12 dots.
#define SHOWN                                                                                  \
    .quad_count = 1u,                                                                          \
    .quads = { { MIDDLE, .colour = WHITE, .alpha = SOLID, .id = 1u, .texture = 1u, .across = 8u, \
                 .down = 8u } }
#define TEXTURED(...) OVER(REAR), .texturing = true, SHOWN, .textures = { { __VA_ARGS__ } }

static const Nds3dScene TEXTURE_4_SCENES[] = { { TEXTURED(.format = NDS3D_COLOURS4) } };
static const Nds3dScene TEXTURE_16_SCENES[] = { { TEXTURED(.format = NDS3D_COLOURS16) } };
static const Nds3dScene TEXTURE_256_SCENES[] = { { TEXTURED(.format = NDS3D_COLOURS256) } };
static const Nds3dScene TEXTURE_DIRECT_SCENES[] = { { TEXTURED(.format = NDS3D_DIRECT) } };

// Columns of alpha 0, 4, 9, 13, 18, 22, 27 and 31 with blending off: the alpha test says which is
// which, a reference on each side of each
#define A3I5_ABOVE(reference)                                      \
    { .alpha_test = true, .alpha_ref = (reference), TEXTURED(.format = NDS3D_A3I5) }
static const Nds3dScene TEXTURE_A3I5_SCENES[] = {
    { TEXTURED(.format = NDS3D_A3I5) }, A3I5_ABOVE(3u),  A3I5_ABOVE(4u),  A3I5_ABOVE(8u),
    A3I5_ABOVE(9u),                     A3I5_ABOVE(12u), A3I5_ABOVE(13u), A3I5_ABOVE(17u),
    A3I5_ABOVE(18u),                    A3I5_ABOVE(21u), A3I5_ABOVE(22u), A3I5_ABOVE(26u),
    A3I5_ABOVE(27u),                    A3I5_ABOVE(30u),
};

static const Nds3dScene TEXTURE_A5I3_SCENES[] = {
    { OVER(REAR_EIGHTHS),
      .texturing = true,
      .blending = true,
      .palette = NDS3D_PALETTE_EIGHTHS,
      SHOWN,
      .textures = { { .format = NDS3D_A5I3 } } },
};

// Four blocks, a mode each; the texels 1 KiB into slot 0, so the blocks' halfwords 512 bytes into 1
static const Nds3dScene TEXTURE_BLOCKS_SCENES[] = {
    { OVER(REAR),
      .texturing = true,
      .palette = NDS3D_PALETTE_EIGHTHS,
      SHOWN,
      .textures = { { .format = NDS3D_BLOCKS, .at = 0x400u, .palette = 0x40u } } },
};

static const Nds3dScene CLEAR_0_SCENES[] = {
    { TEXTURED(.format = NDS3D_COLOURS4, .clear_0 = true) },
    { TEXTURED(.format = NDS3D_COLOURS16, .clear_0 = true) },
    { TEXTURED(.format = NDS3D_COLOURS256, .clear_0 = true) },
};

static const Nds3dScene PALETTE_STEPS_SCENES[] = {
    { TEXTURED(.format = NDS3D_COLOURS4, .palette = 8u) },
    { TEXTURED(.format = NDS3D_COLOURS4, .palette = 24u) },
    { TEXTURED(.format = NDS3D_COLOURS16, .palette = 16u) },
    { TEXTURED(.format = NDS3D_COLOURS16, .palette = 0x2010u) },
    { TEXTURED(.format = NDS3D_COLOURS256, .palette = 16u) },
    { TEXTURED(.format = NDS3D_A3I5, .palette = 16u) },
    { OVER(REAR_EIGHTHS),
      .texturing = true,
      .blending = true,
      .palette = NDS3D_PALETTE_EIGHTHS,
      SHOWN,
      .textures = { { .format = NDS3D_A5I3, .palette = 16u } } },
};

// Textures of 8 to 1024 texels in one direction and 8 in the other, a byte a texel, one after
// another in slot 0; each polygon shows the last four texels and, repeated, the first four
#define SIZE_AT(n) ((64u << (n)) - 64u)
#define WIDE_TEXTURE(n)                                                                    \
    { .format = NDS3D_COLOURS256, .size_across = (n), .repeat_s = true, .at = SIZE_AT(n) }
#define TALL_TEXTURE(n)                                                                  \
    { .format = NDS3D_COLOURS256, .size_down = (n), .repeat_t = true, .at = SIZE_AT(n) }
#define WIDE_QUAD(n, left_, top_)                                                                 \
    { AT((left_), (top_), (left_) + 64u, (top_) + 24u), .colour = WHITE, .alpha = SOLID,          \
      .id = (n) + 1u, .texture = (n) + 1u, .s = (int16_t)((8 << (n)) - 4), \
      .across = 8u, .down = 4u }
#define TALL_QUAD(n, left_, top_)                                                                 \
    { AT((left_), (top_), (left_) + 32u, (top_) + 48u), .colour = WHITE, .alpha = SOLID,          \
      .id = (n) + 1u, .texture = (n) + 1u, .t = (int16_t)((8 << (n)) - 4), \
      .across = 4u, .down = 8u }

static const Nds3dScene SIZES_S_SCENES[] = {
    { OVER(REAR),
      .texturing = true,
      .quad_count = 8u,
      .quads = { WIDE_QUAD(0, 32u, 12u), WIDE_QUAD(1, 160u, 12u), WIDE_QUAD(2, 32u, 60u),
                 WIDE_QUAD(3, 160u, 60u), WIDE_QUAD(4, 32u, 108u), WIDE_QUAD(5, 160u, 108u),
                 WIDE_QUAD(6, 32u, 156u), WIDE_QUAD(7, 160u, 156u) },
      .textures = { WIDE_TEXTURE(0), WIDE_TEXTURE(1), WIDE_TEXTURE(2), WIDE_TEXTURE(3),
                    WIDE_TEXTURE(4), WIDE_TEXTURE(5), WIDE_TEXTURE(6), WIDE_TEXTURE(7) } },
};

static const Nds3dScene SIZES_T_SCENES[] = {
    { OVER(REAR),
      .texturing = true,
      .quad_count = 8u,
      .quads = { TALL_QUAD(0, 16u, 24u), TALL_QUAD(1, 80u, 24u), TALL_QUAD(2, 144u, 24u),
                 TALL_QUAD(3, 208u, 24u), TALL_QUAD(4, 16u, 120u), TALL_QUAD(5, 80u, 120u),
                 TALL_QUAD(6, 144u, 120u), TALL_QUAD(7, 208u, 120u) },
      .textures = { TALL_TEXTURE(0), TALL_TEXTURE(1), TALL_TEXTURE(2), TALL_TEXTURE(3),
                    TALL_TEXTURE(4), TALL_TEXTURE(5), TALL_TEXTURE(6), TALL_TEXTURE(7) } },
};

/// An 8x8 texture from texel -8, -8 to 16, 16, a texel 8 by 6 dots.
#define AROUND(...)                                                                               \
    { OVER(REAR),                                                                                 \
      .texturing = true,                                                                          \
      .quad_count = 1u,                                                                           \
      .quads = { { AT(32u, 24u, 224u, 168u), .colour = WHITE, .alpha = SOLID, .id = 1u,           \
                   .texture = 1u, .s = -8, .t = -8, .across = 24u, .down = 24u } },               \
      .textures = { { .format = NDS3D_COLOURS256, __VA_ARGS__ } } }

static const Nds3dScene CLAMP_SCENES[] = { AROUND(.repeat_s = false) };
static const Nds3dScene REPEAT_SCENES[] = { AROUND(.repeat_s = true, .repeat_t = true) };
static const Nds3dScene FLIP_SCENES[] = {
    AROUND(.repeat_s = true, .repeat_t = true, .flip_s = true, .flip_t = true),
};
static const Nds3dScene ONE_WAY_SCENES[] = {
    AROUND(.repeat_s = true),
    AROUND(.repeat_t = true),
    AROUND(.repeat_s = true, .repeat_t = true, .flip_s = true),
    AROUND(.repeat_s = true, .repeat_t = true, .flip_t = true),
};

// ---- the texture blending modes ----

/// An 8x8 texture of one colour, solid.
#define ONE_COLOUR(colour_, n) \
    { .format = NDS3D_DIRECT, .filled = true, .fill = 0x8000u | (colour_), .at = 128u * (n) }
/// A column of the scene's texture @p n, its texels as wide as they come.
#define PAINTED(column, n, colour_, alpha_, mode_)                                        \
    { column, .colour = (colour_), .alpha = (alpha_), .mode = (mode_), .id = (n),         \
      .texture = (n), .across = 1u, .down = 1u }

static const Nds3dScene MODULATION_SCENES[] = {
    { OVER(REAR),
      .texturing = true,
      .quad_count = 3u,
      .quads = { PAINTED(COLUMN_1, 1u, RGB(19u, 27u, 19u), SOLID, NDS3D_MODULATE),
                 PAINTED(COLUMN_2, 2u, RGB(26u, 18u, 27u), SOLID, NDS3D_MODULATE),
                 PAINTED(COLUMN_3, 3u, RGB(21u, 20u, 23u), SOLID, NDS3D_MODULATE) },
      .textures = { ONE_COLOUR(RGB(12u, 20u, 28u), 0u), ONE_COLOUR(RGB(16u, 8u, 13u), 1u),
                    ONE_COLOUR(RGB(21u, 10u, 5u), 2u) } },
};

/// An 8x8 texture of alpha @p alpha_ and colour @p number of its palette.
#define ONE_ALPHA(alpha_, number, n) \
    { .format = NDS3D_A5I3, .filled = true, .fill = ((alpha_) << 3) | (number), .at = 64u * (n) }
#define ALPHA_11_BY_11                                                                 \
    .quad_count = 1u, .quads = { PAINTED(MIDDLE, 1u, WHITE, 11u, NDS3D_MODULATE) },    \
    .textures = { ONE_ALPHA(11u, 3u, 0u) }
static const Nds3dScene MODULATED_ALPHA_SCENES[] = {
    { OVER(REAR), .texturing = true, .alpha_test = true, .alpha_ref = 3u, ALPHA_11_BY_11 },
    { OVER(REAR), .texturing = true, .alpha_test = true, .alpha_ref = 4u, ALPHA_11_BY_11 },
};

// GBATEK's formula takes the alpha as 6 bits, its exceptions as 5: with these colours alpha 15 of
// 31 and 31 of 63 mix the same
#define DECAL_COLOUR RGB(24u, 28u, 2u)
static const Nds3dScene DECALS_SCENES[] = {
    { OVER(REAR),
      .texturing = true,
      .palette = NDS3D_PALETTE_EIGHTHS,
      .quad_count = 3u,
      .quads = { PAINTED(COLUMN_1, 1u, DECAL_COLOUR, SOLID, NDS3D_DECAL),
                 PAINTED(COLUMN_2, 2u, DECAL_COLOUR, SOLID, NDS3D_DECAL),
                 PAINTED(COLUMN_3, 3u, DECAL_COLOUR, SOLID, NDS3D_DECAL) },
      .textures = { ONE_ALPHA(0u, 1u, 0u), ONE_ALPHA(15u, 1u, 1u), ONE_ALPHA(31u, 1u, 2u) } },
};

// The vertices' red is the table's index, 3, 17 and 13; their green and blue nothing
#define SHADED                                                                              \
    OVER(REAR), .texturing = true, .quad_count = 3u,                                        \
    .quads = { PAINTED(COLUMN_1, 1u, RGB(3u, 9u, 30u), SOLID, NDS3D_SHADE),                 \
               PAINTED(COLUMN_2, 2u, RGB(17u, 2u, 11u), SOLID, NDS3D_SHADE),                \
               PAINTED(COLUMN_3, 3u, RGB(13u, 27u, 6u), SOLID, NDS3D_SHADE) }
static const Nds3dScene TOON_SCENES[] = {
    { SHADED,
      .textures = { ONE_COLOUR(WHITE, 0u), ONE_COLOUR(WHITE, 1u),
                    ONE_COLOUR(RGB(16u, 20u, 21u), 2u) } },
};
// Whether the texture is multiplied by the table's colour, as GBATEK has it, or by the vertices'
// red is a question for a console: the table's red is its index, so there both are the same, and
// with this index both take green and blue past white
#define LIT RGB(13u, 27u, 6u)
static const Nds3dScene HIGHLIGHT_SCENES[] = {
    { OVER(REAR),
      .texturing = true,
      .highlight = true,
      .quad_count = 3u,
      .quads = { PAINTED(COLUMN_1, 1u, LIT, SOLID, NDS3D_SHADE),
                 PAINTED(COLUMN_2, 2u, LIT, SOLID, NDS3D_SHADE),
                 PAINTED(COLUMN_3, 3u, LIT, SOLID, NDS3D_SHADE) },
      .textures = { ONE_COLOUR(RGB(3u, 31u, 31u), 0u), ONE_COLOUR(RGB(10u, 31u, 31u), 1u),
                    ONE_COLOUR(RGB(21u, 31u, 31u), 2u) } },
};

// ---- fog ----

/// Fog of one colour; the table @p low before entry @p from and @p high from there on.
#define FOGGED(from, low, high)                                                                 \
    .rear = REAR, .rear_alpha = SOLID, .fog = true, .fog_colour = FOG, .fog_alpha = SOLID,      \
    .fog_from = (from), .fog_low = (low), .fog_high = (high)

static const Nds3dScene FOG_MIX_SCENES[] = {
    { FOGGED(0u, 0u, 0u), .rear_fog = true, .rear_depth = FARTHEST },
    { FOGGED(0u, 0u, 32u), .rear_fog = true, .rear_depth = FARTHEST },
    { FOGGED(0u, 0u, 64u), .rear_fog = true, .rear_depth = FARTHEST },
    { FOGGED(0u, 0u, 127u), .rear_fog = true, .rear_depth = FARTHEST },
};

#define FOG_TWICE                                                                     \
    .rear_depth = FARTHEST, .quad_count = 2u,                                         \
    .quads = { { COLUMN_1, .colour = PINK, .alpha = SOLID, .id = 1u, .fog = true },   \
               { COLUMN_3, .colour = GREEN, .alpha = SOLID, .id = 2u } }
static const Nds3dScene FOG_FLAGS_SCENES[] = {
    { FOGGED(0u, 0u, 127u), .rear_fog = true, FOG_TWICE },
    { FOGGED(0u, 0u, 127u), FOG_TWICE },
};

#define FOG_THIN                                                                    \
    .rear_depth = FARTHEST, .blending = true, .quad_count = 2u,                     \
    .quads = { { COLUMN_1, .colour = PINK, .alpha = 15u, .id = 1u, .fog = true },   \
               { COLUMN_3, .colour = GREEN, .alpha = 15u, .id = 2u } }
static const Nds3dScene FOG_TRANSLUCENT_SCENES[] = {
    { FOGGED(0u, 0u, 127u), .rear_fog = true, FOG_THIN },
    { FOGGED(0u, 0u, 127u), FOG_THIN },
};

// No fog up to entry 15's boundary and all of it from entry 16's on: the rear plane 16 short of the
// first and 16 past the second
#define FOG_STEPS(shift, offset, depth)                                              \
    { FOGGED(16u, 0u, 127u), .rear_fog = true, .fog_shift = (shift), .fog_offset = (offset), \
      .rear_depth = (depth) }
static const Nds3dScene FOG_STEPS_SCENES[] = {
    // 400h a step from 1000h: 5000h and 5400h
    FOG_STEPS(0u, 0x1000u, 0x4FF0u),
    FOG_STEPS(0u, 0x1000u, 0x5410u),
    // 100h a step from 0: 1000h and 1100h
    FOG_STEPS(2u, 0u, 0x0FF0u),
    FOG_STEPS(2u, 0u, 0x1110u),
    // 40h a step from 2000h: 2400h and 2440h
    FOG_STEPS(4u, 0x2000u, 0x23F0u),
    FOG_STEPS(4u, 0x2000u, 0x2450u),
};

// 32 at 5000h and 96 at 5400h: 48 a quarter of the way and 64 half way
#define FOG_BETWEEN(depth) \
    { FOGGED(16u, 32u, 96u), .rear_fog = true, .fog_offset = 0x1000u, .rear_depth = (depth) }
static const Nds3dScene FOG_BETWEEN_SCENES[] = { FOG_BETWEEN(0x5100u), FOG_BETWEEN(0x5200u) };

static const Nds3dScene FOG_ALPHA_SCENES[] = {
    { FOGGED(0u, 0u, 127u), .rear_fog = true, .rear_depth = FARTHEST, .fog_alpha_only = true },
    { OVER(REAR), .rear_fog = true, .fog = true, .fog_alpha_only = true, .fog_colour = FOG,
      .fog_alpha = 0u, .fog_high = 127u },
};

// ---- edge marking and shadows ----

// Nds3dEdgeColour's 1 and 2, for IDs 8 to 15 and 16 to 23
#define EDGE_1 RGB(28u, 5u, 12u)
#define EDGE_2 RGB(25u, 8u, 19u)
static const Nds3dScene EDGES_SCENES[] = {
    { OVER(REAR),
      .edges = true,
      .quad_count = 2u,
      .quads = { { COLUMN_1, .colour = PINK, .alpha = SOLID, .id = 8u, .rim = true,
                   .rim_colour = EDGE_1 },
                 { COLUMN_3, .colour = GREEN, .alpha = SOLID, .id = 23u, .rim = true,
                   .rim_colour = EDGE_2 } } },
};

static const Nds3dScene SEAM_SCENES[] = {
    { OVER(REAR),
      .edges = true,
      .seam = 128u,
      .quad_count = 2u,
      .quads = { { AT(48u, 48u, 128u, 144u), .colour = PINK, .alpha = SOLID, .id = 9u },
                 { AT(128u, 48u, 208u, 144u), .colour = GREEN, .alpha = SOLID, .id = 9u } } },
};

// Four solid polygons: behind the volume, inside it, before it, and inside it with the shadow's ID.
// The volume is its back and its front, its sides being edge on
#define SHADOW_BACK 1024
#define SHADOW_FRONT (-2048)
static const Nds3dScene SHADOWS_SCENES[] = {
    { OVER(REAR),
      .blending = true,
      .quad_count = 6u,
      .quads = {
          { AT(16u, 24u, 64u, 168u), .z = 2048, .colour = PINK, .alpha = SOLID, .id = 8u },
          { AT(72u, 24u, 120u, 168u), .colour = GREEN, .alpha = SOLID, .id = 9u },
          { AT(136u, 24u, 184u, 168u), .z = -3072, .colour = BASE, .alpha = SOLID, .id = 10u },
          { AT(192u, 24u, 240u, 168u), .colour = FOG, .alpha = SOLID, .id = 1u },
          { AT(8u, 48u, 248u, 144u), .z = SHADOW_BACK, .colour = RGB(1u, 5u, 3u), .alpha = 15u,
            .mode = NDS3D_SHADOW, .id = 0u, .back = true },
          { AT(8u, 48u, 248u, 144u), .z = SHADOW_FRONT, .colour = RGB(1u, 5u, 3u), .alpha = 15u,
            .mode = NDS3D_SHADOW, .id = 1u },
      } },
};

// ---- the same list again ----

#define TWO_PLAIN { OVER(REAR), .quad_count = 2u, .quads = { NEAR_LEFT, FAR_RIGHT } }
static const Nds3dScene AGAIN_SCENES[] = { TWO_PLAIN, TWO_PLAIN, TWO_PLAIN, TWO_PLAIN };

#define ONE_PLAIN .quad_count = 1u, .quads = { NEAR_LEFT }
static const Nds3dScene TEXTURE_AFTER_SCENES[] = {
    { TEXTURED(.format = NDS3D_COLOURS16) },
    { TEXTURED(.format = NDS3D_COLOURS16, .seed = 6u) },
};

static const Nds3dScene PALETTE_AFTER_SCENES[] = {
    { TEXTURED(.format = NDS3D_COLOURS16) },
    { .palette = NDS3D_PALETTE_SECOND, TEXTURED(.format = NDS3D_COLOURS16) },
};

static const Nds3dCase CASES[NDS3D_CASES] = {
    [NDS3D_REAR] = { .name = "the rear plane shows CLEAR_COLOR's colour on every dot",
                     SCENES(REAR_SCENES) },
    [NDS3D_REAR_CLEAR] = { .name = "a rear plane of alpha 0 is transparent on every dot",
                           SCENES(REAR_CLEAR_SCENES) },
    [NDS3D_REAR_BITMAP] = { .name = "a rear plane from a bitmap shows texture slot 2 dot for dot, "
                                    "transparent where bit 15 is clear",
                            SCENES(REAR_BITMAP_SCENES) },
    [NDS3D_REAR_SCROLL] = { .name = "CLRIMAGE_OFFSET scrolls the rear plane's bitmap, which wraps "
                                    "at its right and lower edges",
                            SCENES(REAR_SCROLL_SCENES) },
    [NDS3D_REAR_BITMAP_DEPTH] = { .name = "a rear plane's depth bitmap in texture slot 3 hides the "
                                          "polygon's dots that are farther",
                                  SCENES(REAR_BITMAP_DEPTH_SCENES) },
    [NDS3D_REAR_BITMAP_FOG] = { .name = "bit 15 of the rear plane's depth bitmap says which dots "
                                        "take fog",
                                SCENES(REAR_BITMAP_FOG_SCENES) },
    [NDS3D_REAR_DEPTH] = { .name = "a polygon farther than CLEAR_DEPTH is hidden by the rear plane",
                           SCENES(REAR_DEPTH_SCENES) },
    [NDS3D_COLOURS] = { .name = "a polygon without a texture shows its vertices' colour",
                        SCENES(COLOURS_SCENES) },
    [NDS3D_NEARER] = { .name = "of two solid polygons the nearer shows, whichever comes first",
                       SCENES(NEARER_SCENES) },
    [NDS3D_BUFFERS] = { .name = "SWAP_BUFFERS's bit 1 puts the polygon of smaller w in front, and "
                                "without it the one of smaller z",
                        SCENES(BUFFERS_SCENES) },
    [NDS3D_LESS] = { .name = "with the less depth test a polygon does not cover one of its own "
                             "depth",
                     SCENES(LESS_SCENES) },
    [NDS3D_EQUAL] = { .name = "with the equal depth test a polygon covers one of its own depth, "
                              "and no nearer or farther one",
                      SCENES(EQUAL_SCENES) },
    [NDS3D_MIXED] = { .name = "a translucent polygon is mixed with what is behind it, alpha + 1 "
                              "parts of 32",
                      SCENES(MIXED_SCENES) },
    [NDS3D_SOLID_FIRST] = { .name = "a translucent polygon is drawn after the solid ones that come "
                                    "later in the list",
                            SCENES(SOLID_FIRST_SCENES) },
    [NDS3D_TWO_IDS] = { .name = "two translucent polygons of different IDs are both mixed where "
                                "they overlap",
                        SCENES(TWO_IDS_SCENES) },
    [NDS3D_ONE_ID] = { .name = "of two translucent polygons of one ID only the first is mixed "
                               "where they overlap",
                       SCENES(ONE_ID_SCENES) },
    [NDS3D_DEPTH_KEPT] = { .name = "a translucent polygon hides a farther one only when its bit 11 "
                                   "sets the depth",
                           SCENES(DEPTH_KEPT_SCENES) },
    [NDS3D_BLENDING_OFF] = { .name = "with alpha blending off a translucent polygon shows its own "
                                     "colour",
                             SCENES(BLENDING_OFF_SCENES) },
    [NDS3D_OVER_NOTHING] = { .name = "over a rear plane of alpha 0 a translucent polygon is not "
                                     "mixed",
                             SCENES(OVER_NOTHING_SCENES) },
    [NDS3D_ALPHA_TEST] = { .name = "the alpha test draws only alphas greater than ALPHA_TEST_REF, "
                                   "31 hiding solid polygons too",
                           SCENES(ALPHA_TEST_SCENES) },
    [NDS3D_WIRE] = { .name = "a polygon of alpha 0 shows its edges alone",
                     SCENES(WIRE_SCENES) },
    [NDS3D_TEXTURE_4] = { .name = "a 4-colour texture has 2 bits a texel, the first in the low "
                                  "bits",
                          SCENES(TEXTURE_4_SCENES) },
    [NDS3D_TEXTURE_16] = { .name = "a 16-colour texture has 4 bits a texel, the first in the low "
                                   "bits",
                           SCENES(TEXTURE_16_SCENES) },
    [NDS3D_TEXTURE_256] = { .name = "a 256-colour texture has a byte a texel",
                            SCENES(TEXTURE_256_SCENES) },
    [NDS3D_TEXTURE_DIRECT] = { .name = "a direct-colour texture has a halfword a texel, "
                                       "transparent where bit 15 is clear",
                               SCENES(TEXTURE_DIRECT_SCENES) },
    [NDS3D_TEXTURE_A3I5] = { .name = "an A3I5 texel has 5 bits of colour and 3 of alpha, widened "
                                     "to alpha * 4 + alpha / 2",
                             SCENES(TEXTURE_A3I5_SCENES) },
    [NDS3D_TEXTURE_A5I3] = { .name = "an A5I3 texel has 3 bits of colour and 5 of alpha, which "
                                     "mixes it with what is behind",
                             SCENES(TEXTURE_A5I3_SCENES) },
    [NDS3D_TEXTURE_BLOCKS] = { .name = "a 4x4 compressed texture's blocks take their palette "
                                       "offset and one of four modes from slot 1",
                               SCENES(TEXTURE_BLOCKS_SCENES) },
    [NDS3D_CLEAR_0] = { .name = "TEXIMAGE_PARAM's bit 29 makes colour 0 of a 4, 16 or 256-colour "
                                "texture transparent",
                        SCENES(CLEAR_0_SCENES) },
    [NDS3D_PALETTE_STEPS] = { .name = "PLTT_BASE counts 8 bytes a step for a 4-colour texture and "
                                      "16 for the others",
                              SCENES(PALETTE_STEPS_SCENES) },
    [NDS3D_SIZES_S] = { .name = "a texture is 8 to 1024 texels across by its S size",
                        SCENES(SIZES_S_SCENES) },
    [NDS3D_SIZES_T] = { .name = "a texture is 8 to 1024 texels down by its T size",
                        SCENES(SIZES_T_SCENES) },
    [NDS3D_CLAMP] = { .name = "a texture without repeat goes on with the texels at its edges",
                      SCENES(CLAMP_SCENES) },
    [NDS3D_REPEAT] = { .name = "a texture with repeat starts again past each edge",
                       SCENES(REPEAT_SCENES) },
    [NDS3D_FLIP] = { .name = "a texture with repeat and flip is mirrored every second time",
                     SCENES(FLIP_SCENES) },
    [NDS3D_ONE_WAY] = { .name = "repeat and flip each have a bit for S and one for T",
                        SCENES(ONE_WAY_SCENES) },
    [NDS3D_MODULATION] = { .name = "modulation multiplies the texture's colour with the vertices'",
                           SCENES(MODULATION_SCENES) },
    [NDS3D_MODULATED_ALPHA] = { .name = "modulation multiplies the texture's alpha with the "
                                        "polygon's",
                                SCENES(MODULATED_ALPHA_SCENES) },
    [NDS3D_DECALS] = { .name = "a decal mixes the texture over the vertices' colour by the "
                               "texture's alpha, and stays solid",
                       SCENES(DECALS_SCENES) },
    [NDS3D_TOON] = { .name = "toon shading multiplies the texture with the toon table's colour at "
                             "the vertices' red",
                     SCENES(TOON_SCENES) },
    [NDS3D_HIGHLIGHT] = { .name = "highlight shading adds the toon table's colour to that product, "
                                  "up to white",
                          SCENES(HIGHLIGHT_SCENES) },
    [NDS3D_FOG_MIX] = { .name = "fog mixes its colour in by 128ths of its density, 127 being all "
                                "of it",
                        SCENES(FOG_MIX_SCENES) },
    [NDS3D_FOG_FLAGS] = { .name = "a solid polygon takes fog by its own bit 15, and the rear plane "
                                  "by CLEAR_COLOR's",
                          SCENES(FOG_FLAGS_SCENES) },
    [NDS3D_FOG_TRANSLUCENT] = { .name = "a translucent polygon takes fog only where both it and "
                                        "what is behind have it on",
                                SCENES(FOG_TRANSLUCENT_SCENES) },
    [NDS3D_FOG_STEPS] = { .name = "the fog table's entries lie FOG_OFFSET and 400h shifted by "
                                  "FOG_SHIFT a step apart",
                          SCENES(FOG_STEPS_SCENES) },
    [NDS3D_FOG_BETWEEN] = { .name = "between two entries of the fog table the density goes in a "
                                    "straight line",
                            SCENES(FOG_BETWEEN_SCENES) },
    [NDS3D_FOG_ALPHA] = { .name = "alpha-only fog changes the alpha and leaves the colour",
                          SCENES(FOG_ALPHA_SCENES) },
    [NDS3D_EDGES] = { .name = "edge marking draws a solid polygon's edges in the colour of its ID "
                              "by eights",
                      SCENES(EDGES_SCENES) },
    [NDS3D_SEAM] = { .name = "edge marking draws no edge between two polygons of one ID",
                     SCENES(SEAM_SCENES) },
    [NDS3D_SHADOWS] = { .name = "a shadow volume darkens only what is inside it and has another "
                                "ID than the shadow",
                        SCENES(SHADOWS_SCENES) },
    [NDS3D_AGAIN] = { .name = "a list drawn once stays on the screen in the frames after it",
                      SCENES(AGAIN_SCENES), .once = true },
    [NDS3D_TEXTURE_AFTER] = { .name = "a texture written after the last SWAP_BUFFERS shows in the "
                                      "next frame",
                              SCENES(TEXTURE_AFTER_SCENES), .once = true },
    [NDS3D_PALETTE_AFTER] = { .name = "a texture palette written after the last SWAP_BUFFERS shows "
                                      "in the next frame",
                              SCENES(PALETTE_AFTER_SCENES), .once = true },
};

const Nds3dCase *Nds3dCaseOf(Nds3dCaseId id) {
    return &CASES[id];
}
