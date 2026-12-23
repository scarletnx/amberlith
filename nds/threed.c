// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The DS's 3D rendering suite (docs/families/Graphics.md#nds3d): a list of rectangles handed to the
// geometry engine, the 3D screen captured into bank D (shot.h) and judged by source/nds3dref.c. The
// scenes are source/nds3dscenes.c's; this file only turns one into VRAM, registers and commands.
// Banks: B is texture slot 0 and A slot 1, or, for a rear plane from bitmaps, A is slot 2 and B
// slot 3; E holds the texture palettes; D takes the capture.

#include "threed.h"

#include <nds.h>
#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "nds3dref.h"
#include "report.h"
#include "shot.h"

#define T3D_REG8(address) (*(volatile uint8_t *)(uintptr_t)(address))
#define T3D_REG16(address) (*(volatile uint16_t *)(uintptr_t)(address))
#define T3D_REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))

#define T3D_DISPCNT T3D_REG32(0x04000000u)
#define T3D_DISP3DCNT T3D_REG16(0x04000060u)
#define T3D_VRAMCNT(bank) T3D_REG8(0x04000240u + (bank))
#define T3D_POWCNT1 T3D_REG16(0x04000304u)

// The rendering engine's registers, which SWAP_BUFFERS does not swap
#define T3D_EDGE_COLOR(n) T3D_REG16(0x04000330u + (n) * 2u)
#define T3D_ALPHA_TEST_REF T3D_REG8(0x04000340u)
#define T3D_CLEAR_COLOR T3D_REG32(0x04000350u)
#define T3D_CLEAR_DEPTH T3D_REG16(0x04000354u)
#define T3D_CLRIMAGE_OFFSET T3D_REG16(0x04000356u)
#define T3D_FOG_COLOR T3D_REG32(0x04000358u)
#define T3D_FOG_OFFSET T3D_REG16(0x0400035Cu)
#define T3D_FOG_TABLE(word) T3D_REG32(0x04000360u + (word) * 4u)
#define T3D_TOON_TABLE(n) T3D_REG16(0x04000380u + (n) * 2u)

// The geometry engine's, a command each at its own address
#define GX_MTX_MODE T3D_REG32(0x04000440u)
#define GX_MTX_IDENTITY T3D_REG32(0x04000454u)
#define GX_MTX_LOAD_4X4 T3D_REG32(0x04000458u)
#define GX_COLOR T3D_REG32(0x04000480u)
#define GX_TEXCOORD T3D_REG32(0x04000488u)
#define GX_VTX_16 T3D_REG32(0x0400048Cu)
#define GX_POLYGON_ATTR T3D_REG32(0x040004A4u)
#define GX_TEXIMAGE_PARAM T3D_REG32(0x040004A8u)
#define GX_PLTT_BASE T3D_REG32(0x040004ACu)
#define GX_BEGIN_VTXS T3D_REG32(0x04000500u)
#define GX_END_VTXS T3D_REG32(0x04000504u)
#define GX_SWAP_BUFFERS T3D_REG32(0x04000540u)
#define GX_VIEWPORT T3D_REG32(0x04000580u)
#define GX_STATUS T3D_REG32(0x04000600u)
#define GX_STATUS_BUSY (1u << 27)
#define GX_QUADS 1u
#define GX_PROJECTION 0u
#define GX_POSITION 1u

#define BANK_A 0u
#define BANK_B 1u
#define BANK_CAPTURE 3u
#define BANK_E 4u
// Bank E where the processor sees it
#define T3D_PALETTE ((volatile uint16_t *)(uintptr_t)0x06880000u)
#define VRAM_CPU 0x80u
/// A 128 KiB bank as texture slot @p slot, and bank E as the texture palettes.
#define VRAM_TEXTURE(slot) ((uint8_t)(0x83u | ((slot) << 3)))
#define VRAM_TEXTURE_PALETTE 0x83u

