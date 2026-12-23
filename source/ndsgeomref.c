// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ndsgeomref.h"

#include <stdio.h>

// The commands by their numbers; each one's own address is 0x04000400 and four times it
#define MODE 0x10u
#define PUSH 0x11u
#define POP 0x12u
#define STORE 0x13u
#define RESTORE 0x14u
#define IDENTITY 0x15u
#define LOAD44 0x16u
#define LOAD43 0x17u
#define MULT44 0x18u
#define MULT43 0x19u
#define MULT33 0x1Au
#define SCALE 0x1Bu
#define TRANS 0x1Cu
#define VTX_16 0x23u
#define VTX_10 0x24u
#define VTX_XY 0x25u
#define VTX_XZ 0x26u
#define VTX_YZ 0x27u
#define VTX_DIFF 0x28u
#define ATTR 0x29u
#define BEGIN 0x40u
#define END 0x41u
#define SWAP NDSGEOM_SWAP
#define BOX_TEST 0x70u
#define POS_TEST 0x71u
#define VEC_TEST 0x72u
#define REPEAT NDSGEOM_REPEAT
#define ACKNOWLEDGE NDSGEOM_ACKNOWLEDGE

// MTX_MODE's parameter
#define PROJECTION 0u
#define POSITION 1u
#define BOTH 2u
#define TEXTURE 3u
// BEGIN_VTXS's
#define TRIANGLES 0u
#define QUADS 1u
#define TRIANGLE_STRIP 2u
#define QUAD_STRIP 3u

// POLYGON_ATTR: alpha 31, both faces shown, polygons crossing the far plane or a dot in size too
#define EVERY ((31u << 16) | (3u << 12) | (3u << 6))
// The same with neither face shown
#define NO_FACE ((31u << 16) | (3u << 12))

// Numbers with 12 bits of fraction; a vertex's three in two words, two halves in one
#define F(x) ((uint32_t)(int32_t)((x) * 4096.0))
#define PAIR(a, b) ((F(a) & 0xFFFFu) | (F(b) << 16))
#define XYZ(x, y, z) PAIR(x, y), PAIR(z, 0)
// Three 10-bit fields
#define TEN(x, y, z)                                                                             \
    (((uint32_t)(x) & 0x3FFu) | (((uint32_t)(y) & 0x3FFu) << 10) | (((uint32_t)(z) & 0x3FFu) << 20))
// A cube from a corner: the same width, height and depth, whose order GBATEK only presumes
#define CUBE(x, y, z, side) PAIR(x, y), PAIR(z, side), PAIR(side, side)
#define TRANSLATION(x, y, z) TRANS, F(x), F(y), F(z)
#define SCALING(x, y, z) SCALE, F(x), F(y), F(z)

// A's rows and M's, small numbers whose products come out whole in 4096ths
#define A44                                                                                      \
    F(1), F(2), F(0), F(1), F(0), F(1), F(3), F(0), F(2), F(0), F(1), F(0), F(1), F(1), F(0), F(2)
#define M44                                                                                      \
    F(2), F(0), F(1), F(0), F(1), F(1), F(0), F(0), F(0), F(0.5), F(0), F(1), F(0), F(3), F(0), F(1)
#define A43 F(1), F(2), F(0), F(0), F(1), F(3), F(2), F(0), F(1), F(1), F(1), F(0)
#define M43 F(2), F(0), F(1), F(1), F(1), F(0), F(0), F(0.5), F(0), F(3), F(0), F(1)
#define M33 F(2), F(0), F(1), F(1), F(1), F(0), F(0), F(0.5), F(0)
// Bits all over the 32 of an element
#define ANY44                                                                                    \
    0x00001234u, 0xFFFFCDF0u, 0x00000765u, 0x00ABCDEFu, 0xFFFEDCBAu, 0x00000001u, 0x00054321u,   \
        0xFFFFFFFFu, 0x00007FFFu, 0xFFFF8000u, 0x00000ACEu, 0x00001001u, 0x00102030u,            \
        0xFFABCDEFu, 0x00000FFFu, 0x00013579u
#define ANY43                                                                                    \
    0x00000111u, 0xFFFF2222u, 0x00033333u, 0x00004444u, 0xFFF55555u, 0x00000666u, 0x00000777u,   \
        0xFFFFF888u, 0x00009999u, 0x000AAAAAu, 0xFFFFFFFFu, 0x00CCCCCCu

#define PLAIN MODE, PROJECTION, IDENTITY, MODE, POSITION, IDENTITY
#define DRAWN PLAIN, ATTR, EVERY
#define TRIANGLE VTX_16, XYZ(-0.5, -0.5, 0), VTX_16, XYZ(0.5, -0.5, 0), VTX_16, XYZ(0, 0.5, 0)
// Two corners inside the view volume and the third where it is said
#define TO(x, y, z)                                                                              \
    BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, -0.5, 0), VTX_16, XYZ(0.25, 0.5, 0), VTX_16, XYZ(x, y, z), \
        END
#define BOX_READY PLAIN, ATTR, EVERY, BEGIN, TRIANGLES, END

#define EVERY_PATH                                                                               \
    DRAWN, BEGIN, TRIANGLES, TRIANGLE, END, MODE, PROJECTION, LOAD44, M44, MODE, POSITION,       \
        IDENTITY, TRANSLATION(1, 2, -1), SCALING(2, 1, 1), PUSH, POS_TEST, XYZ(1, 2, -1)
#define EVERY_PATH_JUDGES                                                                        \
    (NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR | NDSGEOM_POSITION | NDSGEOM_COUNTS)

