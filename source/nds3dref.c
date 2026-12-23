// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "nds3dref.h"

#include <stdio.h>

/// Three channels of six bits, as GBATEK's texture formulas have them, and five bits of alpha.
typedef struct {
    uint32_t channel[3];
    uint32_t alpha;
} Rgba;

/// One dot while the frame is drawn: the colour and what GBATEK's attribute buffer keeps with it.
typedef struct {
    Rgba colour;
    uint32_t depth;
    uint32_t id;
    /// The ID of the last translucent polygon drawn here, or none.
    uint32_t translucent_id;
    bool fog;
    bool stencil;
} Pixel;

#define NO_ID 0xFFu
#define SOLID 31u
/// A 15-bit depth's place in the 24 bits, and the equal test's tolerance.
#define DEPTH_SHIFT 9u
#define DEPTH_TOLERANCE 0x200u

// ---- what the suite stores ----

uint16_t Nds3dPaletteColour(Nds3dPalette palette, uint32_t n) {
    if (palette == NDS3D_PALETTE_EIGHTHS) {
        const uint32_t q = (n * 13u + 7u) & 63u;
        return (uint16_t)((4u + 8u * (q & 3u)) | ((4u + 8u * ((q >> 2) & 3u)) << 5) |
                          ((4u + 8u * (q >> 4)) << 10));
    }
    return (uint16_t)((n * 0x1D35u + (palette == NDS3D_PALETTE_SECOND ? 0x5A13u : 0x0421u)) &
                      0x7FFFu);
}

uint16_t Nds3dToonColour(uint32_t n) {
    return (uint16_t)(n | ((31u - n) << 5) | (((n + 8u) & 31u) << 10));
}

uint16_t Nds3dEdgeColour(uint32_t n) {
    return (uint16_t)((31u - 3u * n) | ((2u + 3u * n) << 5) | (((7u * n + 5u) & 31u) << 10));
}

uint16_t Nds3dRearColour(uint32_t x, uint32_t y) {
    const uint32_t colour = ((x + 256u * y) * 0x6255u + 0x3619u) & 0x7FFFu;
    return (uint16_t)(colour | ((x + 3u * y) % 7u == 0u ? 0u : 0x8000u));
}

uint16_t Nds3dRearDepth(uint32_t x, uint32_t y) {
    return (uint16_t)((x < 128u ? 0x7FFFu : 0u) | (((y >> 4) & 1u) != 0u ? 0x8000u : 0u));
}

uint8_t Nds3dFogDensity(const Nds3dScene *scene, uint32_t n) {
    return n < scene->fog_from ? scene->fog_low : scene->fog_high;
}

static uint32_t Across(const Nds3dTexture *texture) {
    return 8u << texture->size_across;
}

static uint32_t Down(const Nds3dTexture *texture) {
    return 8u << texture->size_down;
}

/// Bits a texel; a compressed texture's in slot 0.
static uint32_t TexelBits(const Nds3dTexture *texture) {
    static const uint8_t BITS[] = { 0u, 8u, 2u, 4u, 8u, 2u, 8u, 16u };
    return BITS[texture->format];
}

/// The bits stored for the texel at @p s, @p t.
static uint32_t Texel(const Nds3dTexture *texture, uint32_t s, uint32_t t) {
    if (texture->filled) {
        return texture->fill;
    }
    const uint32_t v = s + 3u * t + 5u * (s >> 3) + 11u * (t >> 3) + texture->seed;
    switch (texture->format) {
    case NDS3D_A3I5:
        // Each alpha in a column of its own
        return ((s & 7u) << 5) | (v & 31u);
    case NDS3D_COLOURS4:
        return v & 3u;
    case NDS3D_COLOURS16:
        return v & 15u;
    case NDS3D_COLOURS256:
        return (v * 9u) & 255u;
    case NDS3D_BLOCKS:
        return (s + t + texture->seed) & 3u;
    case NDS3D_A5I3: {
        // Alphas 0, 7, 11 and so on to 31: one more is a multiple of four
        const uint32_t step = (s + t) & 7u;
        return ((step == 0u ? 0u : 4u * step + 3u) << 3) | (v & 7u);
    }
    case NDS3D_DIRECT:
        return ((v * 0x1D35u + 0x0421u) & 0x7FFFu) | (v % 5u == 0u ? 0u : 0x8000u);
    default:
        return 0u;
    }
}

