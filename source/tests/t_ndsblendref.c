// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../check.h"
#include "../ndsblendref.h"
#include "../ndscaptureref.h"
#include "../report.h"
#include "tests.h"

// The DS blending suite's model against dots worked out by hand from GBATEK's color special effects
// and window pages, and its scenes against pictures painted here, right ones and wrong ones.
//
// The rectangles, in dots, right and bottom past them:
//   BG0 16..112 x 24..104    BG1 64..176 x 56..144    BG2 96..224 x 16..88    BG3 32..208 x 80..168
// The colours, red, green, blue:
//   backdrop 4,4,8   BG0 24,8,0   BG1 0,16,24   BG2 8,28,4   BG3 28,0,16   the sprite 12,12,28
// and the second set, for brightening:
//   backdrop 3,7,11  BG0 23,3,7   BG1 7,19,27   BG2 11,27,3

static const char *const SUITE = "reference";

#define DOT(r, g, b) ((uint16_t)((r) + (g) * 32 + (b) * 1024))
#define BACK DOT(4, 4, 8)
#define C0 DOT(24, 8, 0)
#define C1 DOT(0, 16, 24)
#define C2 DOT(8, 28, 4)
#define C3 DOT(28, 0, 16)
#define OB DOT(12, 12, 28)

typedef struct {
    NdsBlendSceneId scene;
    uint8_t x;
    uint8_t y;
    uint16_t dot;
} Worked;

/// The number of the first of @p dots the model does not give, from 1; 0 when it gives each.
static uint32_t Wrong(const Worked *dots, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (NdsBlendExpected(&NDSBLEND_SCENES[dots[i].scene], dots[i].x, dots[i].y) !=
            dots[i].dot) {
            return (uint32_t)i + 1u;
        }
    }
    return 0u;
}

#define WORKED(name, dots)                                                                        \
    do {                                                                                          \
        const uint32_t wrong = Wrong((dots), sizeof(dots) / sizeof((dots)[0]));                   \
        CHECK_TRUE(SUITE, name, CHECK_NONE, wrong == 0u, "worked dot %lu differs",                \
                   (unsigned long)wrong);                                                         \
    } while (0)

static void CheckOrder(void) {
    static const Worked DOTS[] = {
        // Priorities 3, 2, 1, 0: the higher number is in front
        { NDSBLEND_PRIORITY, 70, 60, C1 },
        { NDSBLEND_PRIORITY, 100, 60, C2 },
        { NDSBLEND_PRIORITY, 100, 82, C3 },
        // All 2: the lower number is in front
        { NDSBLEND_EQUAL, 100, 82, C0 },
        { NDSBLEND_EQUAL, 120, 82, C1 },
        { NDSBLEND_EQUAL, 200, 82, C2 },
        // The sprite, priority 1, at 80,70 with its upper right quarter, 112..144 x 70..102, clear
        { NDSBLEND_SPRITE_PRIORITY, 90, 80, C0 },
        { NDSBLEND_SPRITE_PRIORITY, 90, 120, OB },
        { NDSBLEND_SPRITE_PRIORITY, 120, 110, OB },
        { NDSBLEND_SPRITE_PRIORITY, 120, 80, C1 },
        // Tiles with a hole of 3 by 5 dots, and the sprite's clear quarter at 192..224 x 100..132
        { NDSBLEND_BACKDROP_SHOWS, 0, 0, BACK },
        { NDSBLEND_BACKDROP_SHOWS, 16, 24, BACK },
        { NDSBLEND_BACKDROP_SHOWS, 19, 24, C0 },
        { NDSBLEND_BACKDROP_SHOWS, 16, 29, C0 },
        { NDSBLEND_BACKDROP_SHOWS, 200, 110, BACK },
        { NDSBLEND_BACKDROP_SHOWS, 170, 110, OB },
    };
    WORKED("ndsblend: priority, then number, a sprite first at its priority, colour 0 clear", DOTS);
}