const NdsGeomScene NDSGEOM_SCENES[] = {
    // ---- the matrices ----
    { .name = "MTX_IDENTITY makes a matrix 1.0 on its diagonal and nought elsewhere",
      .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR,
      .list = { MODE, PROJECTION, LOAD44, ANY44, IDENTITY, MODE, BOTH, LOAD44, ANY44, IDENTITY } },
    { .name = "MTX_LOAD_4x4 sets all sixteen elements of the position or the projection matrix",
      .judges = NDSGEOM_CLIP,
      .list = { PLAIN, LOAD44, ANY44 } },
    { .judges = NDSGEOM_CLIP, .list = { PLAIN, MODE, PROJECTION, LOAD44, ANY44 } },
    { .name = "MTX_LOAD_4x3 sets three columns and makes the fourth 0, 0, 0, 1.0",
      .judges = NDSGEOM_CLIP,
      .list = { PLAIN, LOAD44, ANY44, LOAD43, ANY43 } },
    { .name = "MTX_MULT_4x4 puts its matrix on the left of the current one",
      .judges = NDSGEOM_CLIP,
      .list = { PLAIN, LOAD44, A44, MULT44, M44 } },
    { .name = "MTX_MULT_4x3 multiplies by a matrix whose fourth column is 0, 0, 0, 1.0",
      .judges = NDSGEOM_CLIP,
      .list = { PLAIN, LOAD44, A44, MULT43, M43 } },
    { .name = "MTX_MULT_3x3 leaves the current matrix's fourth row as it is",
      .judges = NDSGEOM_CLIP,
      .list = { PLAIN, LOAD44, A44, MULT33, M33 } },
    { .name = "MTX_SCALE multiplies the current matrix's first three rows by a number each",
      .judges = NDSGEOM_CLIP,
      .list = { PLAIN, LOAD44, A44, SCALING(2, 3, -0.5) } },
    { .name = "MTX_TRANS adds the first three rows, times x, y and z, to the fourth",
      .judges = NDSGEOM_CLIP,
      .list = { PLAIN, LOAD44, A44, TRANSLATION(2, -1, 3) } },
    { .name =
          "the clip matrix is the position matrix times the projection matrix, set in any order",
      .judges = NDSGEOM_CLIP,
      .list = { MODE, PROJECTION, LOAD44, M44, MODE, POSITION, LOAD44, A44 } },
    { .judges = NDSGEOM_CLIP,
      .list = { MODE, POSITION, LOAD44, A44, MODE, PROJECTION, LOAD44, M44 } },
    { .name = "a product's four terms are added with all 24 bits of fraction, then cut to 12",
      .judges = NDSGEOM_CLIP,
      .list = { PLAIN, LOAD43, 1, 3, 3, 1, 0, 1, 0, 0, F(1), 0, 0, 0, MULT33, F(0.5), F(0.5), 0, 0,
                F(1), 0, 0, 0, F(1) } },
    // ---- the modes ----
    { .name = "in matrix mode 2 a load and a multiplication change position and vector matrix",
      .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43, MULT43, M43 } },
    { .name = "matrix modes 0, 1 and 3 leave the vector matrix, and 3 the clip matrix, as they are",
      .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43, MODE, PROJECTION, LOAD44, M44 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43, MODE, POSITION, MULT43, M43 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43, MODE, TEXTURE, LOAD44, ANY44, MULT33, M33 } },
    { .name = "MTX_SCALE in matrix mode 2 scales the position matrix and not the vector matrix",
      .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43, SCALING(2, 3, -0.5) } },
    { .name = "MTX_TRANS in matrix mode 2 leaves the nine elements of the vector matrix",
      .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43, TRANSLATION(2, -1, 3) } },
    // ---- the stacks ----
    { .name = "a push keeps the matrix and raises the stack's level, a pop by 1 takes both back",
      .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, TRANSLATION(1, 0, 0), PUSH, TRANSLATION(0, 2, 0), PUSH,
                TRANSLATION(0, 0, 3) } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, TRANSLATION(1, 0, 0), PUSH, TRANSLATION(0, 2, 0), PUSH,
                TRANSLATION(0, 0, 3), POP, 1 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, TRANSLATION(1, 0, 0), PUSH, TRANSLATION(0, 2, 0), PUSH,
                TRANSLATION(0, 0, 3), POP, 1, POP, 1 } },
    { .name = "a pop by 2 drops two levels, one by -1 goes up again, one by 0 stays",
      .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, REPEAT, 3, 2, TRANSLATION(1, 0, 0), PUSH, POP, 2 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, REPEAT, 3, 2, TRANSLATION(1, 0, 0), PUSH, POP, 2, POP, 0x3Fu } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, REPEAT, 3, 2, TRANSLATION(1, 0, 0), PUSH, POP, 2, IDENTITY, POP, 0 } },
    { .name = "a store and a restore use the entry they name and leave the level",
      .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, PUSH, TRANSLATION(1, 0, 0), STORE, 5, TRANSLATION(0, 2, 0), STORE, 30,
                IDENTITY, RESTORE, 5 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, PUSH, TRANSLATION(1, 0, 0), STORE, 5, TRANSLATION(0, 2, 0), STORE, 30,
                IDENTITY, RESTORE, 30 } },
    { .name = "in matrix mode 1 the stack commands keep and bring back the vector matrix too",
      .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR | NDSGEOM_LEVELS,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43, MODE, POSITION, PUSH, MODE, BOTH, IDENTITY, MODE,
                POSITION, POP, 1 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_VECTOR | NDSGEOM_LEVELS,
      .list = { PLAIN, MODE, BOTH, LOAD43, A43, MODE, POSITION, STORE, 7, MODE, BOTH, IDENTITY,
                MODE, POSITION, RESTORE, 7 } },
    { .name = "the projection stack has one entry and a level of its own, whatever the parameters",
      .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, MODE, PROJECTION, LOAD44, M44, PUSH, IDENTITY } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, MODE, PROJECTION, LOAD44, M44, PUSH, IDENTITY, POP, 5 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, MODE, PROJECTION, LOAD44, M44, STORE, 9, IDENTITY, RESTORE, 4 } },
    { .name = "31 pushes raise the level to 31 with no error, and the 32nd sets the error flag",
      .judges = NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, REPEAT, 31, 1, PUSH } },
    { .judges = NDSGEOM_LEVELS | NDSGEOM_ERROR, .list = { PLAIN, REPEAT, 32, 1, PUSH } },
    { .name = "a store to entry 31 and a restore from it each set the error flag",
      .judges = NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .list = { PLAIN, STORE, 31 } },
    { .judges = NDSGEOM_LEVELS | NDSGEOM_ERROR, .list = { PLAIN, RESTORE, 31 } },
    { .name = "a pop from an empty stack sets the error flag",
      .judges = NDSGEOM_ERROR,
      .list = { PLAIN, POP, 1 } },
    { .judges = NDSGEOM_ERROR, .list = { PLAIN, MODE, PROJECTION, POP, 1 } },
    { .name = "a push past the top of a stack sets the error flag and lands in entry 0",
      .judges = NDSGEOM_CLIP | NDSGEOM_ERROR,
      .list = { PLAIN, REPEAT, 32, 1, PUSH, TRANSLATION(7, 0, 0), PUSH, IDENTITY, RESTORE, 0 } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_ERROR,
      .list = { PLAIN, MODE, PROJECTION, PUSH, TRANSLATION(7, 0, 0), PUSH, IDENTITY, RESTORE, 0 } },
    { .name =
          "the error flag stays until 1 is written to it, which empties the projection stack too",
      .judges = NDSGEOM_ERROR,
      .list = { PLAIN, STORE, 31, PUSH, POP, 1 } },
    { .judges = NDSGEOM_ERROR | NDSGEOM_LEVELS,
      .list = { PLAIN, STORE, 31, MODE, PROJECTION, PUSH, ACKNOWLEDGE } },
    // ---- the tests ----
    { .name = "POS_TEST gives a position times the clip matrix, all four coordinates",
      .judges = NDSGEOM_POSITION,
      .list = { MODE, PROJECTION, LOAD44, M44, MODE, POSITION, LOAD44, A44, POS_TEST,
                XYZ(1, 2, -1) } },
    { .judges = NDSGEOM_POSITION,
      .list = { PLAIN, SCALING(1000, -3000, 0.5), POS_TEST, XYZ(2, 1, -4) } },
    { .name = "VEC_TEST gives a direction times the vector matrix, the translation left out",
      .judges = NDSGEOM_DIRECTION,
      .list = { PLAIN, MODE, BOTH, LOAD43, F(0), F(1), F(0), F(-1), F(0), F(0), F(0), F(0), F(1),
                F(3), F(3), F(3), VEC_TEST, TEN(256, 128, -256) } },
    { .judges = NDSGEOM_DIRECTION,
      .list = { PLAIN, MODE, BOTH, IDENTITY, VEC_TEST, TEN(1, -1, 511) } },
    { .name = "VEC_TEST has no whole part: 1.0 comes back as -1.0",
      .judges = NDSGEOM_DIRECTION,
      .list = { PLAIN, MODE, BOTH, IDENTITY, MULT33, F(2), 0, 0, 0, F(2), 0, 0, 0, F(2), VEC_TEST,
                TEN(256, -256, 128) } },
    { .name = "BOX_TEST says 1 for a box in the view volume and for one partly in it",
      .judges = NDSGEOM_BOX,
      .list = { BOX_READY, BOX_TEST, CUBE(-0.5, -0.5, -0.5, 1) } },
    { .judges = NDSGEOM_BOX, .list = { BOX_READY, BOX_TEST, CUBE(0.5, -0.5, -0.5, 1) } },
    { .judges = NDSGEOM_BOX,
      .list = { BOX_READY, TRANSLATION(4, 0, 0), BOX_TEST, CUBE(-4.5, -0.5, -0.5, 1) } },
    { .name = "BOX_TEST says 0 for a box beyond any one side of the view volume",
      .judges = NDSGEOM_BOX,
      .list = { BOX_READY, BOX_TEST, CUBE(2, -0.5, -0.5, 1) } },
    { .judges = NDSGEOM_BOX, .list = { BOX_READY, BOX_TEST, CUBE(-3, -0.5, -0.5, 1) } },
    { .judges = NDSGEOM_BOX, .list = { BOX_READY, BOX_TEST, CUBE(-0.5, 2, -0.5, 1) } },
    { .judges = NDSGEOM_BOX, .list = { BOX_READY, BOX_TEST, CUBE(-0.5, -3, -0.5, 1) } },
    { .judges = NDSGEOM_BOX, .list = { BOX_READY, BOX_TEST, CUBE(-0.5, -0.5, 2, 1) } },
    { .judges = NDSGEOM_BOX, .list = { BOX_READY, BOX_TEST, CUBE(-0.5, -0.5, -3, 1) } },
    { .judges = NDSGEOM_BOX,
      .list = { BOX_READY, TRANSLATION(4, 0, 0), BOX_TEST, CUBE(-0.5, -0.5, -0.5, 1) } },
    { .name = "BOX_TEST says 0 for a box with the whole view volume inside it",
      .judges = NDSGEOM_BOX,
      .list = { BOX_READY, BOX_TEST, CUBE(-2, -2, -2, 4) } },
    // ---- the counts ----
    { .name = "separate triangles count 3 vertices each and separate quads 4",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, TRIANGLE, END } },
    { .judges = NDSGEOM_COUNTS, .list = { DRAWN, BEGIN, TRIANGLES, TRIANGLE, TRIANGLE, END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, QUADS, REPEAT, 2, 4, VTX_16, XYZ(-0.5, 0.5, 0), VTX_16,
                XYZ(-0.5, -0.5, 0), VTX_16, XYZ(0.5, -0.5, 0), VTX_16, XYZ(0.5, 0.5, 0), END } },
    { .name = "a triangle strip counts one more vertex a triangle and a quad strip two more a quad",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLE_STRIP, VTX_16, XYZ(-0.75, 0.5, 0), VTX_16,
                XYZ(-0.5, -0.5, 0), VTX_16, XYZ(-0.25, 0.5, 0), VTX_16, XYZ(0, -0.5, 0), VTX_16,
                XYZ(0.25, 0.5, 0), VTX_16, XYZ(0.5, -0.5, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, QUAD_STRIP, VTX_16, XYZ(-0.75, 0.5, 0), VTX_16, XYZ(-0.75, -0.5, 0),
                VTX_16, XYZ(-0.25, 0.5, 0), VTX_16, XYZ(-0.25, -0.5, 0), VTX_16, XYZ(0.25, 0.5, 0),
                VTX_16, XYZ(0.25, -0.5, 0), VTX_16, XYZ(0.75, 0.5, 0), VTX_16, XYZ(0.75, -0.5, 0),
                END } },
    { .name = "BEGIN_VTXS starts a strip afresh, with no vertex of the strip before it",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, REPEAT, 2, 6, BEGIN, TRIANGLE_STRIP, VTX_16, XYZ(-0.75, 0.5, 0), VTX_16,
                XYZ(-0.5, -0.5, 0), VTX_16, XYZ(-0.25, 0.5, 0), VTX_16, XYZ(0, -0.5, 0), END } },
    { .name = "2048 triangles count 2048 polygons and 6144 vertices, the most there are",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, REPEAT, 2048, 3, VTX_10, TEN(-2, -2, 0), VTX_10,
                TEN(2, -2, 0), VTX_10, TEN(0, 2, 0), END } },
    { .name = "a polygon wholly outside the view volume counts nothing",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(2, -0.5, 0), VTX_16, XYZ(3, -0.5, 0), VTX_16,
                XYZ(2.5, 0.5, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, TRIANGLE, VTX_16, XYZ(-0.5, 2, 0), VTX_16, XYZ(0.5, 2, 0),
                VTX_16, XYZ(0, 3, 0), END } },
    { .name = "a corner past any side of the view volume is counted as two on its edges",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, TO(1.5, 0, 0) } },
    { .judges = NDSGEOM_COUNTS, .list = { DRAWN, TO(-1.5, 0, 0) } },
    { .judges = NDSGEOM_COUNTS, .list = { DRAWN, TO(0, 1.5, 0) } },
    { .judges = NDSGEOM_COUNTS, .list = { DRAWN, TO(0.5, -1.5, 0) } },
    { .judges = NDSGEOM_COUNTS, .list = { DRAWN, TO(0.5, -0.5, 1.5) } },
    { .judges = NDSGEOM_COUNTS, .list = { DRAWN, TO(0.5, -0.5, -1.5) } },
    { .name = "corners past one side are all replaced by two: a triangle keeps 3, a quad 5 or 4",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, 0, 0), VTX_16, XYZ(1.5, -0.5, 0), VTX_16,
                XYZ(1.5, 0.5, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, QUADS, VTX_16, XYZ(-0.5, 0.5, 0), VTX_16, XYZ(-0.5, -0.5, 0), VTX_16,
                XYZ(0.5, -0.5, 0), VTX_16, XYZ(1.5, 0.5, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, QUADS, VTX_16, XYZ(-0.5, 0.5, 0), VTX_16, XYZ(-0.5, -0.5, 0), VTX_16,
                XYZ(1.5, -0.5, 0), VTX_16, XYZ(1.5, 0.5, 0), END } },
    { .name = "a strip whose polygons are all clipped counts each one's vertices apart",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLE_STRIP, VTX_16, XYZ(-0.5, 0.5, 0), VTX_16, XYZ(-0.5, -0.5, 0),
                VTX_16, XYZ(1.5, 0.5, 0), VTX_16, XYZ(0.5, -0.5, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, QUAD_STRIP, VTX_16, XYZ(-0.5, 0.5, 0), VTX_16, XYZ(-0.5, -0.5, 0),
                VTX_16, XYZ(0, 1.5, 0), VTX_16, XYZ(0, -0.5, 0), VTX_16, XYZ(0.5, 0.5, 0), VTX_16,
                XYZ(0.5, -0.5, 0), END } },
    { .name = "a line, a triangle with one corner given twice, is kept with neither face shown",
      .judges = NDSGEOM_COUNTS,
      .list = { PLAIN, ATTR, NO_FACE, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, -0.5, 0), VTX_16,
                XYZ(0.5, 0.5, 0), VTX_16, XYZ(0.5, 0.5, 0), END } },
    { .name = "END_VTXS does nothing: it may be left out or come between a triangle's vertices",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, TRIANGLE } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, -0.5, 0), END, VTX_16,
                XYZ(0.5, -0.5, 0), END, END, VTX_16, XYZ(0, 0.5, 0), END } },
    // Each vertex command by what leaves the view volume: nothing, a corner or the whole triangle
    { .name = "each vertex command sets the coordinates it names and keeps the others",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_10, TEN(-32, -32, 0), VTX_10, TEN(32, -32, 0), VTX_10,
                TEN(62, 32, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_10, TEN(-32, -32, 0), VTX_10, TEN(32, -32, 0), VTX_10,
                TEN(66, 32, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, -0.5, 2), VTX_XY, PAIR(0.5, -0.5),
                VTX_XY, PAIR(0, 0.5), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, 2, 0), VTX_XZ, PAIR(0.5, 0), VTX_XZ,
                PAIR(0, 0.5), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(2, -0.5, 0), VTX_YZ, PAIR(0.5, 0), VTX_YZ,
                PAIR(0, 0.5), END } },
    { .name = "VTX_DIFF adds its 9 bits of fraction, an eighth of them, to the vertex before it",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, -0.5, 0), VTX_16, XYZ(0.875, -0.5, 0),
                VTX_DIFF, TEN(256, 511, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, -0.5, 0), VTX_16, XYZ(0.9375, -0.5, 0),
                VTX_DIFF, TEN(384, 511, 0), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(0.5, -0.5, 0), VTX_16, XYZ(-0.9375, -0.5, 0),
                VTX_DIFF, TEN(-384, 511, 0), END } },
    { .name = "POS_TEST leaves its coordinates as the vertex before the next one",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, POS_TEST, XYZ(0, 0, 2), BEGIN, TRIANGLES, VTX_XY, PAIR(-0.5, -0.5), VTX_XY,
                PAIR(0.5, -0.5), VTX_XY, PAIR(0, 0.5), END } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, -0.5, 2), VTX_XY, PAIR(0.5, -0.5),
                VTX_XY, PAIR(0, 0.5), END, POS_TEST, XYZ(0, 0, 0), BEGIN, TRIANGLES, VTX_XY,
                PAIR(-0.5, -0.5), VTX_XY, PAIR(0.5, -0.5), VTX_XY, PAIR(0, 0.5), END } },
    { .name = "a vertex goes through the clip matrix there is when its command comes",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, VTX_16, XYZ(-0.5, -0.5, 0), VTX_16, XYZ(0.5, -0.5, 0),
                TRANSLATION(1, 0, 0), VTX_16, XYZ(0.25, 0.5, 0), END } },
    { .name = "SWAP_BUFFERS empties the counts, and they start again from nought",
      .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, TRIANGLE, TRIANGLE, END, SWAP, 0 } },
    { .judges = NDSGEOM_COUNTS,
      .list = { DRAWN, BEGIN, TRIANGLES, TRIANGLE, TRIANGLE, END, SWAP, 0, BEGIN, TRIANGLES,
                TRIANGLE, END } },
    // ---- the command FIFO ----
    { .name =
          "commands and their parameters, a word each at 0x04000400, do what their addresses do",
      .judges = EVERY_PATH_JUDGES,
      .path = NDSGEOM_ADDRESSES,
      .list = { EVERY_PATH } },
    { .judges = EVERY_PATH_JUDGES, .path = NDSGEOM_UNPACKED, .list = { EVERY_PATH } },
    { .name = "up to four commands packed in a word at 0x04000400, then their parameters in order",
      .judges = EVERY_PATH_JUDGES,
      .path = NDSGEOM_PACKED,
      .list = { EVERY_PATH } },
    { .name = "commands without parameters take no word when packed under one that has some",
      .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .path = NDSGEOM_PACKED,
      .list = { MODE, POSITION, PUSH, IDENTITY, TRANSLATION(1, 2, 3) } },
    { .judges = NDSGEOM_CLIP | NDSGEOM_LEVELS | NDSGEOM_ERROR,
      .path = NDSGEOM_PACKED,
      .list = { MODE, POSITION, PUSH, PUSH, PUSH, POP, 2 } },
    { .name = "an idle engine has an empty FIFO, less than half full, and none of its busy bits",
      .judges = NDSGEOM_IDLE,
      .list = { PLAIN, LOAD44, A44, MULT44, M44, PUSH, POP, 1, POS_TEST, XYZ(1, 2, -1) } },
    { .name =
          "while a swap waits for V-Blank the engine is busy and the FIFO keeps an entry a command",
      .judges = NDSGEOM_HALTED | NDSGEOM_IDLE,
      .list = { REPEAT, 48, 1, IDENTITY } },
    { .name = "a command with parameters takes a FIFO entry for each of them and none for itself",
      .judges = NDSGEOM_HALTED | NDSGEOM_IDLE,
      .list = { REPEAT, 3, 1, LOAD44, A44 } },
    { .name = "packed commands take the FIFO entries they would take one by one",
      .judges = NDSGEOM_HALTED | NDSGEOM_IDLE,
      .path = NDSGEOM_PACKED,
      .list = { REPEAT, 12, 4, IDENTITY, IDENTITY, IDENTITY, MODE, POSITION } },
    { .name = "with 200 entries waiting the FIFO is neither less than half full nor full",
      .judges = NDSGEOM_HALTED | NDSGEOM_IDLE,
      .list = { REPEAT, 200, 1, IDENTITY } },
};

