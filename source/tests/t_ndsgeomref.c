// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>

#include "../check.h"
#include "../ndsgeomref.h"
#include "../report.h"
#include "tests.h"

// The DS geometry suite's model against registers worked out by hand from GBATEK's "DS 3D"
// chapters, and the registers a wrong machine would leave, refused by the judge.
//
// The scenes' matrices, by rows: A is 1 2 0 1, 0 1 3 0, 2 0 1 0, 1 1 0 2, and M is 2 0 1 0,
// 1 1 0 0, 0 .5 0 1, 0 3 0 1. The same without their fourth column, whose place 0 0 0 1 takes, are
// the 4x3 ones, but for their fourth rows: 1 1 0 in A's and 3 0 1 in M's.

static const char *const SUITE = "reference";

/// A number with 12 bits of fraction.
#define W(x) ((int32_t)((x) * 4096.0))

/// The cases by what they are about, in the order of NDSGEOM_SCENES.
enum {
    UNIT, LOAD_44, LOAD_43, MULT_44, MULT_43, MULT_33, SCALED, MOVED, CLIP_ORDER, FRACTION, MODE_2,
    OTHER_MODES, SCALE_2, TRANS_2, PUSH_POP, POP_OFFSET, STORED, BOTH_STACKS, PROJECTION_STACK,
    TOP, ENTRY_31, UNDER, PAST_TOP, ACKNOWLEDGED, POS, VEC, VEC_ONE, BOX_IN, BOX_OUT, BOX_AROUND,
    SEPARATE, STRIPS, AFRESH, FULL, OUTSIDE, SIDES, CORNERS, STRIP_CLIPPED, LINE, ENDS, VERTICES,
    DIFF, POS_VERTEX, MOMENT, SWAPPED, UNPACKED, PACKED, BARE, IDLE, HALT_BARE, HALT_PARAMS,
    HALT_PACKED, HALT_200, CASES,
};

/// The scene @p scene of case @p of, or NULL when the case has not that many.
static const NdsGeomScene *SceneOf(uint32_t of, uint32_t scene) {
    uint32_t named = 0;
    for (uint32_t i = 0; i < NDSGEOM_SCENE_COUNT; ++i) {
        named += NDSGEOM_SCENES[i].name != NULL ? 1u : 0u;
        if (named == of + 1u) {
            const uint32_t at = i + scene;
            for (uint32_t k = i + 1u; k <= at; ++k) {
                if (k >= NDSGEOM_SCENE_COUNT || NDSGEOM_SCENES[k].name != NULL) {
                    return NULL;
                }
            }
            return &NDSGEOM_SCENES[at];
        }
    }
    return NULL;
}

static NdsGeomSeen Expected(uint32_t of, uint32_t scene) {
    NdsGeomSeen seen = { .counts = UINT32_MAX };
    const NdsGeomScene *const at = SceneOf(of, scene);
    if (at != NULL) {
        NdsGeomExpected(at, &seen);
    }
    return seen;
}

static bool Clip(uint32_t of, uint32_t scene, const int32_t want[16]) {
    const NdsGeomSeen seen = Expected(of, scene);
    for (uint32_t i = 0; i < 16u; ++i) {
        if (seen.clip[i] != want[i]) {
            return false;
        }
    }
    return true;
}

/// The clip matrix's fourth row alone, what a translation leaves.
static bool Row4(uint32_t of, uint32_t scene, int32_t x, int32_t y, int32_t z) {
    const NdsGeomSeen seen = Expected(of, scene);
    return seen.clip[12] == x && seen.clip[13] == y && seen.clip[14] == z && seen.clip[15] == W(1);
}

static bool Vector(uint32_t of, uint32_t scene, const int32_t want[9]) {
    const NdsGeomSeen seen = Expected(of, scene);
    for (uint32_t i = 0; i < 9u; ++i) {
        if (seen.vector[i] != want[i]) {
            return false;
        }
    }
    return true;
}

