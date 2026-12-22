// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The DS's blending and window suite (docs/families/Graphics.md#ndsblend). Each case writes its
// scene's tiles, maps, sprites and registers, captures the screen (shot.h) and judges every dot by
// source/ndsblendref.c's model of the same scene; the registers are GBATEK's.

#include "blend.h"

#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "ndsblendref.h"
#include "report.h"
#include "shot.h"

#define BLEND_REG16(address) (*(volatile uint16_t *)(uintptr_t)(address))

#define BLEND_BG0CNT 0x04000008u
#define BLEND_WIN0H 0x04000040u
#define BLEND_WIN0V 0x04000044u
#define BLEND_WININ BLEND_REG16(0x04000048u)
#define BLEND_WINOUT BLEND_REG16(0x0400004Au)
#define BLEND_BLDCNT BLEND_REG16(0x04000050u)
#define BLEND_BLDALPHA BLEND_REG16(0x04000052u)
#define BLEND_BLDY BLEND_REG16(0x04000054u)
#define BLEND_BRIGHT BLEND_REG16(0x0400006Cu)
#define BLEND_VRAMCNT(bank) (*(volatile uint8_t *)(uintptr_t)(0x04000240u + (bank)))

#define BANK_BG 1u
#define BANK_OBJ 5u
#define VRAM_LCDC 0x80u
// MST 1 for bank B, engine A's backgrounds; MST 2 for bank F, its sprites
#define VRAM_ENGINE_A_BG 0x81u
#define VRAM_ENGINE_A_OBJ 0x82u
#define BANK_F_CPU 0x06890000u

#define PALETTE_HALFWORDS 512u
#define OBJ_PALETTE 256u
#define OAM_HALFWORDS 512u
#define SPRITES_IN_OAM 128u
#define OBJ_DISABLED 0x0200u
#define OBJ_SIZE_64 (3u << 14)

// The character data is at the bank's start, the four 32x32 maps in the screen blocks from 8
#define MAP_BLOCK 8u
#define MAP_HALFWORDS 1024u
#define TILE_WORDS 8u
// 8 by 8 tiles in the sprite, one after another
#define SPRITE_TILES 64u

// DISPCNT: graphics shown, one-dimensional sprite tiles
#define SHOW_GRAPHICS (1u << 16)
#define OBJ_ONE_DIMENSION (1u << 4)

static const char *const SUITE = "ndsblend";

static struct {
    uint16_t palette[PALETTE_HALFWORDS];
    uint16_t oam[OAM_HALFWORDS];
} g_blend;

static volatile uint16_t *Palette(void) {
    return (volatile uint16_t *)(uintptr_t)0x05000000u;
}

static volatile uint16_t *Oam(void) {
    return (volatile uint16_t *)(uintptr_t)0x07000000u;
}

/// Tile 0 clear, then a tile a background, whole in 1 to 4 and holed in 5 to 8, each in its
/// background's colour; then the maps.
static void WriteBackgrounds(const NdsBlendScene *scene) {
    NdsShotMapToCpu(BANK_BG);
    volatile uint32_t *const tiles = (volatile uint32_t *)NdsShotBank(BANK_BG);
    for (uint32_t tile = 0; tile < 1u + 2u * NDSBLEND_BGS; ++tile) {
        for (uint32_t y = 0; y < 8u; ++y) {
            uint32_t row = 0;
            for (uint32_t x = 0; tile != 0u && x < 8u; ++x) {
                const bool holed = tile > NDSBLEND_BGS;
                const uint32_t colour = (tile - 1u) % NDSBLEND_BGS + 1u;
                row |= (NdsBlendTileSolid(holed, x, y) ? colour : 0u) << (4u * x);
            }
            tiles[tile * TILE_WORDS + y] = row;
        }
    }
    for (uint32_t i = 0; i < NDSBLEND_BGS; ++i) {
        const NdsBlendBg *const bg = &scene->bg[i];
        volatile uint16_t *const map = NdsShotBank(BANK_BG) + (MAP_BLOCK + i) * MAP_HALFWORDS;
        const uint32_t tile = 1u + i + (bg->holed ? NDSBLEND_BGS : 0u);
        for (uint32_t at = 0; at < MAP_HALFWORDS; ++at) {
            const uint32_t x = at % 32u;
            const uint32_t y = at / 32u;
            const bool in = x >= bg->left && x < bg->right && y >= bg->top && y < bg->bottom;
            map[at] = (uint16_t)(in ? tile : 0u);
        }
    }
    BLEND_VRAMCNT(BANK_BG) = VRAM_ENGINE_A_BG;
}