// DISPCNT: the graphics, with the 3D screen as BG0
#define SHOW_3D ((1u << 16) | (1u << 8) | (1u << 3))
#define POWER_3D ((1u << 2) | (1u << 3))
// Bits 12 and 13 of DISP3DCNT acknowledge an error when written set
#define DISP3DCNT_KEPT 0x4FFFu

static const char *const SUITE = "nds3d";

/// Waits for the geometry engine to have nothing left to do; false when it never came to that.
static bool WaitGeometry(void) {
    for (uint32_t i = 0; i < NDSSHOT_READS_MAX; ++i) {
        if ((GX_STATUS & GX_STATUS_BUSY) == 0u) {
            return true;
        }
    }
    return false;
}

// ---- texture memory ----

static void WriteRear(void) {
    NdsShotMapToCpu(BANK_A);
    NdsShotMapToCpu(BANK_B);
    volatile uint16_t *const colours = NdsShotBank(BANK_A);
    volatile uint16_t *const depths = NdsShotBank(BANK_B);
    for (uint32_t i = 0; i < NDS3D_REAR_DOTS; ++i) {
        colours[i] = Nds3dRearColour(i % 256u, i / 256u);
        depths[i] = Nds3dRearDepth(i % 256u, i / 256u);
    }
    T3D_VRAMCNT(BANK_A) = VRAM_TEXTURE(2u);
    T3D_VRAMCNT(BANK_B) = VRAM_TEXTURE(3u);
}

/// What the scene's textures take, and no more: between two frames there are only the lines of
/// V-Blank before the engine starts to draw, 192 to 213.
static void WriteTextures(const Nds3dScene *scene) {
    NdsShotMapToCpu(BANK_A);
    NdsShotMapToCpu(BANK_B);
    T3D_VRAMCNT(BANK_E) = VRAM_CPU;
    for (uint32_t n = 0; n < NDS3D_TEXTURES; ++n) {
        const Nds3dTexture *const texture = &scene->textures[n];
        if (texture->format == NDS3D_NO_TEXTURE) {
            continue;
        }
        volatile uint16_t *const texels = NdsShotBank(BANK_B) + texture->at / 2u;
        const uint32_t halves = Nds3dTextureHalves(texture);
        for (uint32_t i = 0; i < halves; ++i) {
            texels[i] = Nds3dTextureHalf(texture, i);
        }
        // A block's halfword in slot 1 is at half its texels' place in slot 0
        volatile uint16_t *const blocks = NdsShotBank(BANK_A) + texture->at / 4u;
        const uint32_t block_count = Nds3dBlocks(texture);
        for (uint32_t i = 0; i < block_count; ++i) {
            blocks[i] = Nds3dBlockHalf(i);
        }
        const uint32_t base = texture->palette / 2u;
        const uint32_t entries = Nds3dPaletteEntries(texture);
        for (uint32_t i = 0; i < entries; ++i) {
            T3D_PALETTE[base + i] = Nds3dPaletteColour(scene->palette, base + i);
        }
    }
    T3D_VRAMCNT(BANK_A) = VRAM_TEXTURE(1u);
    T3D_VRAMCNT(BANK_B) = VRAM_TEXTURE(0u);
    T3D_VRAMCNT(BANK_E) = VRAM_TEXTURE_PALETTE;
}

/// Everything of a scene that SWAP_BUFFERS does not carry: the texture memory and the rendering
/// engine's registers.
static void WriteFrame(const Nds3dScene *scene) {
    if (scene->rear_bitmap) {
        WriteRear();
    } else if (scene->texturing) {
        WriteTextures(scene);
    }
    T3D_DISP3DCNT = Nds3dDisplayControl(scene);
    T3D_CLEAR_COLOR = Nds3dClearColour(scene);
    T3D_CLEAR_DEPTH = scene->rear_depth;
    T3D_CLRIMAGE_OFFSET = (uint16_t)(scene->rear_x | (scene->rear_y << 8));
    T3D_ALPHA_TEST_REF = scene->alpha_ref;
    T3D_FOG_COLOR = scene->fog_colour | ((uint32_t)scene->fog_alpha << 16);
    T3D_FOG_OFFSET = scene->fog_offset;
    for (uint32_t word = 0; word < 8u; ++word) {
        uint32_t four = 0;
        for (uint32_t i = 0; i < 4u; ++i) {
            four |= (uint32_t)Nds3dFogDensity(scene, word * 4u + i) << (8u * i);
        }
        T3D_FOG_TABLE(word) = four;
    }
}