/// GXSTAT's bits @p mask.
static bool Status(uint32_t of, uint32_t scene, uint32_t mask, uint32_t want) {
    return (Expected(of, scene).status & mask) == want;
}

static bool Counts(uint32_t of, uint32_t scene, uint32_t polygons, uint32_t vertices) {
    return Expected(of, scene).counts == (polygons | (vertices << 16));
}

static bool Judged(uint32_t of, uint32_t scene, const NdsGeomSeen *seen) {
    char said[192];
    const NdsGeomScene *const at = SceneOf(of, scene);
    return at != NULL && NdsGeomJudge(at, seen, said, sizeof(said));
}

// GXSTAT's fields: the levels in bits 8 to 13, the error flag in bit 15, the box test in bit 1
#define LEVELS_ERROR 0xBF00u
#define LEVEL(n) ((uint32_t)(n) << 8)
#define PROJECTION_LEVEL 0x2000u
#define ERROR_FLAG 0x8000u

static const int32_t A3[9] = { W(1), W(2), 0, 0, W(1), W(3), W(2), 0, W(1) };
static const int32_t ONE[16] = { W(1), 0, 0, 0, 0, W(1), 0, 0, 0, 0, W(1), 0, 0, 0, 0, W(1) };
static const int32_t M[16] = { W(2), 0, W(1), 0, W(1), W(1), 0, 0,
                               0, W(0.5), 0, W(1), 0, W(3), 0, W(1) };
// M's rows times A: 2 a1 + a3, a1 + a2, a2 / 2 + a4, 3 a2 + a4
static const int32_t M_A[16] = { W(4), W(4), W(1), W(2), W(1), W(3), W(3), W(1),
                                 W(1), W(1.5), W(1.5), W(2), W(1), W(4), W(9), W(2) };
// A's rows times M: m1 + 2 m2 + m4, m2 + 3 m3, 2 m1 + m3, m1 + m2 + 2 m4
static const int32_t A_M[16] = { W(4), W(5), W(1), W(1), W(1), W(2.5), 0, W(3),
                                 W(4), W(0.5), W(2), W(1), W(3), W(7), W(1), W(2) };

static void CheckMatrices(void) {
    static const int32_t ANY[16] = {
        0x1234, -0x3210, 0x765, 0xABCDEF, -0x12346, 1, 0x54321, -1,
        0x7FFF, -0x8000, 0xACE, 0x1001, 0x102030, -0x543211, 0xFFF, 0x13579,
    };
    static const int32_t ANY3[16] = {
        0x111, -0xDDDE, 0x33333, 0, 0x4444, -0xAAAAB, 0x666, 0,
        0x777, -0x778, 0x9999, 0, 0xAAAAA, -1, 0xCCCCCC, W(1),
    };
    const bool loads = Clip(UNIT, 0, ONE) && Clip(LOAD_44, 0, ANY) && Clip(LOAD_44, 1, ANY) &&
                       Clip(LOAD_43, 0, ANY3);
    // The 4x3 one's third row is a2 / 2 and its fourth 3 a1 + a3 + a4
    static const int32_t BY_43[16] = { W(4), W(4), W(1), W(2), W(1), W(3), W(3), W(1),
                                       0, W(0.5), W(1.5), 0, W(6), W(7), W(1), W(5) };
    static const int32_t BY_33[16] = { W(4), W(4), W(1), W(2), W(1), W(3), W(3), W(1),
                                       0, W(0.5), W(1.5), 0, W(1), W(1), 0, W(2) };
    // 2 a1, 3 a2, -a3 / 2, a4
    static const int32_t BY_SCALE[16] = { W(2), W(4), 0, W(2), 0, W(3), W(9), 0,
                                          W(-1), 0, W(-0.5), 0, W(1), W(1), 0, W(2) };
    // The fourth row is 2 a1 - a2 + 3 a3 + a4: 2 + 6 + 1, 4 - 1 + 1, -3 + 3, 2 + 2
    static const int32_t BY_TRANS[16] = { W(1), W(2), 0, W(1), 0, W(1), W(3), 0,
                                          W(2), 0, W(1), 0, W(9), W(4), 0, W(4) };
    const bool products = Clip(MULT_44, 0, M_A) && Clip(MULT_43, 0, BY_43) &&
                          Clip(MULT_33, 0, BY_33) && Clip(SCALED, 0, BY_SCALE) &&
                          Clip(MOVED, 0, BY_TRANS) && Clip(CLIP_ORDER, 0, A_M) &&
                          Clip(CLIP_ORDER, 1, A_M);
    // In 4096ths, .5 being 0x800: 0x800 + 0x800 = 0x1000, 1; 3 * 0x800 = 0x1800, 1 cut and not 2;
    // 3 * 0x800 + 0x800 = 0x2000, 2, where each cut alone gives 1 and each rounded 3
    static const int32_t CUT[16] = { 1, 1, 2, 0, 1, 0, 1, 0, 0, 0, W(1), 0, 0, 0, 0, W(1) };
    const bool fraction = Clip(FRACTION, 0, CUT);
    CHECK_TRUE(SUITE, "ndsgeom: loads, multiplications and the clip matrix by hand", CHECK_NONE,
               loads && products && fraction, "loads %d, products %d, fraction %d", loads, products,
               fraction);
}