const uint32_t NDSGEOM_SCENE_COUNT = sizeof(NDSGEOM_SCENES) / sizeof(NDSGEOM_SCENES[0]);

// ---- a list's commands ----

uint32_t NdsGeomParams(uint32_t id) {
    static const uint8_t PARAMS[0x73] = {
        [MODE] = 1,      [POP] = 1,       [STORE] = 1,     [RESTORE] = 1,  [LOAD44] = 16,
        [LOAD43] = 12,   [MULT44] = 16,   [MULT43] = 12,   [MULT33] = 9,   [SCALE] = 3,
        [TRANS] = 3,     [VTX_16] = 2,    [VTX_10] = 1,    [VTX_XY] = 1,   [VTX_XZ] = 1,
        [VTX_YZ] = 1,    [VTX_DIFF] = 1,  [ATTR] = 1,      [BEGIN] = 1,    [SWAP] = 1,
        [BOX_TEST] = 3,  [POS_TEST] = 2,  [VEC_TEST] = 1,
    };
    return id < sizeof(PARAMS) ? PARAMS[id] : 0u;
}

bool NdsGeomNext(NdsGeomWalk *walk, NdsGeomCommand *command) {
    if (walk->passes_left > 0u && walk->commands_left == 0u) {
        --walk->passes_left;
        if (walk->passes_left > 0u) {
            walk->at = walk->loop_at;
            walk->commands_left = walk->loop_commands;
        }
    }
    if (walk->at + 3u <= NDSGEOM_LIST_WORDS && walk->list[walk->at] == NDSGEOM_REPEAT) {
        walk->passes_left = walk->list[walk->at + 1u];
        walk->loop_commands = walk->list[walk->at + 2u];
        walk->commands_left = walk->loop_commands;
        walk->at += 3u;
        walk->loop_at = walk->at;
    }
    if (walk->at >= NDSGEOM_LIST_WORDS || walk->list[walk->at] == 0u) {
        return false;
    }
    command->id = walk->list[walk->at];
    command->params = NdsGeomParams(command->id);
    if (walk->at + 1u + command->params > NDSGEOM_LIST_WORDS) {
        return false;
    }
    command->param = &walk->list[walk->at] + 1;
    walk->at += 1u + command->params;
    if (walk->passes_left > 0u) {
        --walk->commands_left;
    }
    return true;
}

