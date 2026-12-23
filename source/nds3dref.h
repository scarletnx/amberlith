// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ndscaptureref.h"

#ifdef __cplusplus
extern "C" {
#endif

/// The model of the DS's 3D rendering suite (nds/threed.c, docs/families/Graphics.md#nds3d): frames
/// of axis-aligned rectangles over the rear plane, each described by a scene, and what GBATEK's "DS
/// 3D" pages say each dot of the 3D screen then is. The suite's cases are here too, so the host
/// holds them to the model's own rules. Pure functions and constant tables.

/// A coordinate of 1.0, in the 12 fractional bits of a vertex.
#define NDS3D_ONE 4096
#define NDS3D_QUADS 8u
#define NDS3D_TEXTURES 8u
/// Entries of 16 bits in the texture palette's four slots, bank E.
#define NDS3D_PALETTE_ENTRIES 32768u
/// The rear plane's bitmaps, 256 by 256 halfwords each.
#define NDS3D_REAR_DOTS 65536u

/// POLYGON_ATTR's mode, bits 4 and 5.
typedef enum {
    NDS3D_MODULATE = 0,
    NDS3D_DECAL = 1,
    /// Toon or highlight shading, as DISP3DCNT says.
    NDS3D_SHADE = 2,
    NDS3D_SHADOW = 3,
} Nds3dMode;

/// TEXIMAGE_PARAM's format, bits 26 to 28.
typedef enum {
    NDS3D_NO_TEXTURE = 0,
    NDS3D_A3I5 = 1,
    NDS3D_COLOURS4 = 2,
    NDS3D_COLOURS16 = 3,
    NDS3D_COLOURS256 = 4,
    NDS3D_BLOCKS = 5,
    NDS3D_A5I3 = 6,
    NDS3D_DIRECT = 7,
} Nds3dFormat;

/// What the texture palette holds.
typedef enum {
    /// Every entry a colour of its own; the second gives every entry another one.
    NDS3D_PALETTE_UNIQUE = 0,
    NDS3D_PALETTE_SECOND = 1,
    /// Channels of 4, 12, 20 and 28 alone, so that halves and eighths of two come out whole.
    NDS3D_PALETTE_EIGHTHS = 2,
} Nds3dPalette;

typedef struct {
    Nds3dFormat format;
    /// 8 << n texels across and down.
    uint8_t size_across;
    uint8_t size_down;
    bool repeat_s;
    bool repeat_t;
    bool flip_s;
    bool flip_t;
    /// Colour 0 of a 4, 16 or 256-colour texture is transparent.
    bool clear_0;
    /// Every texel is @p fill, instead of the pattern that @p seed moves.
    bool filled;
    uint16_t fill;
    uint8_t seed;
    /// Where the texels start in slot 0, and the palette in the palette slots, in bytes.
    uint32_t at;
    uint32_t palette;
} Nds3dTexture;

/// One polygon: a rectangle of dots facing the screen, its z and w the same all over.
typedef struct {
    /// Its lines are multiples of 3, which come out whole in 4096ths of the view volume.
    NdsCaptureRect at;
    /// z after the division by w, -4096 (near) to 4096 (far); w in 4096ths, 0 for 1.0.
    int32_t z;
    int32_t w;
    uint16_t colour;
    /// 0 wire frame, 1 to 30 translucent, 31 solid.
    uint8_t alpha;
    uint8_t mode;
    uint8_t id;
    bool set_depth;
    bool equal;
    bool fog;
    /// Its back faces the screen, and only backs are drawn: a shadow volume's mask.
    bool back;
    /// The scene's texture, 1 for the first, 0 for none; the texel at the upper left corner, and
    /// how many texels the polygon shows across and down.
    uint8_t texture;
    int16_t s;
    int16_t t;
    uint8_t across;
    uint8_t down;
    /// Its edges have to be seen in this colour: a wire frame's or an edge mark's.
    bool rim;
    uint16_t rim_colour;
} Nds3dQuad;

/// One frame.
typedef struct {
    // DISP3DCNT
    bool texturing;
    bool highlight;
    bool alpha_test;
    bool blending;
    bool edges;
    bool fog_alpha_only;
    bool fog;
    uint8_t fog_shift;
    /// The rear plane from the bitmaps in texture slots 2 and 3, instead of the registers.
    bool rear_bitmap;
    /// SWAP_BUFFERS's bit 1.
    bool w_buffer;
    // CLEAR_COLOR, CLEAR_DEPTH and CLRIMAGE_OFFSET
    uint16_t rear;
    uint8_t rear_alpha;
    uint8_t rear_id;
    bool rear_fog;
    uint16_t rear_depth;
    uint8_t rear_x;
    uint8_t rear_y;
    uint8_t alpha_ref;
    uint16_t fog_colour;
    uint8_t fog_alpha;
    uint16_t fog_offset;
    /// The fog table: @p fog_low in the entries before @p fog_from, @p fog_high from there on.
    uint8_t fog_from;
    uint8_t fog_low;
    uint8_t fog_high;
    Nds3dPalette palette;
    uint32_t quad_count;
    /// Polygons 0 and 1 meet at this x, and no dot there may be of a third colour; 0 for no check.
    uint32_t seam;
    Nds3dQuad quads[NDS3D_QUADS];
    Nds3dTexture textures[NDS3D_TEXTURES];
} Nds3dScene;

// ---- the cases ----

typedef enum {
    NDS3D_REAR,
    NDS3D_REAR_CLEAR,
    NDS3D_REAR_BITMAP,
    NDS3D_REAR_SCROLL,
    NDS3D_REAR_BITMAP_DEPTH,
    NDS3D_REAR_BITMAP_FOG,
    NDS3D_REAR_DEPTH,
    NDS3D_COLOURS,
    NDS3D_NEARER,
    NDS3D_BUFFERS,
    NDS3D_LESS,
    NDS3D_EQUAL,
    NDS3D_MIXED,
    NDS3D_SOLID_FIRST,
    NDS3D_TWO_IDS,
    NDS3D_ONE_ID,
    NDS3D_DEPTH_KEPT,
    NDS3D_BLENDING_OFF,
    NDS3D_OVER_NOTHING,
    NDS3D_ALPHA_TEST,
    NDS3D_WIRE,
    NDS3D_TEXTURE_4,
    NDS3D_TEXTURE_16,
    NDS3D_TEXTURE_256,
    NDS3D_TEXTURE_DIRECT,
    NDS3D_TEXTURE_A3I5,
    NDS3D_TEXTURE_A5I3,
    NDS3D_TEXTURE_BLOCKS,
    NDS3D_CLEAR_0,
    NDS3D_PALETTE_STEPS,
    NDS3D_SIZES_S,
    NDS3D_SIZES_T,
    NDS3D_CLAMP,
    NDS3D_REPEAT,
    NDS3D_FLIP,
    NDS3D_ONE_WAY,
    NDS3D_MODULATION,
    NDS3D_MODULATED_ALPHA,
    NDS3D_DECALS,
    NDS3D_TOON,
    NDS3D_HIGHLIGHT,
    NDS3D_FOG_MIX,
    NDS3D_FOG_FLAGS,
    NDS3D_FOG_TRANSLUCENT,
    NDS3D_FOG_STEPS,
    NDS3D_FOG_BETWEEN,
    NDS3D_FOG_ALPHA,
    NDS3D_EDGES,
    NDS3D_SEAM,
    NDS3D_SHADOWS,
    NDS3D_AGAIN,
    NDS3D_TEXTURE_AFTER,
    NDS3D_PALETTE_AFTER,
    NDS3D_CASES,
} Nds3dCaseId;

typedef struct {
    const char *name;
    const Nds3dScene *scenes;
    uint32_t count;
    /// Only the first scene is drawn. Each next one, its polygons the same, writes the texture
    /// memory and the rendering registers alone, with no command and no SWAP_BUFFERS.
    bool once;
} Nds3dCase;

/// Case @p id, from source/nds3dscenes.c.
const Nds3dCase *Nds3dCaseOf(Nds3dCaseId id);

// ---- what the suite stores ----

/// Halfword @p index of a texture's texels, and how many there are; the halfword slot 1 has for
/// block @p block of a 4x4 compressed texture, and how many blocks, 0 for the other formats.
uint16_t Nds3dTextureHalf(const Nds3dTexture *texture, uint32_t index);
uint32_t Nds3dTextureHalves(const Nds3dTexture *texture);
uint16_t Nds3dBlockHalf(uint32_t block);
uint32_t Nds3dBlocks(const Nds3dTexture *texture);
/// Entry @p n of the texture palette's slots, and how many a texture can name past its base.
uint16_t Nds3dPaletteColour(Nds3dPalette palette, uint32_t n);
uint32_t Nds3dPaletteEntries(const Nds3dTexture *texture);
/// The toon table's colour @p n of 32, and the edge colours' @p n of 8.
uint16_t Nds3dToonColour(uint32_t n);
uint16_t Nds3dEdgeColour(uint32_t n);
/// Dot @p x, @p y of the rear plane's bitmaps: the colour with its alpha bit; the depth, 7FFFh on
/// the left half and 0 on the right, with its fog bit, set on every second 16 lines.
uint16_t Nds3dRearColour(uint32_t x, uint32_t y);
uint16_t Nds3dRearDepth(uint32_t x, uint32_t y);
/// Entry @p n of the fog table.
uint8_t Nds3dFogDensity(const Nds3dScene *scene, uint32_t n);

// ---- the registers ----

uint16_t Nds3dDisplayControl(const Nds3dScene *scene);
uint32_t Nds3dClearColour(const Nds3dScene *scene);
/// Bit 0, translucent polygons in the order given, always set.
uint32_t Nds3dSwap(const Nds3dScene *scene);
uint32_t Nds3dPolygonAttr(const Nds3dQuad *quad);
uint32_t Nds3dTexImage(const Nds3dTexture *texture);
uint32_t Nds3dPaletteBase(const Nds3dTexture *texture);

// ---- what the 3D screen shows ----

/// What GBATEK leaves open in the arithmetic: a quotient's remainder dropped or rounded up, and the
/// blends in the 6 bits of the textures' formulas or in 5. No judged dot may depend on either.
#define NDS3D_ROUND_UP 1u
#define NDS3D_BLEND_5 2u

typedef struct {
    /// False within NDSCAPTURE_EDGE dots of a polygon's edge or of the line between two texels.
    bool judged;
    /// 0 to 31. Between the two GBATEK does not say what bit the capture gives.
    uint8_t alpha;
    uint16_t colour;
} Nds3dDot;

/// Dot @p x, @p y of the 3D screen; @p arithmetic is 0, or NDS3D_ROUND_UP, NDS3D_BLEND_5
/// or both.
Nds3dDot Nds3dDotAt(const Nds3dScene *scene, uint32_t x, uint32_t y, uint32_t arithmetic);

/// A 256x192 capture of the 3D screen at offset 0: each judged dot's colour where its alpha is not
/// 0, and bit 15 where its alpha is 0 or 31; then the edges a polygon's rim asks for, some dot of
/// the four about the edge in the rim's colour on every line, and the seam.
bool Nds3dJudge(const volatile uint16_t *bank, const Nds3dScene *scene, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