/// The sprite's 64 tiles, in colour 1.
static void WriteSpriteTiles(void) {
    BLEND_VRAMCNT(BANK_OBJ) = VRAM_LCDC;
    volatile uint32_t *const tiles = (volatile uint32_t *)(uintptr_t)BANK_F_CPU;
    for (uint32_t tile = 0; tile < SPRITE_TILES; ++tile) {
        for (uint32_t y = 0; y < 8u; ++y) {
            uint32_t row = 0;
            for (uint32_t x = 0; x < 8u; ++x) {
                const bool solid = NdsBlendSpriteSolid(tile % 8u * 8u + x, tile / 8u * 8u + y);
                row |= (solid ? 1u : 0u) << (4u * x);
            }
            tiles[tile * TILE_WORDS + y] = row;
        }
    }
    BLEND_VRAMCNT(BANK_OBJ) = VRAM_ENGINE_A_OBJ;
}

/// The palettes, OAM and the registers, written in V-Blank.
static void WriteDisplay(const NdsBlendScene *scene) {
    volatile uint16_t *const palette = Palette();
    palette[0] = NdsBlendColour(scene->colours, NDSBLEND_BACKDROP);
    for (uint32_t i = 0; i < NDSBLEND_BGS; ++i) {
        palette[1u + i] = NdsBlendColour(scene->colours, i);
    }
    palette[OBJ_PALETTE + 1u] = NdsBlendColour(scene->colours, NDSBLEND_OBJ);

    volatile uint16_t *const oam = Oam();
    for (uint32_t i = 0; i < SPRITES_IN_OAM; ++i) {
        oam[i * 4u] = OBJ_DISABLED;
    }
    const NdsBlendSprite *const sprite = &scene->sprite;
    if (sprite->mode != NDSBLEND_NO_SPRITE) {
        // Tile 0, palette 0
        const uint32_t mode = (uint32_t)sprite->mode - (uint32_t)NDSBLEND_NORMAL;
        oam[1] = (uint16_t)(sprite->x | OBJ_SIZE_64);
        oam[2] = (uint16_t)((uint32_t)sprite->priority << 10);
        oam[0] = (uint16_t)(sprite->y | (mode << 10));
    }

    for (uint32_t i = 0; i < NDSBLEND_BGS; ++i) {
        BLEND_REG16(BLEND_BG0CNT + 2u * i) =
            (uint16_t)(scene->bg[i].priority | ((MAP_BLOCK + i) << 8));
    }
    uint32_t inside = 0;
    for (uint32_t i = 0; i < 2u; ++i) {
        const NdsBlendWindow *const window = &scene->window[i];
        BLEND_REG16(BLEND_WIN0H + 2u * i) =
            (uint16_t)(((uint32_t)window->left << 8) | window->right);
        BLEND_REG16(BLEND_WIN0V + 2u * i) =
            (uint16_t)(((uint32_t)window->top << 8) | window->bottom);
        inside |= (uint32_t)window->enables << (8u * i);
    }
    BLEND_WININ = (uint16_t)inside;
    BLEND_WINOUT = (uint16_t)(scene->out_enables | ((uint32_t)scene->obj_enables << 8));
    BLEND_BLDCNT = scene->bldcnt;
    BLEND_BLDALPHA = (uint16_t)(scene->eva | ((uint32_t)scene->evb << 8));
    BLEND_BLDY = scene->evy;
    BLEND_BRIGHT = scene->master;
}

static uint32_t DisplayControl(const NdsBlendScene *scene) {
    uint32_t control = SHOW_GRAPHICS | OBJ_ONE_DIMENSION;
    for (uint32_t i = 0; i < NDSBLEND_BGS; ++i) {
        control |= (scene->bg[i].shown ? 1u : 0u) << (8u + i);
    }
    control |= (scene->sprite.mode != NDSBLEND_NO_SPRITE ? 1u : 0u) << 12;
    control |= (scene->window[0].on ? 1u : 0u) << 13;
    control |= (scene->window[1].on ? 1u : 0u) << 14;
    control |= (scene->obj_window ? 1u : 0u) << 15;
    return control;
}

