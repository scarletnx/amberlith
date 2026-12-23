// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// The scenes, the model and the judge of the DS's geometry suite (nds/geometry.c,
/// docs/families/Graphics.md#ndsgeom): lists of the 3D geometry engine's commands and what its
/// registers hold once they ran, by GBATEK's "DS 3D" chapters. No picture is asked for. Pure
/// functions, touching nothing but snprintf.

/// The words of a scene's list, 0 past its end.
#define NDSGEOM_LIST_WORDS 112u
/// What a list holds beside the engine's commands: the next C commands N times over (N and C follow
/// it), and the error flag acknowledged, 1 written to GXSTAT's bit 15 once the engine is idle.
#define NDSGEOM_REPEAT 0x100u
#define NDSGEOM_ACKNOWLEDGE 0x101u
/// SWAP_BUFFERS, which the engine carries out in the next V-Blank.
#define NDSGEOM_SWAP 0x50u
/// The most words a packed group has: four commands of sixteen parameters.
#define NDSGEOM_GROUP_WORDS 65u
/// The entries the pipe behind the command FIFO holds, which GXSTAT's count leaves out.
#define NDSGEOM_PIPE 4u

/// How a scene's commands reach the engine: each by its own address, or through 0x04000400, one to
/// a word or up to four.
typedef enum {
    NDSGEOM_ADDRESSES = 0,
    NDSGEOM_UNPACKED = 1,
    NDSGEOM_PACKED = 2,
} NdsGeomPath;

/// What a scene is judged by, any of these together.
#define NDSGEOM_CLIP (1u << 0)
#define NDSGEOM_VECTOR (1u << 1)
#define NDSGEOM_LEVELS (1u << 2)
#define NDSGEOM_ERROR (1u << 3)
#define NDSGEOM_POSITION (1u << 4)
#define NDSGEOM_DIRECTION (1u << 5)
#define NDSGEOM_BOX (1u << 6)
#define NDSGEOM_COUNTS (1u << 7)
#define NDSGEOM_IDLE (1u << 8)
/// GXSTAT read while a SWAP_BUFFERS sent before the list waits for V-Blank.
#define NDSGEOM_HALTED (1u << 9)

/// A scene, from identity matrices, empty stacks, no error and no polygon: its case's sentence, or
/// NULL when it belongs to the case of the scene before it.
typedef struct {
    const char *name;
    uint32_t judges;
    NdsGeomPath path;
    uint32_t list[NDSGEOM_LIST_WORDS];
} NdsGeomScene;

extern const NdsGeomScene NDSGEOM_SCENES[];
extern const uint32_t NDSGEOM_SCENE_COUNT;

/// What the registers held: CLIPMTX_RESULT, VECMTX_RESULT, POS_RESULT, VEC_RESULT, RAM_COUNT and
/// GXSTAT, and GXSTAT while the swap waited. As the model's answer, halted is the entries sent.
typedef struct {
    int32_t clip[16];
    int32_t vector[9];
    int32_t position[4];
    uint16_t direction[3];
    uint32_t counts;
    uint32_t status;
    uint32_t halted;
} NdsGeomSeen;

/// One command of a list, its parameters in the list itself.
typedef struct {
    uint32_t id;
    uint32_t params;
    const uint32_t *param;
} NdsGeomCommand;

/// Where a reader of a list is: { .list = scene->list } to start.
typedef struct {
    const uint32_t *list;
    uint32_t at;
    uint32_t loop_at;
    uint32_t loop_commands;
    uint32_t passes_left;
    uint32_t commands_left;
} NdsGeomWalk;

/// The parameters command @p id takes, by GBATEK's table.
uint32_t NdsGeomParams(uint32_t id);
/// The next command, its repeats written out; false at the list's end.
bool NdsGeomNext(NdsGeomWalk *walk, NdsGeomCommand *command);
/// The next words for 0x04000400: one command and its parameters, or when @p packed as many as fit
/// in one word, up to four, the last of them with parameters as GBATEK asks. Hands back how many
/// words, 0 at the list's end.
uint32_t NdsGeomGroup(NdsGeomWalk *walk, bool packed, uint32_t out[NDSGEOM_GROUP_WORDS]);

/// What the registers hold after @p scene.
void NdsGeomExpected(const NdsGeomScene *scene, NdsGeomSeen *out);
/// Whether @p seen is what they hold, in what the scene is judged by.
bool NdsGeomJudge(const NdsGeomScene *scene, const NdsGeomSeen *seen, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