uint32_t Nds3dTextureHalves(const Nds3dTexture *texture) {
    return Across(texture) * Down(texture) * TexelBits(texture) / 16u;
}

uint16_t Nds3dTextureHalf(const Nds3dTexture *texture, uint32_t index) {
    const uint32_t bits = TexelBits(texture);
    const uint32_t width = Across(texture);
    uint32_t half = 0;
    for (uint32_t i = 0; bits != 0u && i < 16u / bits; ++i) {
        uint32_t s;
        uint32_t t;
        if (texture->format == NDS3D_BLOCKS) {
            // 32 bits a block of 4x4, a row a byte
            const uint32_t block = index / 2u;
            s = block % (width / 4u) * 4u + i % 4u;
            t = block / (width / 4u) * 4u + index % 2u * 2u + i / 4u;
        } else {
            const uint32_t n = index * (16u / bits) + i;
            s = n % width;
            t = n / width;
        }
        half |= Texel(texture, s, t) << (bits * i);
    }
    return (uint16_t)half;
}

uint32_t Nds3dBlocks(const Nds3dTexture *texture) {
    return texture->format == NDS3D_BLOCKS ? Across(texture) * Down(texture) / 16u : 0u;
}

uint16_t Nds3dBlockHalf(uint32_t block) {
    // The palette offset in 4-byte steps, and the four modes in turn
    return (uint16_t)((3u * block + 1u) | ((block & 3u) << 14));
}

uint32_t Nds3dPaletteEntries(const Nds3dTexture *texture) {
    static const uint16_t ENTRIES[] = { 0u, 32u, 4u, 16u, 256u, 0u, 8u, 0u };
    if (texture->format == NDS3D_BLOCKS) {
        // Two entries a step, the last block's four past its offset
        return (3u * Nds3dBlocks(texture)) * 2u + 2u;
    }
    return ENTRIES[texture->format];
}

// ---- the registers ----

uint16_t Nds3dDisplayControl(const Nds3dScene *scene) {
    return (uint16_t)((scene->texturing ? 1u : 0u) | (scene->highlight ? 1u << 1 : 0u) |
                      (scene->alpha_test ? 1u << 2 : 0u) | (scene->blending ? 1u << 3 : 0u) |
                      (scene->edges ? 1u << 5 : 0u) | (scene->fog_alpha_only ? 1u << 6 : 0u) |
                      (scene->fog ? 1u << 7 : 0u) | ((uint32_t)scene->fog_shift << 8) |
                      (scene->rear_bitmap ? 1u << 14 : 0u));
}

uint32_t Nds3dClearColour(const Nds3dScene *scene) {
    return scene->rear | (scene->rear_fog ? 1u << 15 : 0u) | ((uint32_t)scene->rear_alpha << 16) |
           ((uint32_t)scene->rear_id << 24);
}

uint32_t Nds3dSwap(const Nds3dScene *scene) {
    return 1u | (scene->w_buffer ? 1u << 1 : 0u);
}

uint32_t Nds3dPolygonAttr(const Nds3dQuad *quad) {
    // Bit 6 draws backs and bit 7 fronts
    return ((uint32_t)quad->mode << 4) | (quad->back ? 1u << 6 : 3u << 6) |
           (quad->set_depth ? 1u << 11 : 0u) | (quad->equal ? 1u << 14 : 0u) |
           (quad->fog ? 1u << 15 : 0u) | ((uint32_t)quad->alpha << 16) | ((uint32_t)quad->id << 24);
}

uint32_t Nds3dTexImage(const Nds3dTexture *texture) {
    return texture->at / 8u | (texture->repeat_s ? 1u << 16 : 0u) |
           (texture->repeat_t ? 1u << 17 : 0u) | (texture->flip_s ? 1u << 18 : 0u) |
           (texture->flip_t ? 1u << 19 : 0u) | ((uint32_t)texture->size_across << 20) |
           ((uint32_t)texture->size_down << 23) | ((uint32_t)texture->format << 26) |
           (texture->clear_0 ? 1u << 29 : 0u);
}