uint32_t NdsGeomGroup(NdsGeomWalk *walk, bool packed, uint32_t out[NDSGEOM_GROUP_WORDS]) {
    NdsGeomWalk ahead = *walk;
    NdsGeomCommand command;
    uint32_t commands = 0;
    uint32_t words = 1u;
    uint32_t taken = 0;
    out[0] = 0;
    for (uint32_t i = 0; i < (packed ? 4u : 1u) && NdsGeomNext(&ahead, &command); ++i) {
        commands |= command.id << (i * 8u);
        for (uint32_t k = 0; k < command.params; ++k) {
            out[words++] = command.param[k];
        }
        // The group ends on its first command, or on a later one that has parameters
        if (i == 0u || command.params > 0u) {
            out[0] = commands;
            taken = words;
            *walk = ahead;
        }
    }
    return taken;
}

// ---- the model ----

typedef struct {
    int32_t m[16];
} Matrix;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t z;
    int32_t w;
} Corner;

typedef struct {
    uint32_t mode;
    Matrix projection;
    Matrix position;
    Matrix vector;
    Matrix texture;
    Matrix projection_stack;
    Matrix position_stack[32];
    Matrix vector_stack[32];
    // The position and vector stacks' pointer, 6 bits, and the projection stack's, one
    uint32_t level;
    uint32_t projection_level;
    bool error;
    // The vertex registers, the corners waiting for their polygon, and whether the strip's polygon
    // before this one is stored as it came
    int32_t at[3];
    Corner corner[4];
    uint32_t corners;
    uint32_t primitive;
    bool shared;
    uint32_t polygons;
    uint32_t vertices;
    int32_t tested[4];
    uint16_t direction[3];
    bool box;
    uint32_t entries;
} Engine;