// ---- commands ----

static uint32_t Pair(int32_t low, int32_t high) {
    return ((uint32_t)low & 0xFFFFu) | ((uint32_t)high << 16);
}

/// One corner of @p quad, its texture coordinate first, as VTX takes the last one given.
static void Corner(const Nds3dQuad *quad, bool right, bool bottom) {
    const int32_t x = (int32_t)(right ? quad->at.right : quad->at.left);
    const int32_t y = (int32_t)(bottom ? quad->at.bottom : quad->at.top);
    // A texel is 16 of TEXCOORD's units
    GX_TEXCOORD = Pair((quad->s + (right ? quad->across : 0)) * 16,
                       (quad->t + (bottom ? quad->down : 0)) * 16);
    // The view volume is 256 dots and 192 lines of 8192, its top line 0
    GX_VTX_16 = Pair((x - 128) * 32, (96 - y) * 128 / 3);
    GX_VTX_16 = (uint32_t)quad->z & 0xFFFFu;
}

static void Draw(const Nds3dScene *scene, const Nds3dQuad *quad) {
    // w times the unit matrix: every corner gets that w, and its place and z / w stay
    const uint32_t w = quad->w == 0 ? (uint32_t)NDS3D_ONE : (uint32_t)quad->w;
    GX_MTX_MODE = GX_POSITION;
    for (uint32_t i = 0; i < 16u; ++i) {
        GX_MTX_LOAD_4X4 = i % 5u == 0u ? w : 0u;
    }
    const Nds3dTexture *const texture =
        quad->texture == 0u ? nullptr : &scene->textures[quad->texture - 1u];
    GX_TEXIMAGE_PARAM = texture == nullptr ? 0u : Nds3dTexImage(texture);
    GX_PLTT_BASE = texture == nullptr ? 0u : Nds3dPaletteBase(texture);
    GX_POLYGON_ATTR = Nds3dPolygonAttr(quad);
    GX_BEGIN_VTXS = GX_QUADS;
    GX_COLOR = quad->colour;
    // Anti-clockwise from the upper left for a front, clockwise for a back
    Corner(quad, false, false);
    Corner(quad, quad->back, !quad->back);
    Corner(quad, true, true);
    Corner(quad, !quad->back, quad->back);
    GX_END_VTXS = 0u;
}

static void SendList(const Nds3dScene *scene) {
    GX_VIEWPORT = (255u << 16) | (191u << 24);
    GX_MTX_MODE = GX_PROJECTION;
    GX_MTX_IDENTITY = 0u;
    for (uint32_t i = 0; i < scene->quad_count; ++i) {
        Draw(scene, &scene->quads[i]);
    }
}

/// Hands the engine an empty list, whose SWAP_BUFFERS also sets the sorting and the depth buffer
/// for the list after it; false when the engine was busy or stayed so.
static bool Empty(uint32_t swap) {
    if (!WaitGeometry()) {
        return false;
    }
    GX_SWAP_BUFFERS = swap;
    return NdsShotWaitVblank() && WaitGeometry();
}

