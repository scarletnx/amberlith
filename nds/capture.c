// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The DS's display capture suite (docs/families/Graphics.md#ndscapture): the one way a program reads
// back what the DS shows. Engine A shows a picture whose every dot is known, the capture unit
// writes it, a VRAM bank, a blend of the two or the 3D screen into a bank, and the processor reads
// the whole bank (shot.h). The judges are source/ndscaptureref.c's; the registers are GBATEK's.

#include "capture.h"

#include <nds.h>
#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "ndscaptureref.h"
#include "report.h"
#include "shot.h"

#define CAP_REG16(address) (*(volatile uint16_t *)(uintptr_t)(address))
#define CAP_REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))

#define CAP_DISPCNT CAP_REG32(0x04000000u)
#define CAP_VCOUNT CAP_REG16(0x04000006u)
#define CAP_BG3CNT CAP_REG16(0x0400000Eu)
// BG3PA and PB in the first word, PC and PD in the second, then the reference point
#define CAP_BG3_AB CAP_REG32(0x04000030u)
#define CAP_BG3_CD CAP_REG32(0x04000034u)
#define CAP_BG3X CAP_REG32(0x04000038u)
#define CAP_BG3Y CAP_REG32(0x0400003Cu)
#define CAP_DISP3DCNT CAP_REG16(0x04000060u)
#define CAP_CONTROL CAP_REG32(0x04000064u)
#define CAP_POWCNT1 CAP_REG16(0x04000304u)
#define CAP_VRAMCNT(bank) (*(volatile uint8_t *)(uintptr_t)(0x04000240u + (bank)))
#define CAP_BUSY (1u << 31)

// The 3D engine's registers, a command each at its own address
#define GX_CLEAR_COLOR CAP_REG32(0x04000350u)
#define GX_CLEAR_DEPTH CAP_REG16(0x04000354u)
#define GX_MTX_MODE CAP_REG32(0x04000440u)
#define GX_MTX_IDENTITY CAP_REG32(0x04000454u)
#define GX_COLOR CAP_REG32(0x04000480u)
#define GX_VTX_16 CAP_REG32(0x0400048Cu)
#define GX_POLYGON_ATTR CAP_REG32(0x040004A4u)
#define GX_TEXIMAGE_PARAM CAP_REG32(0x040004A8u)
#define GX_BEGIN_VTXS CAP_REG32(0x04000500u)
#define GX_END_VTXS CAP_REG32(0x04000504u)
#define GX_SWAP_BUFFERS CAP_REG32(0x04000540u)
#define GX_VIEWPORT CAP_REG32(0x04000580u)
#define GX_STATUS CAP_REG32(0x04000600u)
#define GX_STATUS_BUSY (1u << 27)
#define GX_QUADS 1u
// Both faces drawn, alpha 31, modulation, no light
#define GX_SOLID ((31u << 16) | (3u << 6))

// The banks: A is source B's, B is engine A's background, D takes the capture. C is the text
// console's, on engine B.
#define BANK_B_SOURCE 0u
#define BANK_PICTURE 1u
#define BANK_CAPTURE 3u
#define VRAM_ENGINE_A_BG 0x81u

// DISPCNT: BG mode 5 with BG3, an extended background, shown; the 3D screen as BG0; a VRAM bank
#define SHOW_GRAPHICS (1u << 16)
#define SHOW_PICTURE (SHOW_GRAPHICS | (1u << 11) | 5u)
#define SHOW_3D (SHOW_GRAPHICS | (1u << 8) | (1u << 3))
#define SHOW_VRAM ((2u << 16) | (BANK_B_SOURCE << 18))
// A direct-colour bitmap of 256 by 256
#define BG3_DIRECT ((1u << 14) | (1u << 7) | (1u << 2))
#define ONE_TO_ONE 0x100u
#define POWER_3D ((1u << 2) | (1u << 3))

static const char *const SUITE = "ndscapture";
static const char *const NEVER = "the enable bit never cleared, so no capture ended";

static struct {
    bool picture_drawn;
} g_capture;