static const Matrix UNIT = { { 4096, 0, 0, 0, 0, 4096, 0, 0, 0, 0, 4096, 0, 0, 0, 0, 4096 } };

/// @p value's lowest @p bits as a signed number.
static int32_t Signed(uint32_t value, uint32_t bits) {
    const uint32_t sign = 1u << (bits - 1u);
    const uint32_t low = value & (sign | (sign - 1u));
    return (int32_t)((int64_t)(low ^ sign) - (int64_t)sign);
}

/// @p value shifted right by @p bits, the sign with it.
static int32_t Shifted(int64_t value, uint32_t bits) {
    const int64_t step = (int64_t)1 << bits;
    const int64_t whole = value >= 0 ? value / step : -((step - 1 - value) / step);
    return Signed((uint32_t)((uint64_t)whole & 0xFFFFFFFFu), 32u);
}

/// @p a times @p b: each element's four products added whole, then shifted right by 12.
static Matrix Product(const Matrix *a, const Matrix *b) {
    Matrix c;
    for (uint32_t row = 0; row < 4u; ++row) {
        for (uint32_t column = 0; column < 4u; ++column) {
            int64_t sum = 0;
            for (uint32_t k = 0; k < 4u; ++k) {
                sum += (int64_t)a->m[row * 4u + k] * b->m[k * 4u + column];
            }
            c.m[row * 4u + column] = Shifted(sum, 12u);
        }
    }
    return c;
}