uint32_t Nds3dPaletteBase(const Nds3dTexture *texture) {
    return texture->palette / (texture->format == NDS3D_COLOURS4 ? 8u : 16u);
}

// ---- the arithmetic ----

static uint32_t Quotient(uint32_t sum, uint32_t by, uint32_t arithmetic) {
    return (sum + ((arithmetic & NDS3D_ROUND_UP) != 0u ? by - 1u : 0u)) / by;
}

/// Five bits as six: zero stays, all others are X * 2 + 1.
static uint32_t Six(uint32_t five) {
    return five == 0u ? 0u : five * 2u + 1u;
}

static Rgba FromColour(uint32_t colour, uint32_t alpha) {
    return (Rgba){ .channel = { Six(colour & 31u), Six((colour >> 5) & 31u),
                                Six((colour >> 10) & 31u) },
                   .alpha = alpha };
}

/// ((a + 1) * (b + 1) - 1) / 64; with either at 63, GBATEK's own "only the texture colour" and its
/// mirror, the other as it is.
static uint32_t Product(uint32_t a, uint32_t b, uint32_t arithmetic) {
    if (a == 63u || b == 63u) {
        return a == 63u ? b : a;
    }
    return Quotient((a + 1u) * (b + 1u) - 1u, 64u, arithmetic);
}

/// @p weight parts of @p over and the rest of @p under, of @p parts.
static uint32_t Mix(uint32_t over, uint32_t under, uint32_t weight, uint32_t parts,
                    uint32_t arithmetic) {
    if ((arithmetic & NDS3D_BLEND_5) != 0u) {
        return Six(Quotient((over >> 1) * weight + (under >> 1) * (parts - weight), parts,
                            arithmetic));
    }
    return Quotient(over * weight + under * (parts - weight), parts, arithmetic);
}

// ---- textures ----

/// The texel a coordinate names in a direction of @p size texels.
static uint32_t Wrapped(int32_t at, uint32_t size, bool repeat, bool flip) {
    if (!repeat) {
        return at < 0 ? 0u : (uint32_t)at >= size ? size - 1u : (uint32_t)at;
    }
    const uint32_t inside = (uint32_t)at & (size - 1u);
    return flip && ((uint32_t)at & size) != 0u ? size - 1u - inside : inside;
}

static uint32_t Channel(uint32_t colour, uint32_t i) {
    return (colour >> (5u * i)) & 31u;
}

/// (a * of_a + b * of_b) / parts in each channel.
static uint32_t Between(uint32_t a, uint32_t b, uint32_t of_a, uint32_t of_b,
                        uint32_t arithmetic) {
    uint32_t colour = 0;
    for (uint32_t i = 0; i < 3u; ++i) {
        const uint32_t sum = Channel(a, i) * of_a + Channel(b, i) * of_b;
        colour |= Quotient(sum, of_a + of_b, arithmetic) << (5u * i);
    }
    return colour;
}

static Rgba BlockColour(const Nds3dScene *scene, const Nds3dTexture *texture, uint32_t s,
                        uint32_t t, uint32_t arithmetic) {
    const uint32_t info = Nds3dBlockHalf(t / 4u * (Across(texture) / 4u) + s / 4u);
    const uint32_t base = texture->palette / 2u + (info & 0x3FFFu) * 2u;
    const uint32_t mode = info >> 14;
    const uint32_t texel = Texel(texture, s, t);
    if (texel == 3u && mode < 2u) {
        return FromColour(0u, 0u);
    }
    if (texel >= 2u && (mode & 1u) != 0u) {
        const uint32_t a = Nds3dPaletteColour(scene->palette, base);
        const uint32_t b = Nds3dPaletteColour(scene->palette, base + 1u);
        const uint32_t mixed = mode == 1u    ? Between(a, b, 1u, 1u, arithmetic)
                               : texel == 2u ? Between(a, b, 5u, 3u, arithmetic)
                                             : Between(a, b, 3u, 5u, arithmetic);
        return FromColour(mixed, SOLID);
    }
    return FromColour(Nds3dPaletteColour(scene->palette, base + texel), SOLID);
}