/// Draws @p scene and captures the first frame that shows it, or, when @p again, only writes what
/// is not in the list and captures the next frame. The capture, or null when none ended.
static const volatile uint16_t *Capture(const Nds3dScene *scene, bool again) {
    static const NdsCaptureSetup SCREEN_3D = {
        .size = 3u, .source = NDSCAPTURE_A, .a_is_3d = true
    };
    NdsShotFill();
    if (!again) {
        if (!Empty(Nds3dSwap(scene))) {
            return nullptr;
        }
        WriteFrame(scene);
        SendList(scene);
        GX_SWAP_BUFFERS = Nds3dSwap(scene);
    }
    if (!NdsShotWaitVblank()) {
        return nullptr;
    }
    if (again) {
        WriteFrame(scene);
    } else if (!WaitGeometry()) {
        return nullptr;
    }
    // From line 0 on, the frame the engine starts to draw in this V-Blank
    T3D_DISPCNT = SHOW_3D;
    return NdsShotTake(&SCREEN_3D) ? NdsShotBank(BANK_CAPTURE) : nullptr;
}

/// One case: its scenes captured and judged one after another, the first wrong one said.
static void Case(const Nds3dCase *asked) {
    if (!ReportStart(SUITE, asked->name)) {
        return;
    }
    char said[256] = "nothing was captured";
    bool passed = true;
    for (uint32_t i = 0; passed && i < asked->count; ++i) {
        const Nds3dScene *const scene = &asked->scenes[i];
        const volatile uint16_t *const bank = Capture(scene, asked->once && i != 0u);
        char judged[200] = "the 3D engine stayed busy, or no capture of its screen ended";
        passed = bank != nullptr && Nds3dJudge(bank, scene, judged, sizeof(judged));
        snprintf(said, sizeof(said), "screen %lu of %lu: %s", (unsigned long)(i + 1u),
                 (unsigned long)asked->count, judged);
    }
    // The progress screen draws in bank A between cases
    NdsShotMapToCpu(BANK_A);
    // With no polygon there is no edge, and every dot is judged
    const CheckTier tier = asked->scenes[0].quad_count == 0u ? CHECK_EXACT : CHECK_POSITION;
    CHECK_TRUE(SUITE, asked->name, tier, passed, "%s", said);
}

void RunNds3d(void) {
    NdsShotOpen();
    const uint16_t control = T3D_DISP3DCNT;
    T3D_POWCNT1 = (uint16_t)(T3D_POWCNT1 | POWER_3D);
    // The whole palette once, so that a base read wrong names a colour of another entry
    T3D_VRAMCNT(BANK_E) = VRAM_CPU;
    for (uint32_t i = 0; i < NDS3D_PALETTE_ENTRIES; ++i) {
        T3D_PALETTE[i] = Nds3dPaletteColour(NDS3D_PALETTE_UNIQUE, i);
    }
    for (uint32_t i = 0; i < 32u; ++i) {
        T3D_TOON_TABLE(i) = Nds3dToonColour(i);
    }
    for (uint32_t i = 0; i < 8u; ++i) {
        T3D_EDGE_COLOR(i) = Nds3dEdgeColour(i);
    }
    for (uint32_t i = 0; i < NDS3D_CASES; ++i) {
        Case(Nds3dCaseOf((Nds3dCaseId)i));
    }
    // The registers that cannot be read are left cleared, the matrices the unit matrix
    static const Nds3dScene NOTHING = { .rear_depth = 0x7FFFu };
    WriteFrame(&NOTHING);
    for (uint32_t i = 0; i < 32u; ++i) {
        T3D_TOON_TABLE(i) = 0u;
    }
    for (uint32_t i = 0; i < 8u; ++i) {
        T3D_EDGE_COLOR(i) = 0u;
    }
    if (WaitGeometry()) {
        GX_TEXIMAGE_PARAM = 0u;
        GX_PLTT_BASE = 0u;
        GX_MTX_MODE = GX_POSITION;
        GX_MTX_IDENTITY = 0u;
        (void)Empty(0u);
    }
    T3D_DISP3DCNT = (uint16_t)(control & DISP3DCNT_KEPT);
    T3D_VRAMCNT(BANK_E) = VRAM_CPU;
    NdsShotClose();
}
