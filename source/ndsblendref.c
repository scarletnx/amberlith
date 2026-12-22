// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stddef.h>

#include "ndsblendref.h"

#define RGB(r, g, b) ((uint16_t)((r) | ((g) << 5) | ((b) << 10)))

/// By layer: BG0 to BG3, the sprite, the backdrop.
static const uint16_t COLOURS[2][6] = {
    // Every channel a multiple of 4
    { RGB(24, 8, 0), RGB(0, 16, 24), RGB(8, 28, 4), RGB(28, 0, 16), RGB(12, 12, 28),
      RGB(4, 4, 8) },
    // Every channel 31 less a multiple of 4
    { RGB(23, 3, 7), RGB(7, 19, 27), RGB(11, 27, 3), RGB(27, 11, 15), RGB(15, 15, 31),
      RGB(3, 7, 11) },
};

// The four backgrounds' rectangles: each overlaps the other three, none the same as another
#define BG0(p) { .shown = true, .priority = (p), .left = 2, .top = 3, .right = 14, .bottom = 13 }
#define BG1(p) { .shown = true, .priority = (p), .left = 8, .top = 7, .right = 22, .bottom = 18 }
#define BG2(p) { .shown = true, .priority = (p), .left = 12, .top = 2, .right = 28, .bottom = 11 }
#define BG3(p) { .shown = true, .priority = (p), .left = 4, .top = 10, .right = 26, .bottom = 21 }
#define ALL_BGS { BG0(0), BG1(1), BG2(2), BG3(3) }

// BLDCNT: the 1st targets, the effect and the 2nd targets, a bit a layer
#define FIRST(layers) (layers)
#define EFFECT(mode) ((mode) << 6)
#define SECOND(layers) ((layers) << 8)
#define L0 0x01
#define L1 0x02
#define L2 0x04
#define L3 0x08
#define LOBJ 0x10
#define LBD 0x20
#define BLEND 1
#define BRIGHTER 2
#define DARKER 3

// Window 0 and window 1 overlap; neither starts on a line below 7, which the DS's VCOUNT passes
// twice a frame
#define WINDOW0(bits) \
    { .on = true, .left = 40, .right = 150, .top = 30, .bottom = 130, .enables = (bits) }
#define WINDOW1(bits) \
    { .on = true, .left = 100, .right = 220, .top = 60, .bottom = 170, .enables = (bits) }