static Rgba TextureColour(const Nds3dScene *scene, const Nds3dTexture *texture, int32_t s,
                          int32_t t, uint32_t arithmetic) {
    const uint32_t u = Wrapped(s, Across(texture), texture->repeat_s, texture->flip_s);
    const uint32_t v = Wrapped(t, Down(texture), texture->repeat_t, texture->flip_t);
    if (texture->format == NDS3D_BLOCKS) {
        return BlockColour(scene, texture, u, v, arithmetic);
    }
    const uint32_t texel = Texel(texture, u, v);
    uint32_t number = texel;
    uint32_t alpha = SOLID;
    switch (texture->format) {
    case NDS3D_DIRECT:
        return FromColour(texel & 0x7FFFu, (texel & 0x8000u) != 0u ? SOLID : 0u);
    case NDS3D_A3I5:
        number = texel & 31u;
        alpha = (texel >> 5) * 4u + (texel >> 5) / 2u;
        break;
    case NDS3D_A5I3:
        number = texel & 7u;
        alpha = texel >> 3;
        break;
    default:
        alpha = texture->clear_0 && number == 0u ? 0u : SOLID;
        break;
    }
    return FromColour(Nds3dPaletteColour(scene->palette, texture->palette / 2u + number), alpha);
}

/// The polygon's colour at a dot inside it: its vertices' and its texture's, by its mode.
static Rgba Fragment(const Nds3dScene *scene, const Nds3dQuad *quad, uint32_t x, uint32_t y,
                     uint32_t arithmetic) {
    const Rgba vertex = FromColour(quad->colour, quad->alpha);
    if (quad->texture == 0u || !scene->texturing) {
        return vertex;
    }
    const uint32_t texel_width = (quad->at.right - quad->at.left) / quad->across;
    const uint32_t texel_height = (quad->at.bottom - quad->at.top) / quad->down;
    const Rgba texture = TextureColour(scene, &scene->textures[quad->texture - 1u],
                                       quad->s + (int32_t)((x - quad->at.left) / texel_width),
                                       quad->t + (int32_t)((y - quad->at.top) / texel_height),
                                       arithmetic);
    Rgba made = vertex;
    if (quad->mode == NDS3D_DECAL) {
        const uint32_t ratio = Six(texture.alpha);
        for (uint32_t i = 0; i < 3u && ratio != 0u; ++i) {
            made.channel[i] = ratio == 63u ? texture.channel[i]
                                           : Quotient(texture.channel[i] * ratio +
                                                          vertex.channel[i] * (63u - ratio),
                                                      64u, arithmetic);
        }
        return made;
    }
    const bool shaded = quad->mode == NDS3D_SHADE;
    const Rgba shade = shaded ? FromColour(Nds3dToonColour(quad->colour & 31u), 0u) : vertex;
    for (uint32_t i = 0; i < 3u; ++i) {
        uint32_t value = Product(texture.channel[i], shade.channel[i], arithmetic);
        if (shaded && scene->highlight) {
            value += shade.channel[i];
        }
        made.channel[i] = value > 63u ? 63u : value;
    }
    made.alpha = Product(Six(texture.alpha), Six(vertex.alpha), arithmetic) >> 1;
    return made;
}

// ---- a dot, polygon after polygon ----

static uint32_t RearDepth(uint32_t depth) {
    return (depth << DEPTH_SHIFT) + (depth == 0x7FFFu ? 0x1FFu : 0u);
}