/// The 4x4 matrix a load's or a multiplication's parameters stand for.
static Matrix Given(const NdsGeomCommand *command) {
    Matrix given = UNIT;
    const bool four = command->id == LOAD44 || command->id == MULT44;
    for (uint32_t i = 0; i < command->params; ++i) {
        const int32_t value = Signed(command->param[i], 32u);
        if (command->id == SCALE) {
            given.m[i * 5u] = value;
        } else if (command->id == TRANS) {
            given.m[12u + i] = value;
        } else {
            given.m[four ? i : (i / 3u) * 4u + i % 3u] = value;
        }
    }
    return given;
}

/// Sets the matrices the mode names to @p given, or puts it on their left.
static void Apply(Engine *engine, const NdsGeomCommand *command) {
    const Matrix given = Given(command);
    const bool load =
        command->id == IDENTITY || command->id == LOAD44 || command->id == LOAD43;
    Matrix *const first = engine->mode == PROJECTION ? &engine->projection
                          : engine->mode == TEXTURE  ? &engine->texture
                                                     : &engine->position;
    *first = load ? given : Product(&given, first);
    if (engine->mode == BOTH && command->id != SCALE) {
        engine->vector = load ? given : Product(&given, &engine->vector);
    }
}

static void Stack(Engine *engine, const NdsGeomCommand *command) {
    const uint32_t param = command->params > 0u ? command->param[0] : 0u;
    const bool write = command->id == PUSH || command->id == STORE;
    if (engine->mode == TEXTURE) {
        // Its stack and pointer show in no register
        return;
    }
    if (engine->mode == PROJECTION) {
        uint32_t entry = 0;
        if (command->id == PUSH) {
            entry = engine->projection_level;
            engine->projection_level ^= 1u;
        } else if (command->id == POP) {
            engine->projection_level ^= 1u;
            entry = engine->projection_level;
        }
        engine->error = engine->error || entry != 0u;
        if (write) {
            engine->projection_stack = engine->projection;
        } else {
            engine->projection = engine->projection_stack;
        }
        return;
    }
    uint32_t entry = param & 31u;
    if (command->id == PUSH) {
        entry = engine->level;
        engine->level = (engine->level + 1u) & 63u;
    } else if (command->id == POP) {
        engine->level = (engine->level - param) & 63u;
        entry = engine->level;
    }
    engine->error = engine->error || entry >= 31u;
    if (write) {
        engine->position_stack[entry & 31u] = engine->position;
        engine->vector_stack[entry & 31u] = engine->vector;
    } else {
        engine->position = engine->position_stack[entry & 31u];
        engine->vector = engine->vector_stack[entry & 31u];
    }
}

/// The vertex registers, and 1.0, times the clip matrix.
static Corner Clipped(const Engine *engine) {
    const Matrix clip = Product(&engine->position, &engine->projection);
    int32_t out[4];
    for (uint32_t column = 0; column < 4u; ++column) {
        int64_t sum = (int64_t)clip.m[12u + column] * 4096;
        for (uint32_t k = 0; k < 3u; ++k) {
            sum += (int64_t)engine->at[k] * clip.m[k * 4u + column];
        }
        out[column] = Shifted(sum, 12u);
    }
    return (Corner){ out[0], out[1], out[2], out[3] };
}

/// How far @p corner is past side @p side of the view volume, more than 0 when it is.
static int64_t Past(const Corner *corner, uint32_t side) {
    const int32_t along = side < 2u ? corner->x : side < 4u ? corner->y : corner->z;
    return (side % 2u == 0u ? (int64_t)along : -(int64_t)along) - corner->w;
}

/// Counts the polygon of the @p count corners. No scene has one that crosses two sides, nor a strip
/// with a clipped polygon beside a whole one, whose shared vertices GBATEK does not say.
static void Polygon(Engine *engine, uint32_t count) {
    uint32_t replaced = 0;
    for (uint32_t side = 0; side < 6u; ++side) {
        uint32_t past = 0;
        for (uint32_t i = 0; i < count; ++i) {
            past += Past(&engine->corner[i], side) > 0 ? 1u : 0u;
        }
        if (past == count) {
            engine->shared = false;
            return;
        }
        replaced += past;
    }
    ++engine->polygons;
    if (replaced > 0u) {
        engine->vertices += count - replaced + 2u;
        engine->shared = false;
    } else {
        engine->vertices += engine->shared ? count - 2u : count;
        engine->shared = engine->primitive >= TRIANGLE_STRIP;
    }
}