/// Puts what a capture needs in place: the filled bank, engine A's picture and source B's bank.
/// Source B's is written for every case that reads it, as the progress screen draws in that bank
/// between cases.
static void Prepare(bool b_source) {
    NdsShotFill();
    if (b_source) {
        NdsShotMapToCpu(BANK_B_SOURCE);
        volatile uint16_t *const source = NdsShotBank(BANK_B_SOURCE);
        for (uint32_t i = 0; i < NDSCAPTURE_BANK_DOTS; ++i) {
            source[i] = NdsCaptureDotB(i);
        }
    }
    if (!g_capture.picture_drawn) {
        NdsShotMapToCpu(BANK_PICTURE);
        volatile uint16_t *const picture = NdsShotBank(BANK_PICTURE);
        for (uint32_t i = 0; i < NDSCAPTURE_WIDTH * NDSCAPTURE_HEIGHT; ++i) {
            picture[i] = NdsCaptureDotA(i % NDSCAPTURE_WIDTH, i / NDSCAPTURE_WIDTH);
        }
        g_capture.picture_drawn = true;
    }
    CAP_VRAMCNT(BANK_PICTURE) = VRAM_ENGINE_A_BG;
}

/// Shows @p dispcnt from a V-Blank on and captures the frame after as @p setup says; false when a
/// line or the capture's end never came.
static bool Capture(const NdsCaptureSetup *setup, uint32_t dispcnt) {
    if (!NdsShotWaitVblank()) {
        return false;
    }
    CAP_BG3CNT = BG3_DIRECT;
    CAP_BG3_AB = ONE_TO_ONE;
    CAP_BG3_CD = ONE_TO_ONE << 16;
    CAP_BG3X = 0;
    CAP_BG3Y = 0;
    CAP_DISPCNT = dispcnt;
    return NdsShotTake(setup);
}

/// One case of dots: @p setups captured and judged one after another, the first wrong one's
/// sentence said.
static void Dots(const char *name, const NdsCaptureSetup *setups, uint32_t count) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    char said[192] = "nothing was captured";
    bool passed = true;
    for (uint32_t i = 0; passed && i < count; ++i) {
        const NdsCaptureSetup *const setup = &setups[i];
        Prepare(setup->source != NDSCAPTURE_A);
        const bool ended = Capture(setup, setup->vram_display ? SHOW_VRAM : SHOW_PICTURE);
        passed = ended && NdsCaptureJudgeDots(NdsShotBank(BANK_CAPTURE), setup, said, sizeof(said));
        if (!ended) {
            snprintf(said, sizeof(said), "%s", NEVER);
        }
    }
    CHECK_TRUE(SUITE, name, CHECK_EXACT, passed, "%s", said);
}

static void SourceA(void) {
    static const char *const NAMES[] = {
        "a 128x128 capture of engine A writes the picture's upper-left dots and nothing else",
        "a 256x64 capture of engine A writes the picture's upper lines and nothing else",
        "a 256x128 capture of engine A writes the picture's upper lines and nothing else",
        "a 256x192 capture of engine A writes every dot of the picture and nothing else",
    };
    for (uint32_t size = 0; size < 4u; ++size) {
        const NdsCaptureSetup setup = { .size = size, .source = NDSCAPTURE_A };
        Dots(NAMES[size], &setup, 1u);
    }
    static const NdsCaptureSetup OFFSETS[] = {
        { .size = 1u, .source = NDSCAPTURE_A, .write_offset = 1u },
        { .size = 1u, .source = NDSCAPTURE_A, .write_offset = 2u },
        { .size = 1u, .source = NDSCAPTURE_A, .write_offset = 3u },
    };
    Dots("the write offset moves a capture by 32 KiB a step", OFFSETS, 3u);
    static const NdsCaptureSetup WRAPS = { .size = 3u, .source = NDSCAPTURE_A, .write_offset = 3u };
    Dots("a capture past its bank's 128 KiB goes on at the bank's start", &WRAPS, 1u);
}

static void SourceB(void) {
    static const NdsCaptureSetup WHOLE = { .size = 3u, .source = NDSCAPTURE_B };
    Dots("a capture of a VRAM bank copies each dot, bit 15 with it", &WHOLE, 1u);
    static const NdsCaptureSetup OFFSETS[] = {
        { .size = 3u, .source = NDSCAPTURE_B, .read_offset = 1u },
        { .size = 3u, .source = NDSCAPTURE_B, .read_offset = 2u },
        { .size = 3u, .source = NDSCAPTURE_B, .read_offset = 3u },
    };
    Dots("the read offset moves source B by 32 KiB a step, on at the bank's start past its end",
         OFFSETS, 3u);
    static const NdsCaptureSetup SHOWN = {
        .size = 3u, .source = NDSCAPTURE_B, .read_offset = 1u, .vram_display = true
    };
    Dots("the read offset is ignored while engine A shows a VRAM bank", &SHOWN, 1u);
}