static void CheckModes(void) {
    static const int32_t ONE3[9] = { W(1), 0, 0, 0, W(1), 0, 0, 0, W(1) };
    // 2 a1 + a3, a1 + a2, a2 / 2, and in the position matrix 3 a1 + a3 + a4 and 1
    static const int32_t BY_43[9] = { W(4), W(4), W(1), W(1), W(3), W(3), 0, W(0.5), W(1.5) };
    const bool both = Vector(UNIT, 0, ONE3) && Vector(MODE_2, 0, A3) && Vector(MODE_2, 1, BY_43) &&
                      Row4(MODE_2, 0, W(1), W(1), 0) && Row4(MODE_2, 1, W(6), W(7), W(1));
    // Mode 3 leaves the clip matrix as mode 2 loaded it; mode 0 makes it A's rows, their fourth
    // number 0 and the last one's 1, times M: the fourth is m1 + m2 + m4
    const bool others = Vector(OTHER_MODES, 0, A3) && Vector(OTHER_MODES, 1, A3) &&
                        Vector(OTHER_MODES, 2, A3) && Row4(OTHER_MODES, 0, W(3), W(4), W(1)) &&
                        Row4(OTHER_MODES, 1, W(6), W(7), W(1)) &&
                        Row4(OTHER_MODES, 2, W(1), W(1), 0);
    // The scaled rows 2 a1, 3 a2 and -a3 / 2; the moved fourth row 9 4 0
    const NdsGeomSeen scaled = Expected(SCALE_2, 0);
    const bool kept = Vector(SCALE_2, 0, A3) && scaled.clip[1] == W(4) && scaled.clip[6] == W(9) &&
                      scaled.clip[8] == W(-1) && Vector(TRANS_2, 0, A3) &&
                      Row4(TRANS_2, 0, W(9), W(4), 0);
    CHECK_TRUE(SUITE, "ndsgeom: what each matrix mode changes, by hand", CHECK_NONE,
               both && others && kept, "mode 2 %d, the others %d, scale and translation %d", both,
               others, kept);
}

