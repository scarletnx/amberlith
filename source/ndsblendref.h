// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// The model of the DS's blending and window suite (nds/blend.c,
/// docs/families/Graphics.md#ndsblend): which layer of engine A wins a dot and how it is mixed, by
/// GBATEK's "LCD I/O Color Special Effects", "LCD I/O Window Feature", "LCD I/O BG Control" and its
/// DS Video pages. A scene is what the suite writes to the machine and what the model reads.

/// Text backgrounds BG0 to BG3 in BG mode 0, and one 64x64 sprite, OBJ 0.
#define NDSBLEND_BGS 4u
#define NDSBLEND_SPRITE_SIDE 64u

/// The layers, as BLDCNT's targets and WININ's and WINOUT's enable bits number them: BG0 to BG3,
/// then OBJ and the backdrop. Bit 5 of a window's enables is the special effects, not the backdrop.
#define NDSBLEND_OBJ 4u
#define NDSBLEND_BACKDROP 5u
#define NDSBLEND_EFFECTS 0x20u

/// A background: one solid tile over a rectangle of tiles, colour 0 everywhere else.
typedef struct {
    /// DISPCNT's enable bit.
    bool shown;
    /// The tile has a hole of colour 0 in its upper left (NdsBlendTileSolid).
    bool holed;
    uint8_t priority;
    /// In tiles, @p right and @p bottom the first ones past it.
    uint8_t left;
    uint8_t top;
    uint8_t right;
    uint8_t bottom;
} NdsBlendBg;

/// What a sprite is: absent, or OAM's OBJ mode 0, 1 or 2.
typedef enum {
    NDSBLEND_NO_SPRITE = 0,
    NDSBLEND_NORMAL = 1,
    NDSBLEND_SEMI = 2,
    NDSBLEND_WINDOW = 3,
} NdsBlendMode;

typedef struct {
    NdsBlendMode mode;
    uint8_t priority;
    uint8_t x;
    uint8_t y;
} NdsBlendSprite;

/// Window 0 or 1, in dots: left and top inside it, right and bottom outside.
typedef struct {
    bool on;
    uint8_t left;
    uint8_t right;
    uint8_t top;
    uint8_t bottom;
    /// WININ's byte for this window.
    uint8_t enables;
} NdsBlendWindow;

/// The two sets of colours: one whose blends and darkenings by multiples of 4 sixteenths are exact,
/// one whose brightenings are.
typedef enum {
    NDSBLEND_FOURS = 0,
    NDSBLEND_THREES = 1,
} NdsBlendColours;

typedef struct {
    NdsBlendBg bg[NDSBLEND_BGS];
    NdsBlendSprite sprite;
    NdsBlendWindow window[2];
    /// DISPCNT's OBJ window bit, and WINOUT's upper and lower bytes.
    bool obj_window;
    uint8_t obj_enables;
    uint8_t out_enables;
    NdsBlendColours colours;
    uint16_t bldcnt;
    uint8_t eva;
    uint8_t evb;
    uint8_t evy;
    /// MASTER_BRIGHT.
    uint16_t master;
} NdsBlendScene;

/// The suite's scenes, one a case, in the order they run.
typedef enum {
    NDSBLEND_PRIORITY,
    NDSBLEND_EQUAL,
    NDSBLEND_SPRITE_PRIORITY,
    NDSBLEND_BACKDROP_SHOWS,
    NDSBLEND_ALPHA,
    NDSBLEND_NOT_BELOW,
    NDSBLEND_ALPHA_BACKDROP,
    NDSBLEND_BRIGHTEN,
    NDSBLEND_DARKEN,
    NDSBLEND_FACTORS_ABOVE,
    NDSBLEND_EVY_ABOVE,
    NDSBLEND_SEMI_ANY_MODE,
    NDSBLEND_SEMI_FIRST,
    NDSBLEND_EDGES,
    NDSBLEND_TWO_WINDOWS,
    NDSBLEND_OUTSIDE,
    NDSBLEND_OBJ_WINDOW,
    NDSBLEND_EFFECT_BITS,
    NDSBLEND_MASTER,
    NDSBLEND_SCENE_COUNT,
} NdsBlendSceneId;

extern const NdsBlendScene NDSBLEND_SCENES[NDSBLEND_SCENE_COUNT];

/// The colour of @p layer: 0 to 3 a background, NDSBLEND_OBJ the sprite, NDSBLEND_BACKDROP.
uint16_t NdsBlendColour(NdsBlendColours colours, uint32_t layer);

/// Whether dot @p x, @p y of a background's tile, 0 to 7 each, is not colour 0.
bool NdsBlendTileSolid(bool holed, uint32_t x, uint32_t y);
/// Whether dot @p x, @p y of a sprite, 0 to 63 each, is not colour 0: all but the upper right
/// quarter.
bool NdsBlendSpriteSolid(uint32_t x, uint32_t y);

/// What engine A shows at dot @p x, @p y of the scene @p context points to, BGR555 (an
/// NdsCaptureExpected).
uint16_t NdsBlendExpected(const void *context, uint32_t x, uint32_t y);

#ifdef __cplusplus
}
#endif