const NdsBlendScene NDSBLEND_SCENES[NDSBLEND_SCENE_COUNT] = {
    // The priorities run against the numbers
    [NDSBLEND_PRIORITY] = { .bg = { BG0(3), BG1(2), BG2(1), BG3(0) } },
    [NDSBLEND_EQUAL] = { .bg = { BG0(2), BG1(2), BG2(2), BG3(2) } },
    [NDSBLEND_SPRITE_PRIORITY] = { .bg = { [0] = BG0(0), [1] = BG1(1), [3] = BG3(2) },
                                   .sprite = { NDSBLEND_NORMAL, 1, 80, 70 } },
    [NDSBLEND_BACKDROP_SHOWS] = {
        .bg = { { .shown = true, .holed = true, .priority = 0, .left = 2, .top = 3, .right = 14,
                  .bottom = 13 },
                { .shown = true, .holed = true, .priority = 1, .left = 8, .top = 7, .right = 22,
                  .bottom = 18 } },
        .sprite = { NDSBLEND_NORMAL, 0, 160, 100 },
    },
    [NDSBLEND_ALPHA] = { .bg = { BG0(0), BG1(1) },
                         .bldcnt = FIRST(L0) | EFFECT(BLEND) | SECOND(L1),
                         .eva = 12, .evb = 4 },
    // From the front: BG3 (2nd target), BG0 (1st), BG1 (neither), BG2 (2nd)
    [NDSBLEND_NOT_BELOW] = { .bg = { BG0(1), BG1(2), BG2(3), BG3(0) },
                             .bldcnt = FIRST(L0) | EFFECT(BLEND) | SECOND(L2 | L3),
                             .eva = 8, .evb = 8 },
    [NDSBLEND_ALPHA_BACKDROP] = { .bg = { BG0(0), BG1(1) },
                                  .bldcnt = FIRST(L0 | L1) | EFFECT(BLEND) | SECOND(LBD),
                                  .eva = 8, .evb = 8 },
    [NDSBLEND_BRIGHTEN] = { .bg = { BG0(0), BG1(1), BG2(2) },
                            .colours = NDSBLEND_THREES,
                            .bldcnt = FIRST(L0 | L2 | LBD) | EFFECT(BRIGHTER),
                            .evy = 8 },
    [NDSBLEND_DARKEN] = { .bg = { BG0(0), BG1(1), BG2(2) },
                          .bldcnt = FIRST(L0 | L2 | LBD) | EFFECT(DARKER),
                          .evy = 12 },
    [NDSBLEND_FACTORS_ABOVE] = { .bg = { BG0(0), BG1(1), BG2(2) },
                                 .bldcnt = FIRST(L0) | EFFECT(BLEND) | SECOND(L1 | L2 | LBD),
                                 .eva = 17, .evb = 31 },
    [NDSBLEND_EVY_ABOVE] = { .bg = { BG0(0), BG1(1) },
                             .colours = NDSBLEND_THREES,
                             .bldcnt = FIRST(L0 | LBD) | EFFECT(BRIGHTER),
                             .evy = 20 },
    [NDSBLEND_SEMI_ANY_MODE] = { .bg = { BG0(1), BG1(2) },
                                 .sprite = { NDSBLEND_SEMI, 0, 80, 60 },
                                 .bldcnt = SECOND(L0),
                                 .eva = 12, .evb = 4 },
    [NDSBLEND_SEMI_FIRST] = { .bg = { BG0(1), BG1(2) },
                              .sprite = { NDSBLEND_SEMI, 0, 80, 60 },
                              .bldcnt = FIRST(LOBJ) | EFFECT(DARKER) | SECOND(L0),
                              .eva = 12, .evb = 4, .evy = 8 },
    [NDSBLEND_EDGES] = { .bg = ALL_BGS,
                         .window = { WINDOW0(L3) },
                         .out_enables = 0x3F },
    [NDSBLEND_TWO_WINDOWS] = { .bg = ALL_BGS,
                               .window = { WINDOW0(L3), WINDOW1(L1) },
                               .out_enables = 0x3F },
    [NDSBLEND_OUTSIDE] = { .bg = ALL_BGS,
                           .window = { WINDOW0(0x3F), WINDOW1(0x3F) },
                           .out_enables = L2 },
    // Window 0 cuts into the OBJ window's lower left
    [NDSBLEND_OBJ_WINDOW] = {
        .bg = ALL_BGS,
        .sprite = { NDSBLEND_WINDOW, 0, 70, 50 },
        .window = { { .on = true, .left = 20, .right = 90, .top = 70, .bottom = 160,
                      .enables = L1 } },
        .obj_window = true,
        .obj_enables = L3,
        .out_enables = 0x3F,
    },
    // Effects in window 1 and in the OBJ window, not in window 0 nor outside
    [NDSBLEND_EFFECT_BITS] = {
        .bg = ALL_BGS,
        .sprite = { NDSBLEND_WINDOW, 0, 180, 16 },
        .window = { WINDOW0(0x1F), WINDOW1(0x3F) },
        .obj_window = true,
        .obj_enables = 0x3F,
        .out_enables = 0x1F,
        .bldcnt = FIRST(0x3F) | EFFECT(DARKER),
        .evy = 8,
    },
    // Brightness up by all 16 sixteenths, a white screen
    [NDSBLEND_MASTER] = { .bg = ALL_BGS, .master = 0x4010 },
};

uint16_t NdsBlendColour(NdsBlendColours colours, uint32_t layer) {
    return COLOURS[colours][layer];
}

bool NdsBlendTileSolid(bool holed, uint32_t x, uint32_t y) {
    return !holed || x >= 3u || y >= 5u;
}

bool NdsBlendSpriteSolid(uint32_t x, uint32_t y) {
    return x < NDSBLEND_SPRITE_SIDE / 2u || y >= NDSBLEND_SPRITE_SIDE / 2u;
}

/// Whether the background has a dot at @p x, @p y that is not transparent.
static bool BgAt(const NdsBlendBg *bg, uint32_t x, uint32_t y) {
    return bg->shown && x >= bg->left * 8u && x < bg->right * 8u && y >= bg->top * 8u &&
           y < bg->bottom * 8u && NdsBlendTileSolid(bg->holed, x % 8u, y % 8u);
}

/// The same of a sprite, whatever its mode.
static bool SpriteAt(const NdsBlendSprite *sprite, uint32_t x, uint32_t y) {
    return sprite->mode != NDSBLEND_NO_SPRITE && x >= sprite->x &&
           x < sprite->x + NDSBLEND_SPRITE_SIDE && y >= sprite->y &&
           y < sprite->y + NDSBLEND_SPRITE_SIDE &&
           NdsBlendSpriteSolid(x - sprite->x, y - sprite->y);
}