static void Blends(void) {
    // Factors whose sum is at most 16, so no channel passes 31, which GBATEK says nothing of
    static const struct {
        const char *name;
        uint32_t eva;
        uint32_t evb;
    } PAIRS[] = {
        { "a blend by 16 and 0 is source A", 16u, 0u },
        { "a blend by 0 and 16 is source B, black where its bit 15 is clear", 0u, 16u },
        { "a blend by 8 and 8 is half of each source, source B's none where its bit 15 is clear", 8u,
          8u },
        { "a blend by 5 and 11 is each channel's sum by sixteenths", 5u, 11u },
        { "a blend by 3 and 4 is darker than both sources", 3u, 4u },
        { "a blend by 0 and 0 is black with bit 15 clear", 0u, 0u },
    };
    for (uint32_t i = 0; i < sizeof(PAIRS) / sizeof(PAIRS[0]); ++i) {
        const NdsCaptureSetup setup = {
            .size = 3u, .source = NDSCAPTURE_BLEND, .eva = PAIRS[i].eva, .evb = PAIRS[i].evb
        };
        Dots(PAIRS[i].name, &setup, 1u);
    }
}

// ---- the enable bit ----

/// Sets the enable bit on @p line for a capture of @p size and watches it until it clears.
static bool Watch(uint32_t line, uint32_t size, NdsCaptureBusy *busy) {
    const NdsCaptureSetup setup = { .size = size, .source = NDSCAPTURE_A };
    *busy = (NdsCaptureBusy){ .set_line = line };
    // No interrupt between a read of the bit and the read of its line
    const uint32_t ime = REG_IME;
    REG_IME = 0;
    // From the line before, so the write comes as this one starts
    const bool came = NdsShotWaitLine(line - 1u) && NdsShotWaitLine(line);
    if (came) {
        CAP_CONTROL = NdsCaptureControl(&setup, BANK_CAPTURE);
        busy->read_set = (CAP_CONTROL & CAP_BUSY) != 0u;
        uint32_t previous = line;
        for (uint32_t i = 0; busy->read_set && !busy->cleared && i < NDSSHOT_READS_MAX; ++i) {
            busy->cleared = (CAP_CONTROL & CAP_BUSY) == 0u;
            const uint32_t now = CAP_VCOUNT;
            busy->wraps += now < previous ? 1u : 0u;
            previous = now;
            busy->clear_line = now;
        }
        CAP_CONTROL = 0;
    }
    REG_IME = ime;
    return came;
}

static void Busy(void) {
    static const char *const NAMES[] = {
        "the enable bit set in V-Blank clears in line 192 of the next frame, whatever the size",
        "the enable bit set on line 100 stays set through that frame's V-Blank to the next's",
    };
    static const uint32_t LINES[] = { 200u, 100u };
    for (uint32_t i = 0; i < 2u; ++i) {
        if (!ReportStart(SUITE, NAMES[i])) {
            continue;
        }
        Prepare(false);
        char said[192] = "the line to set it on never came";
        bool passed = true;
        for (uint32_t size = 0; passed && size < 4u; ++size) {
            NdsCaptureBusy busy;
            passed = Watch(LINES[i], size, &busy) &&
                     NdsCaptureJudgeBusy(&busy, said, sizeof(said));
        }
        CHECK_TRUE(SUITE, NAMES[i], CHECK_EXACT, passed, "%s", said);
    }
}

// ---- the 3D screen ----

// The polygon, in 4096ths of the view volume's half: 64 to 160 across the screen's 256 dots, and
// 48 to 120 down its 192, the volume's top being line 0
#define POLYGON_LEFT (-2048)
#define POLYGON_RIGHT 1024
#define POLYGON_TOP 2048
#define POLYGON_BOTTOM (-1024)
static const NdsCaptureRect POLYGON = { .left = 64u, .top = 48u, .right = 160u, .bottom = 120u };
#define REAR_COLOUR 0x1D47u
#define POLYGON_COLOUR 0x62B3u

static bool WaitGeometry(void) {
    for (uint32_t i = 0; i < NDSSHOT_READS_MAX; ++i) {
        if ((GX_STATUS & GX_STATUS_BUSY) == 0u) {
            return true;
        }
    }
    return false;
}

