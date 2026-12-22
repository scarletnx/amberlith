// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The DS's sprite suite (docs/families/Graphics.md#ndssprites): engine A shows sprites alone over
// the backdrop, its capture is read back and every dot judged against source/ndsspritesref.c's
// model of the same scene. Sprite memory is VRAM bank B.

#include "sprites.h"

#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "ndscaptureref.h"
#include "ndsspritesref.h"
#include "report.h"
#include "shot.h"

#define SPR_REG16(address) (*(volatile uint16_t *)(uintptr_t)(address))
#define SPR_REG8(address) (*(volatile uint8_t *)(uintptr_t)(address))

#define SPR_MOSAIC SPR_REG16(0x0400004Cu)
#define SPR_VRAMCNT_B SPR_REG8(0x04000241u)
// Engine A's background palette, its sprite palette and its OAM
#define SPR_BACKDROP SPR_REG16(0x05000000u)
#define SPR_PALETTE(i) SPR_REG16(0x05000200u + (i) * 2u)
#define SPR_OAM(i) SPR_REG16(0x07000000u + (i) * 2u)

#define BANK_SPRITES 1u
#define VRAM_ENGINE_A_OBJ 0x82u
#define PALETTE_ENTRIES 256u
#define OAM_HALVES 512u
#define OAM_ENTRIES 128u
#define OAM_DISABLED 0x0200u
// Graphics display, BG mode 0, no background, sprites shown
#define SHOW_SPRITES ((1u << 16) | (1u << 12))

static const char *const SUITE = "ndssprites";

static struct {
    uint16_t palette[PALETTE_ENTRIES];
    uint16_t oam[OAM_HALVES];
    uint16_t backdrop;
} g_sprites;

/// Writes the scene's tiles or bitmap, and in a V-Blank its OAM and mosaic.
static bool Prepare(const NdsSpritesScene *scene) {
    NdsShotMapToCpu(BANK_SPRITES);
    volatile uint16_t *const vram = NdsShotBank(BANK_SPRITES);
    for (uint32_t i = 0; i < NDSSPRITES_VRAM_BYTES / 2u; ++i) {
        vram[i] = NdsSpritesVram(scene->content, i);
    }
    SPR_VRAMCNT_B = VRAM_ENGINE_A_OBJ;
    if (!NdsShotWaitVblank()) {
        return false;
    }
    // Every sprite off and every rotation group 0, then the scene's
    for (uint32_t i = 0; i < OAM_ENTRIES; ++i) {
        SPR_OAM(i * 4u) = OAM_DISABLED;
        SPR_OAM(i * 4u + 1u) = 0;
        SPR_OAM(i * 4u + 2u) = 0;
        SPR_OAM(i * 4u + 3u) = 0;
    }
    for (uint32_t i = 0; i < scene->count; ++i) {
        SPR_OAM(i * 4u) = scene->obj[i].attr0;
        SPR_OAM(i * 4u + 1u) = scene->obj[i].attr1;
        SPR_OAM(i * 4u + 2u) = scene->obj[i].attr2;
    }
    // Group n's PA to PD are the fourth halfword of entries 4n to 4n + 3
    for (uint32_t i = 0; i < NDSSPRITES_MATRICES; ++i) {
        const NdsSpritesMatrix *const matrix = &scene->matrix[i];
        for (uint32_t k = 0; k < 4u; ++k) {
            SPR_OAM((matrix->group * 4u + k) * 4u + 3u) = (uint16_t)matrix->p[k];
        }
    }
    SPR_MOSAIC = scene->mosaic;
    return true;
}

static void Case(const NdsSpritesCase *of) {
    if (!ReportStart(SUITE, of->name)) {
        return;
    }
    char said[192] = "nothing was captured";
    bool passed = true;
    for (uint32_t i = 0; passed && i < of->count; ++i) {
        const NdsSpritesScene *const scene = &of->scene[i];
        const volatile uint16_t *const shot =
            Prepare(scene) ? NdsShotScreen(SHOW_SPRITES | scene->mapping) : nullptr;
        passed = shot != nullptr &&
                 NdsCaptureJudgePicture(shot, NdsSpritesDot, scene, said, sizeof(said));
        if (shot == nullptr) {
            snprintf(said, sizeof(said), "no capture ended");
        }
    }
    SPR_MOSAIC = 0;
    CHECK_TRUE(SUITE, of->name, CHECK_EXACT, passed, "%s", said);
}

void RunNdsSprites(void) {
    NdsShotOpen();
    g_sprites.backdrop = SPR_BACKDROP;
    for (uint32_t i = 0; i < PALETTE_ENTRIES; ++i) {
        g_sprites.palette[i] = SPR_PALETTE(i);
    }
    for (uint32_t i = 0; i < OAM_HALVES; ++i) {
        g_sprites.oam[i] = SPR_OAM(i);
    }
    if (NdsShotWaitVblank()) {
        SPR_BACKDROP = NdsSpritesBackdrop();
        for (uint32_t i = 0; i < PALETTE_ENTRIES; ++i) {
            SPR_PALETTE(i) = NdsSpritesPalette(i);
        }
    }
    for (uint32_t i = 0; i < NDSSPRITES_CASE_COUNT; ++i) {
        Case(&NDSSPRITES_CASES[i]);
    }
    // Put back in a V-Blank; if none comes, put back all the same
    (void)NdsShotWaitVblank();
    SPR_BACKDROP = g_sprites.backdrop;
    for (uint32_t i = 0; i < PALETTE_ENTRIES; ++i) {
        SPR_PALETTE(i) = g_sprites.palette[i];
    }
    for (uint32_t i = 0; i < OAM_HALVES; ++i) {
        SPR_OAM(i) = g_sprites.oam[i];
    }
    NdsShotClose();
}