static Pixel RearPixel(const Nds3dScene *scene, uint32_t x, uint32_t y) {
    Pixel pixel = { .id = scene->rear_id, .translucent_id = NO_ID };
    if (scene->rear_bitmap) {
        const uint32_t bx = (x + scene->rear_x) & 255u;
        const uint32_t by = (y + scene->rear_y) & 255u;
        const uint32_t colour = Nds3dRearColour(bx, by);
        const uint32_t depth = Nds3dRearDepth(bx, by);
        pixel.colour = FromColour(colour & 0x7FFFu, (colour & 0x8000u) != 0u ? SOLID : 0u);
        pixel.depth = RearDepth(depth & 0x7FFFu);
        pixel.fog = (depth & 0x8000u) != 0u;
    } else {
        pixel.colour = FromColour(scene->rear, scene->rear_alpha);
        pixel.depth = RearDepth(scene->rear_depth);
        pixel.fog = scene->rear_fog;
    }
    return pixel;
}

/// The polygon's place in the depth buffer. GBATEK gives no formula, so it is good for an order,
/// and for the sameness of two polygons with the same z and w, and no case asks more of it.
static uint32_t QuadDepth(const Nds3dScene *scene, const Nds3dQuad *quad) {
    if (scene->w_buffer) {
        return quad->w == 0 ? (uint32_t)NDS3D_ONE : (uint32_t)quad->w;
    }
    return ((uint32_t)(quad->z + NDS3D_ONE) * 4u) << DEPTH_SHIFT;
}

static void Plot(const Nds3dScene *scene, const Nds3dQuad *quad, uint32_t x, uint32_t y,
                 uint32_t arithmetic, Pixel *pixel) {
    // Only a wire frame's edges are drawn, and those are not judged dot by dot
    if (quad->alpha == 0u) {
        return;
    }
    const Rgba made = Fragment(scene, quad, x, y, arithmetic);
    const uint32_t depth = QuadDepth(scene, quad);
    const uint32_t apart = depth > pixel->depth ? depth - pixel->depth : pixel->depth - depth;
    const bool in_front = quad->equal ? apart <= DEPTH_TOLERANCE : depth < pixel->depth;
    if (made.alpha <= (scene->alpha_test ? scene->alpha_ref : 0u) || !in_front) {
        return;
    }
    if (quad->mode == NDS3D_SHADOW) {
        if (quad->id == 0u) {
            pixel->stencil = true;
            return;
        }
        const bool masked = pixel->stencil;
        pixel->stencil = false;
        if (masked || quad->id == pixel->id) {
            return;
        }
    }
    const bool solid = made.alpha == SOLID;
    if (!solid && pixel->translucent_id == quad->id) {
        return;
    }
    if (!solid && scene->blending && pixel->colour.alpha != 0u) {
        for (uint32_t i = 0; i < 3u; ++i) {
            pixel->colour.channel[i] = Mix(made.channel[i], pixel->colour.channel[i],
                                           made.alpha + 1u, 32u, arithmetic);
        }
        if (made.alpha > pixel->colour.alpha) {
            pixel->colour.alpha = made.alpha;
        }
    } else {
        pixel->colour = made;
    }
    pixel->fog = quad->fog && (solid || pixel->fog);
    pixel->id = quad->id;
    if (!solid) {
        pixel->translucent_id = quad->id;
    }
    if (solid || quad->set_depth) {
        pixel->depth = depth;
    }
}

/// How much fog a dot of 15-bit depth @p depth has, 0 to 128.
static uint32_t Density(const Nds3dScene *scene, uint32_t depth) {
    const uint32_t step = 0x400u >> scene->fog_shift;
    const uint32_t first = scene->fog_offset + step;
    uint32_t density;
    if (depth < first) {
        density = Nds3dFogDensity(scene, 0u);
    } else if (depth >= first + 31u * step) {
        density = Nds3dFogDensity(scene, 31u);
    } else {
        const uint32_t n = (depth - first) / step;
        const uint32_t below = Nds3dFogDensity(scene, n);
        const uint32_t above = Nds3dFogDensity(scene, n + 1u);
        const uint32_t past = (depth - first) % step;
        density = (below * (step - past) + above * past) / step;
    }
    return density == 127u ? 128u : density;
}