/// The enable bits that rule at @p x, @p y: all of them with no window on; else window 0's, window
/// 1's, the OBJ window's or the outside's, the first that has the dot.
static uint32_t Enables(const NdsBlendScene *scene, uint32_t x, uint32_t y) {
    if (!scene->window[0].on && !scene->window[1].on && !scene->obj_window) {
        return 0x3Fu;
    }
    for (uint32_t i = 0; i < 2u; ++i) {
        const NdsBlendWindow *const window = &scene->window[i];
        if (window->on && x >= window->left && x < window->right && y >= window->top &&
            y < window->bottom) {
            return window->enables;
        }
    }
    if (scene->obj_window && scene->sprite.mode == NDSBLEND_WINDOW &&
        SpriteAt(&scene->sprite, x, y)) {
        return scene->obj_enables;
    }
    return scene->out_enables;
}

/// Each channel MIN(31, first * EVA + second * EVB), the factors in sixteenths, 16 at most.
static uint16_t Mixed(uint16_t first, uint16_t second, uint32_t eva, uint32_t evb) {
    const uint32_t a = eva > 16u ? 16u : eva;
    const uint32_t b = evb > 16u ? 16u : evb;
    uint32_t dot = 0;
    for (uint32_t shift = 0; shift < 15u; shift += 5u) {
        const uint32_t sum = (((first >> shift) & 31u) * a + ((second >> shift) & 31u) * b) / 16u;
        dot |= (sum > 31u ? 31u : sum) << shift;
    }
    return (uint16_t)dot;
}

/// Each channel I + (31 - I) * EVY, or I - I * EVY, EVY in sixteenths, 16 at most.
static uint16_t Faded(uint16_t colour, uint32_t evy, bool brighter) {
    const uint32_t factor = evy > 16u ? 16u : evy;
    uint32_t dot = 0;
    for (uint32_t shift = 0; shift < 15u; shift += 5u) {
        const uint32_t was = (colour >> shift) & 31u;
        const uint32_t now =
            brighter ? was + (31u - was) * factor / 16u : was - was * factor / 16u;
        dot |= now << shift;
    }
    return (uint16_t)dot;
}

// The master brightness is not here: GBATEK's display block diagram takes the capture's source
// before it
uint16_t NdsBlendExpected(const void *context, uint32_t x, uint32_t y) {
    const NdsBlendScene *const scene = context;
    const uint32_t enables = Enables(scene, x, y);
    // An OBJ window sprite is not displayed
    const bool sprite = scene->sprite.mode != NDSBLEND_WINDOW && SpriteAt(&scene->sprite, x, y);

    // The two front dots: at each priority the sprite, then BG0 to BG3; the backdrop behind all
    uint32_t layers[2] = { NDSBLEND_BACKDROP, NDSBLEND_BACKDROP };
    uint32_t found = 0;
    for (uint32_t priority = 0; priority < 4u; ++priority) {
        if (sprite && scene->sprite.priority == priority &&
            ((enables >> NDSBLEND_OBJ) & 1u) != 0u && found < 2u) {
            layers[found++] = NDSBLEND_OBJ;
        }
        for (uint32_t i = 0; i < NDSBLEND_BGS; ++i) {
            if (scene->bg[i].priority == priority && ((enables >> i) & 1u) != 0u &&
                BgAt(&scene->bg[i], x, y) && found < 2u) {
                layers[found++] = i;
            }
        }
    }

    const uint16_t top = NdsBlendColour(scene->colours, layers[0]);
    if ((enables & NDSBLEND_EFFECTS) == 0u) {
        return top;
    }
    // Nothing is behind the backdrop, so it has no 2nd target
    const bool second = layers[0] != NDSBLEND_BACKDROP &&
                        ((scene->bldcnt >> (8u + layers[1])) & 1u) != 0u;
    const bool semi = layers[0] == NDSBLEND_OBJ && scene->sprite.mode == NDSBLEND_SEMI;
    const bool first = ((scene->bldcnt >> layers[0]) & 1u) != 0u;
    const uint32_t effect = (scene->bldcnt >> 6) & 3u;
    // A semi-transparent sprite over a 2nd target blends whatever BLDCNT's effect and OBJ bit say
    if (second && (semi || (first && effect == 1u))) {
        return Mixed(top, NdsBlendColour(scene->colours, layers[1]), scene->eva, scene->evb);
    }
    if (first && (effect == 2u || effect == 3u)) {
        return Faded(top, scene->evy, effect == 2u);
    }
    return top;
}
