// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// The scenes and the model of the DS's sprite suite (nds/sprites.c,
/// docs/families/Graphics.md#ndssprites): engine A's sprites alone over the backdrop, their tiles
/// and bitmaps in VRAM bank B. A scene is what the suite writes to the registers, OAM and VRAM, and
/// what the model reads to say what every dot of the screen is, by GBATEK's "LCD OBJ" chapters and
/// "DS Video OBJs". Pure functions.

/// The bytes of VRAM bank B, engine A's sprite memory.
#define NDSSPRITES_VRAM_BYTES 0x20000u
/// The sprites a scene may have, the first of them OBJ 0, and its rotation and scaling groups.
#define NDSSPRITES_OBJS 12u
#define NDSSPRITES_MATRICES 2u
#define NDSSPRITES_SCENES 4u

/// What bank B holds for a scene.
typedef enum {
    NDSSPRITES_TILES16 = 0,
    NDSSPRITES_TILES256 = 1,
    NDSSPRITES_BITMAP = 2,
} NdsSpritesContent;

/// One OAM entry: attributes 0 to 2 as they are written.
typedef struct {
    uint16_t attr0;
    uint16_t attr1;
    uint16_t attr2;
} NdsSpritesObj;

/// One rotation and scaling group: its number, 0 to 31, and PA, PB, PC, PD in 256ths.
typedef struct {
    uint32_t group;
    int16_t p[4];
} NdsSpritesMatrix;

typedef struct {
    /// DISPCNT's sprite mapping bits (4, 5, 6, 20-22); the suite adds what shows the sprites.
    uint32_t mapping;
    NdsSpritesContent content;
    uint16_t mosaic;
    uint32_t count;
    NdsSpritesObj obj[NDSSPRITES_OBJS];
    NdsSpritesMatrix matrix[NDSSPRITES_MATRICES];
} NdsSpritesScene;

/// A case: its sentence and the screens it judges one after another.
typedef struct {
    const char *name;
    uint32_t count;
    NdsSpritesScene scene[NDSSPRITES_SCENES];
} NdsSpritesCase;

extern const NdsSpritesCase NDSSPRITES_CASES[];
extern const uint32_t NDSSPRITES_CASE_COUNT;

/// Halfword @p index of bank B for @p content.
uint16_t NdsSpritesVram(NdsSpritesContent content, uint32_t index);
/// Entry @p index, 0 to 255, of engine A's sprite palette.
uint16_t NdsSpritesPalette(uint32_t index);
/// Entry 0 of engine A's background palette, shown where no sprite is.
uint16_t NdsSpritesBackdrop(void);

/// The colour, bits 0 to 14, of dot @p x, @p y of the screen for the NdsSpritesScene @p context
/// (an NdsCaptureExpected).
uint16_t NdsSpritesDot(const void *context, uint32_t x, uint32_t y);

#ifdef __cplusplus
}
#endif