static void CheckStacks(void) {
    const bool pushed = Row4(PUSH_POP, 0, W(1), W(2), W(3)) &&
                        Status(PUSH_POP, 0, LEVELS_ERROR, LEVEL(2)) &&
                        Row4(PUSH_POP, 1, W(1), W(2), 0) &&
                        Status(PUSH_POP, 1, LEVELS_ERROR, LEVEL(1)) &&
                        Row4(PUSH_POP, 2, W(1), 0, 0) && Status(PUSH_POP, 2, LEVELS_ERROR, 0);
    // Entries 0 to 2 hold x 1 to 3 and the pointer is 3: by 2 it is 1, by -1 then 2, by 0 still 1
    const bool offsets = Row4(POP_OFFSET, 0, W(2), 0, 0) &&
                         Status(POP_OFFSET, 0, LEVELS_ERROR, LEVEL(1)) &&
                         Row4(POP_OFFSET, 1, W(3), 0, 0) &&
                         Status(POP_OFFSET, 1, LEVELS_ERROR, LEVEL(2)) &&
                         Row4(POP_OFFSET, 2, W(2), 0, 0) &&
                         Status(POP_OFFSET, 2, LEVELS_ERROR, LEVEL(1));
    const bool stored = Row4(STORED, 0, W(1), 0, 0) && Row4(STORED, 1, W(1), W(2), 0) &&
                        Status(STORED, 1, LEVELS_ERROR, LEVEL(1)) && Vector(BOTH_STACKS, 0, A3) &&
                        Vector(BOTH_STACKS, 1, A3) && Row4(BOTH_STACKS, 0, W(1), W(1), 0) &&
                        Status(BOTH_STACKS, 1, LEVELS_ERROR, 0);
    const bool projection = Clip(PROJECTION_STACK, 0, ONE) &&
                            Status(PROJECTION_STACK, 0, LEVELS_ERROR, PROJECTION_LEVEL) &&
                            Clip(PROJECTION_STACK, 1, M) &&
                            Status(PROJECTION_STACK, 1, LEVELS_ERROR, 0) &&
                            Clip(PROJECTION_STACK, 2, M) &&
                            Status(PROJECTION_STACK, 2, LEVELS_ERROR, 0);
    CHECK_TRUE(SUITE, "ndsgeom: pushes, pops by an offset, stores and the projection stack by hand",
               CHECK_NONE, pushed && offsets && stored && projection,
               "pushes %d, offsets %d, stores %d, projection %d", pushed, offsets, stored,
               projection);

    // Entries 0 to 30 are valid; the 32nd push writes entry 31 and leaves the pointer 32, 0 in five
    // bits; the 33rd writes entry 32, which is entry 0
    const bool full = Status(TOP, 0, LEVELS_ERROR, LEVEL(31)) &&
                      Status(TOP, 1, LEVELS_ERROR, ERROR_FLAG) &&
                      Status(ENTRY_31, 0, LEVELS_ERROR, ERROR_FLAG) &&
                      Status(ENTRY_31, 1, LEVELS_ERROR, ERROR_FLAG) &&
                      Status(UNDER, 0, ERROR_FLAG, ERROR_FLAG) &&
                      Status(UNDER, 1, ERROR_FLAG, ERROR_FLAG);
    const bool wrapped = Row4(PAST_TOP, 0, W(7), 0, 0) && Row4(PAST_TOP, 1, W(7), 0, 0) &&
                         Status(PAST_TOP, 0, ERROR_FLAG, ERROR_FLAG) &&
                         Status(PAST_TOP, 1, ERROR_FLAG, ERROR_FLAG);
    const bool cleared = Status(ACKNOWLEDGED, 0, ERROR_FLAG, ERROR_FLAG) &&
                         Status(ACKNOWLEDGED, 1, LEVELS_ERROR, 0);
    CHECK_TRUE(SUITE, "ndsgeom: the stacks' ends and the error flag by hand", CHECK_NONE,
               full && wrapped && cleared, "ends %d, wrap %d, acknowledged %d", full, wrapped,
               cleared);
}