static void Case(const char *name, NdsBlendSceneId id) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    const NdsBlendScene *const scene = &NDSBLEND_SCENES[id];
    char said[192] = "V-Blank never came, or no capture ended";
    bool passed = false;
    WriteBackgrounds(scene);
    WriteSpriteTiles();
    if (NdsShotWaitVblank()) {
        WriteDisplay(scene);
        const volatile uint16_t *const bank = NdsShotScreen(DisplayControl(scene));
        passed = bank != nullptr && NdsCaptureJudgePicture(bank, NdsBlendExpected, scene, said,
                                                           sizeof(said));
    }
    CHECK_TRUE(SUITE, name, CHECK_EXACT, passed, "%s", said);
}

void RunNdsBlend(void) {
    static const char *const NAMES[NDSBLEND_SCENE_COUNT] = {
        [NDSBLEND_PRIORITY] =
            "where backgrounds overlap the one with the lower priority number shows",
        [NDSBLEND_EQUAL] =
            "where backgrounds have the same priority the lower background number shows",
        [NDSBLEND_SPRITE_PRIORITY] =
            "a sprite shows over a background of its own priority and under one of a lower number",
        [NDSBLEND_BACKDROP_SHOWS] =
            "palette colour 0 shows where no background or sprite has a dot, through colour 0 too",
        [NDSBLEND_ALPHA] =
            "alpha blending mixes a 1st target with the 2nd target below it by EVA and EVB",
        [NDSBLEND_NOT_BELOW] =
            "a 1st target is not blended unless the layer directly below it is a 2nd target",
        [NDSBLEND_ALPHA_BACKDROP] =
            "the backdrop as 2nd target is blended with a 1st target that has nothing else below",
        [NDSBLEND_BRIGHTEN] =
            "brightness increase whitens by EVY the 1st targets on top, the backdrop among them",
        [NDSBLEND_DARKEN] =
            "brightness decrease blackens by EVY the 1st targets on top, the backdrop among them",
        [NDSBLEND_FACTORS_ABOVE] =
            "EVA and EVB above 16 are taken as 16, and each channel of the sum stops at 31",
        [NDSBLEND_EVY_ABOVE] = "EVY above 16 is taken as 16",
        [NDSBLEND_SEMI_ANY_MODE] =
            "a semi-transparent sprite blends with a 2nd target whatever BLDCNT's effect is",
        [NDSBLEND_SEMI_FIRST] =
            "a semi-transparent sprite over a 2nd target blends instead of darkening",
        [NDSBLEND_EDGES] =
            "window 0 has its left and top edges inside it and its right and bottom ones outside",
        [NDSBLEND_TWO_WINDOWS] =
            "window 1 shows the layers WININ gives it, except where window 0 covers it",
        [NDSBLEND_OUTSIDE] = "outside every window the layers WINOUT's low byte gives show",
        [NDSBLEND_OBJ_WINDOW] =
            "an OBJ window sprite's solid dots show WINOUT's upper byte layers, under window 0",
        [NDSBLEND_EFFECT_BITS] =
            "a color special effect happens only where the window's effect bit is set",
        [NDSBLEND_MASTER] = "the master brightness does not change what engine A's capture holds",
    };
    for (uint32_t i = 0; i < PALETTE_HALFWORDS; ++i) {
        g_blend.palette[i] = Palette()[i];
    }
    for (uint32_t i = 0; i < OAM_HALFWORDS; ++i) {
        g_blend.oam[i] = Oam()[i];
    }
    NdsShotOpen();
    for (uint32_t i = 0; i < NDSBLEND_SCENE_COUNT; ++i) {
        Case(NAMES[i], (NdsBlendSceneId)i);
    }
    // Should V-Blank never come, they are put back all the same
    (void)NdsShotWaitVblank();
    for (uint32_t i = 0; i < PALETTE_HALFWORDS; ++i) {
        Palette()[i] = g_blend.palette[i];
    }
    for (uint32_t i = 0; i < OAM_HALFWORDS; ++i) {
        Oam()[i] = g_blend.oam[i];
    }
    NdsShotClose();
    BLEND_VRAMCNT(BANK_OBJ) = VRAM_LCDC;
}