static void CheckAlpha(void) {
    static const Worked DOTS[] = {
        // 12 and 4: red 24*12/16 = 18, green (8*12 + 16*4)/16 = 10, blue 24*4/16 = 6
        { NDSBLEND_ALPHA, 70, 60, DOT(18, 10, 6) },
        { NDSBLEND_ALPHA, 20, 30, C0 },
        { NDSBLEND_ALPHA, 150, 100, C1 },
        // 8 and 8 with BG2 directly below: (24+8)/2, (8+28)/2, (0+4)/2
        { NDSBLEND_NOT_BELOW, 100, 30, DOT(16, 18, 2) },
        // BG1 between them; BG3, a 2nd target, above; the backdrop, no target, below
        { NDSBLEND_NOT_BELOW, 100, 60, C0 },
        { NDSBLEND_NOT_BELOW, 100, 90, C3 },
        { NDSBLEND_NOT_BELOW, 20, 30, C0 },
        // With the backdrop: (24+4)/2, (8+4)/2, (0+8)/2 and (0+4)/2, (16+4)/2, (24+8)/2
        { NDSBLEND_ALPHA_BACKDROP, 20, 30, DOT(14, 6, 4) },
        { NDSBLEND_ALPHA_BACKDROP, 150, 100, DOT(2, 10, 16) },
        { NDSBLEND_ALPHA_BACKDROP, 70, 60, C0 },
        { NDSBLEND_ALPHA_BACKDROP, 0, 0, BACK },
        // 17 and 31 are 16 and 16: the sums, red and green of the second stopping at 31
        { NDSBLEND_FACTORS_ABOVE, 70, 60, DOT(24, 24, 24) },
        { NDSBLEND_FACTORS_ABOVE, 100, 30, DOT(31, 31, 4) },
        { NDSBLEND_FACTORS_ABOVE, 20, 30, DOT(28, 12, 8) },
    };
    WORKED("ndsblend: a blend takes the two front dots, both targets, by factors of 16 at most",
           DOTS);
}

static void CheckBrightness(void) {
    static const Worked DOTS[] = {
        // Up by 8: 23 + 8/2, 3 + 28/2, 7 + 24/2
        { NDSBLEND_BRIGHTEN, 20, 30, DOT(27, 17, 19) },
        { NDSBLEND_BRIGHTEN, 200, 30, DOT(21, 29, 17) },
        { NDSBLEND_BRIGHTEN, 0, 0, DOT(17, 19, 21) },
        { NDSBLEND_BRIGHTEN, 150, 100, DOT(7, 19, 27) },
        // Down by 12: a quarter is left
        { NDSBLEND_DARKEN, 20, 30, DOT(6, 2, 0) },
        { NDSBLEND_DARKEN, 200, 30, DOT(2, 7, 1) },
        { NDSBLEND_DARKEN, 0, 0, DOT(1, 1, 2) },
        { NDSBLEND_DARKEN, 150, 100, C1 },
        // 20 is 16: white
        { NDSBLEND_EVY_ABOVE, 20, 30, DOT(31, 31, 31) },
        { NDSBLEND_EVY_ABOVE, 0, 0, DOT(31, 31, 31) },
        { NDSBLEND_EVY_ABOVE, 150, 100, DOT(7, 19, 27) },
        // The master brightness is after the capture
        { NDSBLEND_MASTER, 0, 0, BACK },
        { NDSBLEND_MASTER, 20, 30, C0 },
    };
    WORKED("ndsblend: EVY moves a front 1st target to white or black, the master not in capture",
           DOTS);
}

static void CheckSemi(void) {
    static const Worked DOTS[] = {
        // The sprite at 80,60; over BG0: (12*12 + 24*4)/16, (12*12 + 8*4)/16, 28*12/16
        { NDSBLEND_SEMI_ANY_MODE, 90, 70, DOT(15, 11, 21) },
        { NDSBLEND_SEMI_ANY_MODE, 100, 100, DOT(15, 11, 21) },
        { NDSBLEND_SEMI_ANY_MODE, 90, 110, OB },
        { NDSBLEND_SEMI_ANY_MODE, 20, 30, C0 },
        // The same, and the sprite halved where no 2nd target is below
        { NDSBLEND_SEMI_FIRST, 90, 70, DOT(15, 11, 21) },
        { NDSBLEND_SEMI_FIRST, 90, 110, DOT(6, 6, 14) },
        { NDSBLEND_SEMI_FIRST, 20, 30, C0 },
        { NDSBLEND_SEMI_FIRST, 150, 130, C1 },
    };
    WORKED("ndsblend: a semi-transparent sprite blends over a 2nd target and darkens elsewhere",
           DOTS);
}

static void CheckWindows(void) {
    static const Worked DOTS[] = {
        // Window 0, 40..150 x 30..130, BG3 alone
        { NDSBLEND_EDGES, 39, 40, C0 },
        { NDSBLEND_EDGES, 40, 40, BACK },
        { NDSBLEND_EDGES, 149, 50, BACK },
        { NDSBLEND_EDGES, 150, 50, C2 },
        { NDSBLEND_EDGES, 100, 29, C0 },
        { NDSBLEND_EDGES, 100, 30, BACK },
        { NDSBLEND_EDGES, 70, 129, C3 },
        { NDSBLEND_EDGES, 70, 130, C1 },
        // Window 1, 100..220 x 60..170, BG1 alone, under window 0
        { NDSBLEND_TWO_WINDOWS, 110, 90, C3 },
        { NDSBLEND_TWO_WINDOWS, 160, 90, C1 },
        { NDSBLEND_TWO_WINDOWS, 200, 70, BACK },
        { NDSBLEND_TWO_WINDOWS, 20, 30, C0 },
        // Both windows show all, the outside BG2 alone
        { NDSBLEND_OUTSIDE, 20, 30, BACK },
        { NDSBLEND_OUTSIDE, 200, 30, C2 },
        { NDSBLEND_OUTSIDE, 50, 90, C0 },
        { NDSBLEND_OUTSIDE, 190, 90, C3 },
    };
    WORKED("ndsblend: window 0 over window 1 over the outside, right and bottom edges outside",
           DOTS);
}