static void Vertex(int32_t x, int32_t y) {
    GX_VTX_16 = ((uint32_t)x & 0xFFFFu) | ((uint32_t)y << 16);
    GX_VTX_16 = 0u;
}

/// Hands the 3D engine a frame, the rear plane of @p colour and @p alpha with the polygon over it
/// when @p polygon, and captures it once it is on the screen.
static bool Capture3d(uint32_t colour, uint32_t alpha, bool polygon) {
    Prepare(false);
    CAP_POWCNT1 = (uint16_t)(CAP_POWCNT1 | POWER_3D);
    // GBATEK asks for one swap once the engines have power
    GX_SWAP_BUFFERS = 0u;
    if (!NdsShotWaitVblank() || !WaitGeometry()) {
        return false;
    }
    CAP_DISP3DCNT = 0;
    GX_CLEAR_COLOR = colour | (alpha << 16);
    GX_CLEAR_DEPTH = 0x7FFFu;
    GX_VIEWPORT = (255u << 16) | (191u << 24);
    GX_MTX_MODE = 0u;
    GX_MTX_IDENTITY = 0u;
    GX_MTX_MODE = 1u;
    GX_MTX_IDENTITY = 0u;
    GX_TEXIMAGE_PARAM = 0u;
    if (polygon) {
        GX_POLYGON_ATTR = GX_SOLID;
        GX_BEGIN_VTXS = GX_QUADS;
        GX_COLOR = POLYGON_COLOUR;
        Vertex(POLYGON_LEFT, POLYGON_TOP);
        Vertex(POLYGON_LEFT, POLYGON_BOTTOM);
        Vertex(POLYGON_RIGHT, POLYGON_BOTTOM);
        Vertex(POLYGON_RIGHT, POLYGON_TOP);
        GX_END_VTXS = 0u;
    }
    GX_SWAP_BUFFERS = 0u;
    // The swap is taken in the V-Blank, and Capture waits for one more before it starts
    if (!NdsShotWaitVblank() || !WaitGeometry()) {
        return false;
    }
    const NdsCaptureSetup setup = { .size = 3u, .source = NDSCAPTURE_A, .a_is_3d = true };
    return Capture(&setup, SHOW_3D);
}

static void Screen3d(void) {
    static const char *const REAR =
        "the 3D screen with nothing drawn captures as the rear plane's colour, bit 15 set";
    static const char *const CLEAR =
        "the 3D screen with a rear plane of alpha 0 captures with bit 15 clear";
    static const char *const DRAWN =
        "a polygon of one colour captures as that colour over the rear plane's";
    static const char *const LOST = "the 3D engine stayed busy, or no capture of its screen ended";
    char said[192];
    if (ReportStart(SUITE, REAR)) {
        const bool ended = Capture3d(REAR_COLOUR, 31u, false);
        const bool passed = ended && NdsCaptureJudgeRear(NdsShotBank(BANK_CAPTURE), REAR_COLOUR,
                                                         true, said, sizeof(said));
        CHECK_TRUE(SUITE, REAR, CHECK_EXACT, passed, "%s", ended ? said : LOST);
    }
    if (ReportStart(SUITE, CLEAR)) {
        const bool ended = Capture3d(REAR_COLOUR, 0u, false);
        const bool passed = ended && NdsCaptureJudgeRear(NdsShotBank(BANK_CAPTURE), REAR_COLOUR,
                                                         false, said, sizeof(said));
        CHECK_TRUE(SUITE, CLEAR, CHECK_EXACT, passed, "%s", ended ? said : LOST);
    }
    if (ReportStart(SUITE, DRAWN)) {
        const bool ended = Capture3d(REAR_COLOUR, 31u, true);
        const bool passed = ended && NdsCaptureJudgePolygon(NdsShotBank(BANK_CAPTURE), &POLYGON,
                                                            POLYGON_COLOUR | 0x8000u,
                                                            REAR_COLOUR | 0x8000u, said,
                                                            sizeof(said));
        CHECK_TRUE(SUITE, DRAWN, CHECK_POSITION, passed, "%s", ended ? said : LOST);
    }
}

void RunNdsCapture(void) {
    g_capture.picture_drawn = false;
    NdsShotOpen();
    SourceA();
    SourceB();
    Blends();
    Busy();
    Screen3d();
    NdsShotClose();
}