static void CheckTests(void) {
    // (1, 2, -1, 1) times A M's rows: 4 + 2 - 4 + 3, 5 + 5 - .5 + 7, 1 - 2 + 1, 1 + 6 - 1 + 2
    const NdsGeomSeen first = Expected(POS, 0);
    const NdsGeomSeen large = Expected(POS, 1);
    const bool position = first.position[0] == W(5) && first.position[1] == W(16.5) &&
                          first.position[2] == 0 && first.position[3] == W(8) &&
                          large.position[0] == W(2000) && large.position[1] == W(-3000) &&
                          large.position[2] == W(-2) && large.position[3] == W(1);
    // x (0, 1, 0) + y (-1, 0, 0) + z (0, 0, 1) for .5, .25, -.5 is -.25, .5, -.5; a 512th is 8 of
    // 4096; 511 of 512 is 0xFF8
    const NdsGeomSeen turned = Expected(VEC, 0);
    const NdsGeomSeen small = Expected(VEC, 1);
    const NdsGeomSeen one = Expected(VEC_ONE, 0);
    const bool direction =
        turned.direction[0] == 0xFC00u && turned.direction[1] == 0x0800u &&
        turned.direction[2] == 0xF800u && small.direction[0] == 0x0008u &&
        small.direction[1] == 0xFFF8u && small.direction[2] == 0x0FF8u &&
        one.direction[0] == 0xF000u && one.direction[1] == 0xF000u && one.direction[2] == 0x0800u;
    bool box = Status(BOX_AROUND, 0, 2u, 0);
    for (uint32_t i = 0; i < 3u; ++i) {
        box = box && Status(BOX_IN, i, 2u, 2u);
    }
    for (uint32_t i = 0; i < 7u; ++i) {
        box = box && Status(BOX_OUT, i, 2u, 0);
    }
    CHECK_TRUE(SUITE, "ndsgeom: the position, vector and box tests by hand", CHECK_NONE,
               position && direction && box, "position %d, vector %d, box %d", position, direction,
               box);
}

static void CheckCounts(void) {
    // 3 a triangle, 4 a quad; strips of 4 triangles 3 + 3, of 3 quads 4 + 4; two strips of 2
    // triangles 2 (3 + 1)
    const bool whole = Counts(SEPARATE, 0, 1, 3) && Counts(SEPARATE, 1, 2, 6) &&
                       Counts(SEPARATE, 2, 2, 8) && Counts(STRIPS, 0, 4, 6) &&
                       Counts(STRIPS, 1, 3, 8) && Counts(AFRESH, 0, 4, 8) &&
                       Counts(FULL, 0, 2048, 6144) && Counts(LINE, 0, 1, 3) &&
                       Counts(ENDS, 0, 1, 3) && Counts(ENDS, 1, 1, 3);
    // Less the corners past the side, and two: 3 - 1 + 2, 3 - 2 + 2, 4 - 1 + 2, 4 - 2 + 2
    bool clipped = Counts(OUTSIDE, 0, 0, 0) && Counts(OUTSIDE, 1, 1, 3) &&
                   Counts(CORNERS, 0, 1, 3) && Counts(CORNERS, 1, 1, 5) &&
                   Counts(CORNERS, 2, 1, 4) && Counts(STRIP_CLIPPED, 0, 2, 8) &&
                   Counts(STRIP_CLIPPED, 1, 2, 10);
    for (uint32_t i = 0; i < 6u; ++i) {
        clipped = clipped && Counts(SIDES, i, 1, 4);
    }
    // VTX_10: 62 / 64 is inside and 66 / 64 is not. VTX_DIFF: .875 + 256 / 4096 = .9375 inside,
    // .9375 + 384 / 4096 = 1.03125 and its negative outside
    const bool vertices = Counts(VERTICES, 0, 1, 3) && Counts(VERTICES, 1, 1, 4) &&
                          Counts(VERTICES, 2, 0, 0) && Counts(VERTICES, 3, 0, 0) &&
                          Counts(VERTICES, 4, 0, 0) && Counts(DIFF, 0, 1, 3) &&
                          Counts(DIFF, 1, 1, 4) && Counts(DIFF, 2, 1, 4) &&
                          Counts(POS_VERTEX, 0, 0, 0) && Counts(POS_VERTEX, 1, 1, 3) &&
                          Counts(MOMENT, 0, 1, 4);
    const bool swapped = Counts(SWAPPED, 0, 0, 0) && Counts(SWAPPED, 1, 1, 3);
    CHECK_TRUE(SUITE, "ndsgeom: polygon and vertex counts by hand", CHECK_NONE,
               whole && clipped && vertices && swapped,
               "whole %d, clipped %d, vertex commands %d, swaps %d", whole, clipped, vertices,
               swapped);
}