static void CheckObjWindowAndBits(void) {
    static const Worked DOTS[] = {
        // The OBJ window at 70,50, its clear quarter 102..134 x 50..82; window 0 20..90 x 70..160
        { NDSBLEND_OBJ_WINDOW, 95, 90, C3 },
        { NDSBLEND_OBJ_WINDOW, 95, 60, BACK },
        { NDSBLEND_OBJ_WINDOW, 110, 60, C0 },
        { NDSBLEND_OBJ_WINDOW, 80, 90, C1 },
        { NDSBLEND_OBJ_WINDOW, 20, 30, C0 },
        // Halved in window 1 and the OBJ window at 180,16; whole outside and in window 0
        { NDSBLEND_EFFECT_BITS, 20, 30, C0 },
        { NDSBLEND_EFFECT_BITS, 50, 40, C0 },
        { NDSBLEND_EFFECT_BITS, 120, 100, C1 },
        { NDSBLEND_EFFECT_BITS, 160, 100, DOT(0, 8, 12) },
        { NDSBLEND_EFFECT_BITS, 200, 30, DOT(4, 14, 2) },
        { NDSBLEND_EFFECT_BITS, 220, 30, C2 },
    };
    WORKED("ndsblend: the OBJ window is below window 0, and effects need their window's bit", DOTS);
}

static void Paint(uint32_t left, uint32_t right, uint32_t top, uint32_t bottom, uint16_t colour) {
    for (uint32_t y = top; y < bottom; ++y) {
        for (uint32_t x = left; x < right; ++x) {
            g_nds_bank[y * NDSCAPTURE_WIDTH + x] = (uint16_t)(colour | 0x8000u);
        }
    }
}

static bool Judged(NdsBlendSceneId scene) {
    char said[192];
    return NdsCaptureJudgePicture(g_nds_bank, NdsBlendExpected, &NDSBLEND_SCENES[scene], said,
                                  sizeof(said));
}

/// The blend of BG0 over BG1, @p both where they overlap, @p front the one painted last.
static bool Alpha(uint16_t both, uint32_t front) {
    Paint(0u, 256u, 0u, 192u, BACK);
    Paint(16u, 112u, 24u, 104u, C0);
    Paint(64u, 176u, 56u, 144u, C1);
    if (front == 0u) {
        Paint(16u, 112u, 24u, 104u, C0);
        Paint(64u, 112u, 56u, 104u, both);
    }
    return Judged(NDSBLEND_ALPHA);
}

/// The four backgrounds, BG0 in front, and window 0 at the edges given with BG3 alone in it.
static bool Edges(uint32_t left, uint32_t right, uint32_t top, uint32_t bottom) {
    Paint(0u, 256u, 0u, 192u, BACK);
    Paint(32u, 208u, 80u, 168u, C3);
    Paint(96u, 224u, 16u, 88u, C2);
    Paint(64u, 176u, 56u, 144u, C1);
    Paint(16u, 112u, 24u, 104u, C0);
    Paint(left, right, top, bottom, BACK);
    // BG3 inside the window
    Paint(left, right, 80u, bottom, C3);
    return Judged(NDSBLEND_EDGES);
}

static void CheckPictures(void) {
    const bool alpha = Alpha(DOT(18, 10, 6), 0u);
    // EVA and EVB the other way round; no blend; BG1 in front of BG0
    const bool swapped = !Alpha(DOT(6, 14, 18), 0u);
    const bool unblended = !Alpha(C0, 0u);
    const bool reversed = !Alpha(C1, 1u);
    const bool edges = Edges(40u, 150u, 30u, 130u);
    // Each edge a dot off, and the right and bottom ones inside
    const bool off = !Edges(41u, 150u, 30u, 130u) && !Edges(40u, 151u, 30u, 130u) &&
                     !Edges(40u, 150u, 31u, 130u) && !Edges(40u, 150u, 30u, 131u);
    CHECK_TRUE(SUITE,
               "ndsblend: the judge takes painted screens and refuses swapped factors and edges",
               CHECK_NONE, alpha && swapped && unblended && reversed && edges && off,
               "blend %d, swapped %d, unblended %d, order %d, window %d, a dot off %d", alpha,
               swapped, unblended, reversed, edges, off);
}

void RunReferenceNdsBlend(void) {
    CheckOrder();
    CheckAlpha();
    CheckBrightness();
    CheckSemi();
    CheckWindows();
    CheckObjWindowAndBits();
    CheckPictures();
}
