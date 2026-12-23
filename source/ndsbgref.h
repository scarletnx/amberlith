// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// The model of the DS's background suite (nds/backgrounds.c,
/// docs/families/Graphics.md#ndsbg): one background of engine A, described by a scene, and what
/// GBATEK says each dot of the screen then is ("LCD I/O BG Control", "BG Scrolling", "BG
/// Rotation/Scaling", "LCD VRAM BG Screen Data Format", "DS Video BG Modes / Control" and "DS Video
/// Extended Palettes"). What the suite stores in VRAM and the palettes comes from here too. Pure
/// functions of the scene.

/// Engine A's background VRAM as the suite maps it, bank B: 128 KiB from 0x06000000.
#define NDSBG_VRAM_BYTES 0x20000u
/// The extended palettes: four slots of 16 palettes of 256 colours.
#define NDSBG_EXT_COLOURS 16384u

typedef enum {
    /// Text backgrounds: a 16-bit map, tiles of 16 or 256 colours.
    NDSBG_TEXT16 = 0,
    NDSBG_TEXT256 = 1,
    /// An affine background: an 8-bit map, tiles of 256 colours.
    NDSBG_AFFINE = 2,
    /// The extended backgrounds: a 16-bit map with affine, a 256-colour bitmap, a direct-colour
    /// one.
    NDSBG_MAP16 = 3,
    NDSBG_BITMAP = 4,
    NDSBG_DIRECT = 5,
} NdsBgKind;

/// One background and what its registers hold.
typedef struct {
    NdsBgKind kind;
    /// Which background shows: 0 to 3 for text, 2 or 3 for an affine or an extended one.
    uint32_t bg;
    /// BGxCNT's screen size, 0 to 3, its character base (0 to 15) and screen base (0 to 31).
    uint32_t size;
    uint32_t char_block;
    uint32_t screen_block;
    /// DISPCNT's character and screen base, in steps of 64 KiB.
    uint32_t char_64k;
    uint32_t screen_64k;
    /// BGxCNT's bit 13: BG2 and BG3 wrap round their area; BG0 and BG1 take slot 2 and 3.
    bool bit13;
    /// DISPCNT's bit 30.
    bool ext_palettes;
    /// Map entries have their flip bits set, in all four ways.
    bool flips;
    /// Tiles have dots of colour 0.
    bool holes;
    /// BG0 lies behind, every dot of it colour 1: a transparent dot then shows colour 1, where one
    /// drawn in colour 0 has the backdrop's colour. For an affine scene that leaves 32 bytes at
    /// 32 KiB and 2 KiB at 48 KiB free.
    bool behind;
    /// The scroll of a text background.
    uint32_t hofs;
    uint32_t vofs;
    /// PA to PD, in 256ths, and the reference point, in 256ths of a dot.
    int32_t pa;
    int32_t pb;
    int32_t pc;
    int32_t pd;
    int32_t ref_x;
    int32_t ref_y;
} NdsBgScene;

/// Colour @p n of the suite's palettes, BGR555, each @p n under 32768 a colour of its own: 0 to 255
/// are the standard palette (0 the backdrop), 256 and up the extended ones, slot after slot.
uint16_t NdsBgColour(uint32_t n);

/// The halfword the suite stores at byte @p address (even) of engine A's background VRAM for
/// @p scene: its map, tiles or bitmap, and elsewhere a pattern that is none of them.
uint16_t NdsBgHalf(const NdsBgScene *scene, uint32_t address);

/// DISPCNT and BGxCNT for @p scene.
uint32_t NdsBgDisplayControl(const NdsBgScene *scene);
uint16_t NdsBgControl(const NdsBgScene *scene);

/// BG0CNT for the background behind.
uint16_t NdsBgBehindControl(void);

/// What dot @p x, @p y of the screen is, BGR555; @p context is the NdsBgScene.
uint16_t NdsBgExpected(const void *context, uint32_t x, uint32_t y);

#ifdef __cplusplus
}
#endif