/// Whether the next group of @p walk is the @p count words of @p want.
static bool Group(NdsGeomWalk *walk, bool packed, const uint32_t *want, uint32_t count) {
    uint32_t words[NDSGEOM_GROUP_WORDS];
    if (NdsGeomGroup(walk, packed, words) != count) {
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (words[i] != want[i]) {
            return false;
        }
    }
    return true;
}

static void CheckFifo(void) {
    // MODE 1, PUSH, PUSH, PUSH, POP 2: the first word cannot end on a PUSH, so it holds MODE alone
    static const uint32_t MODE_ALONE[] = { 0x10u, 1u };
    static const uint32_t POPPED[] = { 0x12111111u, 2u };
    static const uint32_t PUSH_ALONE[] = { 0x11u };
    // MODE 1, PUSH, IDENTITY, TRANS 1 2 3
    static const uint32_t FOUR[] = { 0x1C151110u, 1u, 0x1000u, 0x2000u, 0x3000u };
    // A list that ends on commands without parameters
    static const uint32_t BARE_END[NDSGEOM_LIST_WORDS] = { 0x11u, 0x41u };
    static const uint32_t END_ALONE[] = { 0x41u };
    NdsGeomWalk fours = { .list = SceneOf(BARE, 0)->list };
    NdsGeomWalk pops = { .list = SceneOf(BARE, 1)->list };
    NdsGeomWalk single = pops;
    NdsGeomWalk bare = { .list = BARE_END };
    const bool words = Group(&fours, true, FOUR, 5u) && Group(&fours, true, NULL, 0) &&
                       Group(&pops, true, MODE_ALONE, 2u) && Group(&pops, true, POPPED, 2u) &&
                       Group(&pops, true, NULL, 0) && Group(&single, false, MODE_ALONE, 2u) &&
                       Group(&single, false, PUSH_ALONE, 1u) &&
                       Group(&bare, true, PUSH_ALONE, 1u) && Group(&bare, true, END_ALONE, 1u) &&
                       Group(&bare, true, NULL, 0);
    // The scale's rows 2 0 0 0, 0 1 0 0, 0 0 1 0 and the translation's 1 2 -1 1, times M; and
    // (1, 2, -1, 1) times that
    static const int32_t WANT[16] = { W(4), 0, W(2), 0, W(1), W(1), 0, 0,
                                      0, W(0.5), 0, W(1), W(4), W(4.5), W(1), 0 };
    bool paths = Row4(BARE, 0, W(1), W(2), W(3)) && Status(BARE, 0, LEVELS_ERROR, LEVEL(1)) &&
                 Status(BARE, 1, LEVELS_ERROR, LEVEL(1));
    for (uint32_t i = 0; i < 3u; ++i) {
        const uint32_t of = i < 2u ? UNPACKED : PACKED;
        const NdsGeomSeen seen = Expected(of, i % 2u);
        paths = paths && Clip(of, i % 2u, WANT) && Counts(of, i % 2u, 1, 3) &&
                Status(of, i % 2u, LEVELS_ERROR, LEVEL(1)) && seen.position[0] == W(10) &&
                seen.position[1] == W(6) && seen.position[2] == W(3) && seen.position[3] == W(-1);
    }
    // Empty and less than half full, nothing else; 48 entries three times, and 200
    const bool entries = Status(IDLE, 0, 0x0FFF4001u, 0x06000000u) &&
                         Expected(HALT_BARE, 0).halted == 48u &&
                         Expected(HALT_PARAMS, 0).halted == 48u &&
                         Expected(HALT_PACKED, 0).halted == 48u &&
                         Expected(HALT_200, 0).halted == 200u;
    CHECK_TRUE(SUITE, "ndsgeom: packed words, what every path leaves and FIFO entries by hand",
               CHECK_NONE, words && paths && entries, "words %d, paths %d, entries %d", words,
               paths, entries);
}