static void Fog(const Nds3dScene *scene, uint32_t arithmetic, Pixel *pixel) {
    if (!scene->fog || !pixel->fog) {
        return;
    }
    const uint32_t density = Density(scene, pixel->depth >> DEPTH_SHIFT);
    const Rgba fog = FromColour(scene->fog_colour, scene->fog_alpha);
    for (uint32_t i = 0; i < 3u && !scene->fog_alpha_only; ++i) {
        pixel->colour.channel[i] = Mix(fog.channel[i], pixel->colour.channel[i], density, 128u,
                                       arithmetic);
    }
    pixel->colour.alpha = Quotient(fog.alpha * density + pixel->colour.alpha * (128u - density),
                                   128u, arithmetic);
}

// ---- which dots are judged ----

/// Whether @p at is one of the four dots about the edge at @p edge.
static bool About(uint32_t at, uint32_t edge) {
    return at + NDSCAPTURE_EDGE >= edge && at < edge + NDSCAPTURE_EDGE;
}

static bool NearEdge(const Nds3dQuad *quad, uint32_t x, uint32_t y) {
    const NdsCaptureRect *const at = &quad->at;
    if (x + NDSCAPTURE_EDGE < at->left || x >= at->right + NDSCAPTURE_EDGE ||
        y + NDSCAPTURE_EDGE < at->top || y >= at->bottom + NDSCAPTURE_EDGE) {
        return false;
    }
    if (About(x, at->left) || About(x, at->right) || About(y, at->top) || About(y, at->bottom)) {
        return true;
    }
    if (quad->texture == 0u) {
        return false;
    }
    const uint32_t width = (at->right - at->left) / quad->across;
    const uint32_t height = (at->bottom - at->top) / quad->down;
    const uint32_t column = (x - at->left) % width;
    const uint32_t row = (y - at->top) % height;
    return column < NDSCAPTURE_EDGE || column + NDSCAPTURE_EDGE >= width ||
           row < NDSCAPTURE_EDGE || row + NDSCAPTURE_EDGE >= height;
}

static bool Inside(const Nds3dQuad *quad, uint32_t x, uint32_t y) {
    return x >= quad->at.left && x < quad->at.right && y >= quad->at.top && y < quad->at.bottom;
}

/// Drawn after the solid ones: a polygon with an alpha of its own, shadows among them.
static bool Translucent(const Nds3dQuad *quad) {
    return quad->alpha != 0u && quad->alpha != SOLID;
}

Nds3dDot Nds3dDotAt(const Nds3dScene *scene, uint32_t x, uint32_t y, uint32_t arithmetic) {
    for (uint32_t i = 0; i < scene->quad_count; ++i) {
        if (NearEdge(&scene->quads[i], x, y)) {
            return (Nds3dDot){ .judged = false };
        }
    }
    Pixel pixel = RearPixel(scene, x, y);
    for (uint32_t pass = 0; pass < 2u; ++pass) {
        for (uint32_t i = 0; i < scene->quad_count; ++i) {
            const Nds3dQuad *const quad = &scene->quads[i];
            if (Translucent(quad) == (pass == 1u) && Inside(quad, x, y)) {
                Plot(scene, quad, x, y, arithmetic, &pixel);
            }
        }
    }
    Fog(scene, arithmetic, &pixel);
    // The capture keeps the upper five of the six bits
    const uint32_t *const channel = pixel.colour.channel;
    return (Nds3dDot){ .judged = true,
                       .alpha = (uint8_t)pixel.colour.alpha,
                       .colour = (uint16_t)((channel[0] >> 1) | ((channel[1] >> 1) << 5) |
                                            ((channel[2] >> 1) << 10)) };
}

// ---- the judge ----

static bool DotRight(uint32_t got, const Nds3dDot *dot) {
    // What was there before the capture is right nowhere, and its bit 15 is clear
    if (got == NDSCAPTURE_FILL) {
        return false;
    }
    if (dot->alpha == 0u) {
        return (got & 0x8000u) == 0u;
    }
    return (got & 0x7FFFu) == dot->colour && (dot->alpha != SOLID || (got & 0x8000u) != 0u);
}