static void Vertex(Engine *engine, const NdsGeomCommand *command) {
    const uint32_t word = command->param[0];
    const int32_t low = Signed(word, 16u);
    const int32_t high = Signed(word >> 16, 16u);
    switch (command->id) {
    case VTX_16:
        engine->at[0] = low;
        engine->at[1] = high;
        engine->at[2] = Signed(command->param[1], 16u);
        break;
    case VTX_XY:
        engine->at[0] = low;
        engine->at[1] = high;
        break;
    case VTX_XZ:
        engine->at[0] = low;
        engine->at[2] = high;
        break;
    case VTX_YZ:
        engine->at[1] = low;
        engine->at[2] = high;
        break;
    default:
        // Three fields of 10 bits: VTX_10's have 6 bits of fraction, VTX_DIFF's end at the 12th
        for (uint32_t i = 0; i < 3u; ++i) {
            const int32_t field = Signed(word >> (i * 10u), 10u);
            engine->at[i] = command->id == VTX_10 ? field * 64 : engine->at[i] + field;
        }
        break;
    }
    engine->corner[engine->corners++] = Clipped(engine);
    const uint32_t count = engine->primitive % 2u == 0u ? 3u : 4u;
    if (engine->corners < count) {
        return;
    }
    Polygon(engine, count);
    engine->corners = 0;
    if (engine->primitive >= TRIANGLE_STRIP) {
        engine->corner[0] = engine->corner[count - 2u];
        engine->corner[1] = engine->corner[count - 1u];
        engine->corners = 2u;
    }
}

/// BOX_TEST for the boxes the scenes have, still along the axes in clip coordinates and with w 1.0:
/// some of a face is inside when the box meets the view volume and does not hold all of it.
static bool Box(Engine *engine, const uint32_t *param) {
    const int32_t from[3] = { Signed(param[0], 16u), Signed(param[0] >> 16, 16u),
                              Signed(param[1], 16u) };
    const int32_t size[3] = { Signed(param[1] >> 16, 16u), Signed(param[2], 16u),
                              Signed(param[2] >> 16, 16u) };
    Corner end[2];
    for (uint32_t i = 0; i < 2u; ++i) {
        for (uint32_t k = 0; k < 3u; ++k) {
            engine->at[k] = from[k] + (i == 0u ? 0 : size[k]);
        }
        end[i] = Clipped(engine);
    }
    bool holds = true;
    for (uint32_t side = 0; side < 6u; ++side) {
        const int64_t a = Past(&end[0], side);
        const int64_t b = Past(&end[1], side);
        if (a > 0 && b > 0) {
            // Both ends past the same side
            return false;
        }
        holds = holds && (a > 0 || b > 0);
    }
    return !holds;
}

static void Direction(Engine *engine, uint32_t word) {
    for (uint32_t column = 0; column < 3u; ++column) {
        int64_t sum = 0;
        for (uint32_t k = 0; k < 3u; ++k) {
            sum += (int64_t)Signed(word >> (k * 10u), 10u) * engine->vector.m[k * 4u + column];
        }
        // 9 and 12 bits of fraction to 12, one bit of sign over them, four times
        const uint32_t result = (uint32_t)Shifted(sum, 9u) & 0x1FFFu;
        engine->direction[column] = (uint16_t)(result | ((result & 0x1000u) != 0u ? 0xF000u : 0u));
    }
}

static void Execute(Engine *engine, const NdsGeomCommand *command) {
    engine->entries += command->params > 0u ? command->params : 1u;
    switch (command->id) {
    case MODE:
        engine->mode = command->param[0] & 3u;
        break;
    case PUSH:
    case POP:
    case STORE:
    case RESTORE:
        Stack(engine, command);
        break;
    case IDENTITY:
    case LOAD44:
    case LOAD43:
    case MULT44:
    case MULT43:
    case MULT33:
    case SCALE:
    case TRANS:
        Apply(engine, command);
        break;
    case VTX_16:
    case VTX_10:
    case VTX_XY:
    case VTX_XZ:
    case VTX_YZ:
    case VTX_DIFF:
        Vertex(engine, command);
        break;
    case BEGIN:
        engine->primitive = command->param[0] & 3u;
        engine->corners = 0;
        engine->shared = false;
        break;
    case SWAP:
        engine->polygons = 0;
        engine->vertices = 0;
        break;
    case BOX_TEST:
        engine->box = Box(engine, command->param);
        break;
    case POS_TEST: {
        engine->at[0] = Signed(command->param[0], 16u);
        engine->at[1] = Signed(command->param[0] >> 16, 16u);
        engine->at[2] = Signed(command->param[1], 16u);
        const Corner tested = Clipped(engine);
        engine->tested[0] = tested.x;
        engine->tested[1] = tested.y;
        engine->tested[2] = tested.z;
        engine->tested[3] = tested.w;
        break;
    }
    case VEC_TEST:
        Direction(engine, command->param[0]);
        break;
    case ACKNOWLEDGE:
        engine->error = false;
        engine->projection_level = 0;
        break;
    default:
        // END_VTXS does nothing, and what POLYGON_ATTR sets no scene's counts differ by
        break;
    }
}

// GXSTAT
#define STATUS_TEST_BUSY (1u << 0)
#define STATUS_BOX (1u << 1)
#define STATUS_LEVEL_SHIFT 8u
#define STATUS_PROJECTION_SHIFT 13u
#define STATUS_LEVELS (0x3Fu << STATUS_LEVEL_SHIFT)
#define STATUS_STACK_BUSY (1u << 14)
#define STATUS_ERROR (1u << 15)
#define STATUS_ENTRIES_SHIFT 16u
#define STATUS_ENTRIES (0x1FFu << STATUS_ENTRIES_SHIFT)
#define STATUS_UNDER_HALF (1u << 25)
#define STATUS_EMPTY (1u << 26)
#define STATUS_BUSY (1u << 27)
#define STATUS_FIFO (STATUS_ENTRIES | STATUS_UNDER_HALF | STATUS_EMPTY | STATUS_BUSY)
#define STATUS_IDLE (STATUS_TEST_BUSY | STATUS_STACK_BUSY | STATUS_FIFO)
#define FIFO_HALF 128u