static bool HaltTaken(uint32_t of, uint32_t halted) {
    NdsGeomSeen seen = Expected(of, 0);
    seen.halted = halted;
    return Judged(of, 0, &seen);
}

static void CheckRefused(void) {
    // Every scene takes the registers the model gives
    bool itself = true;
    for (uint32_t i = 0; i < NDSGEOM_SCENE_COUNT; ++i) {
        if ((NDSGEOM_SCENES[i].judges & NDSGEOM_HALTED) != 0u) {
            continue;
        }
        char said[192];
        NdsGeomSeen seen;
        NdsGeomExpected(&NDSGEOM_SCENES[i], &seen);
        itself = itself && NdsGeomJudge(&NDSGEOM_SCENES[i], &seen, said, sizeof(said));
    }

    // The new matrix on the right, C M for M C
    NdsGeomSeen wrong = Expected(MULT_44, 0);
    for (uint32_t i = 0; i < 16u; ++i) {
        wrong.clip[i] = A_M[i];
    }
    const bool order = !Judged(MULT_44, 0, &wrong);

    // Each product cut before the sum: 0 + 0, 1, 1 + 0
    wrong = Expected(FRACTION, 0);
    wrong.clip[0] = 0;
    wrong.clip[2] = 1;
    const bool cut = !Judged(FRACTION, 0, &wrong);

    // The vector matrix scaled as well, and one mode 1's pop did not bring back
    wrong = Expected(SCALE_2, 0);
    wrong.vector[0] = W(2);
    wrong.vector[1] = W(4);
    bool vector = !Judged(SCALE_2, 0, &wrong);
    wrong = Expected(BOTH_STACKS, 0);
    for (uint32_t i = 0; i < 9u; ++i) {
        wrong.vector[i] = i % 4u == 0u ? W(1) : 0;
    }
    vector = vector && !Judged(BOTH_STACKS, 0, &wrong);

    // The offset ignored: level 2, and x 3 there
    wrong = Expected(POP_OFFSET, 0);
    wrong.status = (wrong.status & ~LEVEL(31)) | LEVEL(2);
    bool stack = !Judged(POP_OFFSET, 0, &wrong);
    // No error flag; and one that a valid command clears
    wrong = Expected(TOP, 1);
    wrong.status &= ~ERROR_FLAG;
    stack = stack && !Judged(TOP, 1, &wrong);
    wrong = Expected(ACKNOWLEDGED, 0);
    wrong.status &= ~ERROR_FLAG;
    stack = stack && !Judged(ACKNOWLEDGED, 0, &wrong);
    // An acknowledge that leaves the projection stack's level
    wrong = Expected(ACKNOWLEDGED, 1);
    wrong.status |= PROJECTION_LEVEL;
    stack = stack && !Judged(ACKNOWLEDGED, 1, &wrong);

    // w left at 1.0; 1.0 kept as 0x1000; a box around the view volume seen
    wrong = Expected(POS, 0);
    wrong.position[3] = W(1);
    bool tests = !Judged(POS, 0, &wrong);
    wrong = Expected(VEC_ONE, 0);
    wrong.direction[0] = 0x1000u;
    tests = tests && !Judged(VEC_ONE, 0, &wrong);
    wrong = Expected(BOX_AROUND, 0);
    wrong.status |= 2u;
    tests = tests && !Judged(BOX_AROUND, 0, &wrong);

    // A strip's vertices not shared, 4 times 3; a clipped triangle's left at 3; a polygon outside
    // kept; the counts not emptied by a swap
    wrong = Expected(STRIPS, 0);
    wrong.counts = 4u | (12u << 16);
    bool counts = !Judged(STRIPS, 0, &wrong);
    wrong.counts = 1u | (3u << 16);
    counts = counts && !Judged(SIDES, 0, &wrong) && !Judged(OUTSIDE, 0, &wrong);
    wrong.counts = 2u | (6u << 16);
    counts = counts && !Judged(SWAPPED, 0, &wrong);

    // Halted, busy is bit 27, less than half full bit 25 and empty bit 26. Of 48 entries 44 to 48
    // are in the FIFO. A machine that ran them at once has none and is idle, one that counts a
    // load's command beside its parameters 3 * 17 = 51, one that counts packed words 12 + 12 = 24
    const bool halted =
        HaltTaken(HALT_BARE, 0x0A000000u | (44u << 16)) &&
        HaltTaken(HALT_BARE, 0x0A000000u | (48u << 16)) &&
        !HaltTaken(HALT_BARE, 0x0A000000u | (43u << 16)) &&
        !HaltTaken(HALT_BARE, 0x0A000000u | (49u << 16)) && !HaltTaken(HALT_BARE, 0x06000000u) &&
        !HaltTaken(HALT_BARE, 0x02000000u | (46u << 16)) &&
        !HaltTaken(HALT_PARAMS, 0x0A000000u | (51u << 16)) &&
        !HaltTaken(HALT_PACKED, 0x0A000000u | (24u << 16)) &&
        HaltTaken(HALT_200, 0x08000000u | (197u << 16)) &&
        !HaltTaken(HALT_200, 0x0A000000u | (197u << 16));
    // An engine still busy once waited for
    wrong = Expected(IDLE, 0);
    wrong.status |= 1u << 27;
    const bool idle = !Judged(IDLE, 0, &wrong);

    CHECK_TRUE(SUITE, "ndsgeom: the judge refuses wrong machines' registers and takes right ones",
               CHECK_NONE,
               itself && order && cut && vector && stack && tests && counts && halted && idle,
               "right %d, order %d, cut %d, vector %d, stack %d, tests %d, counts %d, halted %d, "
               "idle %d",
               itself, order, cut, vector, stack, tests, counts, halted, idle);
}