/// Whether some dot of the four about an edge is @p want: across it at @p edge, along it at
/// @p along; @p upright for a left or a right edge.
static bool RimAt(const volatile uint16_t *bank, uint32_t edge, uint32_t along, bool upright,
                  uint32_t want) {
    for (uint32_t i = edge - NDSCAPTURE_EDGE; i < edge + NDSCAPTURE_EDGE; ++i) {
        const uint32_t x = upright ? i : along;
        const uint32_t y = upright ? along : i;
        if (bank[y * NDSCAPTURE_WIDTH + x] == want) {
            return true;
        }
    }
    return false;
}

/// The polygon's four edges, but for the dots near its corners.
static bool RimRight(const volatile uint16_t *bank, const Nds3dQuad *quad) {
    const NdsCaptureRect *const at = &quad->at;
    const uint32_t want = quad->rim_colour | 0x8000u;
    const uint32_t corner = 2u * NDSCAPTURE_EDGE;
    bool right = true;
    for (uint32_t y = at->top + corner; y < at->bottom - corner; ++y) {
        right = right && RimAt(bank, at->left, y, true, want) &&
                RimAt(bank, at->right, y, true, want);
    }
    for (uint32_t x = at->left + corner; x < at->right - corner; ++x) {
        right = right && RimAt(bank, at->top, x, false, want) &&
                RimAt(bank, at->bottom, x, false, want);
    }
    return right;
}

/// Where polygons 0 and 1 meet every dot is of one or the other.
static bool SeamRight(const volatile uint16_t *bank, const Nds3dScene *scene) {
    const NdsCaptureRect *const at = &scene->quads[0].at;
    const uint32_t one = scene->quads[0].colour | 0x8000u;
    const uint32_t other = scene->quads[1].colour | 0x8000u;
    for (uint32_t y = at->top + 2u * NDSCAPTURE_EDGE; y < at->bottom - 2u * NDSCAPTURE_EDGE; ++y) {
        for (uint32_t x = scene->seam - NDSCAPTURE_EDGE; x < scene->seam + NDSCAPTURE_EDGE; ++x) {
            const uint32_t got = bank[y * NDSCAPTURE_WIDTH + x];
            if (got != one && got != other) {
                return false;
            }
        }
    }
    return true;
}

bool Nds3dJudge(const volatile uint16_t *bank, const Nds3dScene *scene, char *out,
                size_t out_size) {
    uint32_t judged = 0;
    uint32_t wrong = 0;
    uint32_t first = 0;
    for (uint32_t i = 0; i < NDSCAPTURE_WIDTH * NDSCAPTURE_HEIGHT; ++i) {
        const Nds3dDot dot = Nds3dDotAt(scene, i % NDSCAPTURE_WIDTH, i / NDSCAPTURE_WIDTH, 0u);
        if (!dot.judged) {
            continue;
        }
        ++judged;
        if (!DotRight(bank[i], &dot) && wrong++ == 0u) {
            first = i;
        }
    }
    if (wrong != 0u) {
        const uint32_t x = first % NDSCAPTURE_WIDTH;
        const uint32_t y = first / NDSCAPTURE_WIDTH;
        const Nds3dDot dot = Nds3dDotAt(scene, x, y, 0u);
        snprintf(out, out_size,
                 "%lu of %lu judged dots wrong, the first %lu,%lu: 0x%04x, colour 0x%04x and alpha "
                 "%u expected%s",
                 (unsigned long)wrong, (unsigned long)judged, (unsigned long)x, (unsigned long)y,
                 (unsigned)bank[first], (unsigned)dot.colour, (unsigned)dot.alpha,
                 bank[first] == NDSCAPTURE_FILL ? " (never written)" : "");
        return false;
    }
    for (uint32_t i = 0; i < scene->quad_count; ++i) {
        if (scene->quads[i].rim && !RimRight(bank, &scene->quads[i])) {
            snprintf(out, out_size, "polygon %lu's edges are not all in colour 0x%04x",
                     (unsigned long)i, (unsigned)scene->quads[i].rim_colour);
            return false;
        }
    }
    if (scene->seam != 0u && !SeamRight(bank, scene)) {
        snprintf(out, out_size, "a third colour where the two polygons meet at x %lu",
                 (unsigned long)scene->seam);
        return false;
    }
    snprintf(out, out_size, "%lu dots judged, each as expected", (unsigned long)judged);
    return true;
}