void NdsGeomExpected(const NdsGeomScene *scene, NdsGeomSeen *out) {
    Engine engine = {
        .mode = BOTH, .projection = UNIT, .position = UNIT, .vector = UNIT, .texture = UNIT
    };
    NdsGeomWalk walk = { .list = scene->list };
    NdsGeomCommand command;
    while (NdsGeomNext(&walk, &command)) {
        Execute(&engine, &command);
    }
    *out = (NdsGeomSeen){ .counts = engine.polygons | (engine.vertices << 16),
                          .halted = engine.entries };
    const Matrix clip = Product(&engine.position, &engine.projection);
    for (uint32_t i = 0; i < 16u; ++i) {
        out->clip[i] = clip.m[i];
    }
    for (uint32_t i = 0; i < 9u; ++i) {
        out->vector[i] = engine.vector.m[(i / 3u) * 4u + i % 3u];
    }
    for (uint32_t i = 0; i < 4u; ++i) {
        out->position[i] = engine.tested[i];
    }
    for (uint32_t i = 0; i < 3u; ++i) {
        out->direction[i] = engine.direction[i];
    }
    out->status = STATUS_EMPTY | STATUS_UNDER_HALF | (engine.box ? STATUS_BOX : 0u) |
                  ((engine.level & 31u) << STATUS_LEVEL_SHIFT) |
                  (engine.projection_level << STATUS_PROJECTION_SHIFT) |
                  (engine.error ? STATUS_ERROR : 0u);
}

// ---- the judge ----

/// Whether the @p count elements are the same; the first that is not goes to @p out.
static bool Same(const char *what, const int32_t *seen, const int32_t *want, uint32_t count,
                 char *out, size_t out_size) {
    for (uint32_t i = 0; i < count; ++i) {
        if (seen[i] != want[i]) {
            snprintf(out, out_size, "%s %lu is 0x%08lx, 0x%08lx wanted", what, (unsigned long)i,
                     (unsigned long)(uint32_t)seen[i], (unsigned long)(uint32_t)want[i]);
            return false;
        }
    }
    return true;
}

static bool SameBits(const char *what, uint32_t seen, uint32_t want, uint32_t mask, char *out,
                     size_t out_size) {
    if (((seen ^ want) & mask) == 0u) {
        return true;
    }
    snprintf(out, out_size, "%s: GXSTAT is 0x%08lx, 0x%08lx wanted in the bits 0x%08lx", what,
             (unsigned long)seen, (unsigned long)(want & mask), (unsigned long)mask);
    return false;
}

/// GXSTAT while the engine stood still with @p sent entries behind the swap: at most four of them
/// in the pipe, which may hold the swap too.
static bool Halted(uint32_t status, uint32_t sent, char *out, size_t out_size) {
    const uint32_t entries = (status & STATUS_ENTRIES) >> STATUS_ENTRIES_SHIFT;
    if (entries > sent || entries + NDSGEOM_PIPE < sent) {
        snprintf(out, out_size, "the FIFO has %lu entries of the %lu sent, at most %u in the pipe",
                 (unsigned long)entries, (unsigned long)sent, (unsigned)NDSGEOM_PIPE);
        return false;
    }
    return SameBits("while the swap waits", status,
                    STATUS_BUSY | (sent < FIFO_HALF ? STATUS_UNDER_HALF : 0u),
                    STATUS_BUSY | STATUS_EMPTY | STATUS_UNDER_HALF, out, out_size);
}

bool NdsGeomJudge(const NdsGeomScene *scene, const NdsGeomSeen *seen, char *out, size_t out_size) {
    NdsGeomSeen want;
    NdsGeomExpected(scene, &want);
    const uint32_t judges = scene->judges;
    if ((judges & NDSGEOM_HALTED) != 0u && !Halted(seen->halted, want.halted, out, out_size)) {
        return false;
    }
    if ((judges & NDSGEOM_CLIP) != 0u &&
        !Same("clip matrix element", seen->clip, want.clip, 16u, out, out_size)) {
        return false;
    }
    if ((judges & NDSGEOM_VECTOR) != 0u &&
        !Same("vector matrix element", seen->vector, want.vector, 9u, out, out_size)) {
        return false;
    }
    if ((judges & NDSGEOM_POSITION) != 0u &&
        !Same("POS_RESULT word", seen->position, want.position, 4u, out, out_size)) {
        return false;
    }
    if ((judges & NDSGEOM_DIRECTION) != 0u) {
        for (uint32_t i = 0; i < 3u; ++i) {
            if (seen->direction[i] != want.direction[i]) {
                snprintf(out, out_size, "VEC_RESULT halfword %lu is 0x%04x, 0x%04x wanted",
                         (unsigned long)i, (unsigned)seen->direction[i],
                         (unsigned)want.direction[i]);
                return false;
            }
        }
    }
    if ((judges & NDSGEOM_COUNTS) != 0u && ((seen->counts ^ want.counts) & 0x1FFF0FFFu) != 0u) {
        snprintf(out, out_size, "%lu polygons and %lu vertices, %lu and %lu wanted",
                 (unsigned long)(seen->counts & 0xFFFu),
                 (unsigned long)((seen->counts >> 16) & 0x1FFFu),
                 (unsigned long)(want.counts & 0xFFFu), (unsigned long)(want.counts >> 16));
        return false;
    }
    const uint32_t status = seen->status;
    if (((judges & NDSGEOM_LEVELS) != 0u &&
         !SameBits("the stack levels", status, want.status, STATUS_LEVELS, out, out_size)) ||
        ((judges & NDSGEOM_ERROR) != 0u &&
         !SameBits("the error flag", status, want.status, STATUS_ERROR, out, out_size)) ||
        ((judges & NDSGEOM_BOX) != 0u &&
         !SameBits("the box test's result", status, want.status, STATUS_BOX, out, out_size)) ||
        ((judges & NDSGEOM_IDLE) != 0u &&
         !SameBits("once idle", status, want.status, STATUS_IDLE, out, out_size))) {
        return false;
    }
    snprintf(out, out_size, "as the model has it");
    return true;
}