static void CheckTables(void) {
    // Every list ends inside its room, on no command cut short, and every case is where the names
    // above say
    uint32_t named = 0;
    bool ends = true;
    for (uint32_t i = 0; i < NDSGEOM_SCENE_COUNT; ++i) {
        named += NDSGEOM_SCENES[i].name != NULL ? 1u : 0u;
        NdsGeomWalk walk = { .list = NDSGEOM_SCENES[i].list };
        NdsGeomCommand command;
        uint32_t commands = 0;
        while (NdsGeomNext(&walk, &command)) {
            ++commands;
        }
        ends = ends && commands > 0u && walk.at < NDSGEOM_LIST_WORDS &&
               NDSGEOM_SCENES[i].list[walk.at] == 0u;
    }
    // GBATEK's table of the commands' parameters
    const bool params = NdsGeomParams(0x11u) == 0u && NdsGeomParams(0x16u) == 16u &&
                        NdsGeomParams(0x1Au) == 9u && NdsGeomParams(0x23u) == 2u &&
                        NdsGeomParams(0x70u) == 3u && NdsGeomParams(NDSGEOM_ACKNOWLEDGE) == 0u;
    CHECK_TRUE(SUITE, "ndsgeom: fifty-three cases, each list ending in its room", CHECK_NONE,
               named == CASES && CASES == 53 && ends && params,
               "cases %lu, lists %d, parameters %d",
               (unsigned long)named, ends, params);
}

void RunReferenceNdsGeom(void) {
    CheckMatrices();
    CheckModes();
    CheckStacks();
    CheckTests();
    CheckCounts();
    CheckFifo();
    CheckRefused();
    CheckTables();
}
