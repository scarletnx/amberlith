// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cores.h"
#include "coverageref.h"
#include "fontvga.h"
#include "roundref.h"
#include "wimsymesh.h"
#include "wimsyref.h"

const uint8_t WIMSY_CLEAR[4] = { 27u, 27u, 31u, 255u };

const char *WimsyLevelName(uint32_t level) {
    static const char *const NAMES[WIMSY_LEVELS] = { "sprites",       "one lit model",
                                                     "a scene near and far", "a heavy frame",
                                                     "a heavy frame of 8K",  "a game's frame" };
    return level < WIMSY_LEVELS ? NAMES[level] : "no level";
}

bool WimsyLevelHeavy(uint32_t level) {
    return level == 3u || level == 4u;
}

uint32_t WimsyJudgedFrames(uint32_t frames, uint32_t out[WIMSY_JUDGED]) {
    uint32_t count = 0;
    for (uint32_t j = 0; j < WIMSY_JUDGED && frames > 0u; ++j) {
        const uint32_t frame = (uint32_t)((uint64_t)j * (frames - 1u) / (WIMSY_JUDGED - 1u));
        if (count == 0u || out[count - 1u] != frame) {
            out[count++] = frame;
        }
    }
    return count;
}

uint32_t WimsyPathAt(uint32_t frame, uint32_t frames) {
    if (frames < 2u || frame >= frames) {
        return frames < 2u ? 0u : 65536u;
    }
    return (uint32_t)((uint64_t)frame * 65536u / (frames - 1u));
}

#define Q30 ((int64_t)1 << 30)

static int64_t Mul30(int64_t a, int64_t b) {
    return (a * b) >> 30;
}

void WimsySinCos(uint32_t turn, int32_t *sine, int32_t *cosine) {
    const uint32_t quarter = (turn >> 14) & 3u;
    const uint32_t within = turn & 0x3FFFu;
    // Past an eighth of a turn the two swap, so the series only ever sums up to pi / 4.
    const bool swapped = within > 8192u;
    const uint32_t eighth = swapped ? 16384u - within : within;
    // 2 pi in 2^24ths, so the angle in radians is whole in 2^30ths after ten bits are dropped.
    const int64_t x = ((int64_t)eighth * 105414358) >> 10;
    const int64_t x2 = Mul30(x, x);
    int64_t s = Q30 - x2 / 72;
    s = Q30 - Mul30(x2, s) / 42;
    s = Q30 - Mul30(x2, s) / 20;
    s = Q30 - Mul30(x2, s) / 6;
    s = Mul30(x, s);
    int64_t c = Q30 - x2 / 90;
    c = Q30 - Mul30(x2, c) / 56;
    c = Q30 - Mul30(x2, c) / 30;
    c = Q30 - Mul30(x2, c) / 12;
    c = Q30 - Mul30(x2, c) / 2;
    const int64_t s0 = swapped ? c : s;
    const int64_t c0 = swapped ? s : c;
    const int64_t sines[4] = { s0, c0, -s0, -c0 };
    const int64_t cosines[4] = { c0, -s0, -c0, s0 };
    *sine = (int32_t)sines[quarter];
    *cosine = (int32_t)cosines[quarter];
}

// Level 0.

/// A mesh corner on the sprite's grid: twice the texel grid's resolution in every model unit, so
/// a texel's centre is a whole number too.
static int64_t Edge(int64_t ax, int64_t ay, int64_t bx, int64_t by, int64_t px, int64_t py) {
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

void WimsySpriteTexels(uint8_t *texels) {
    memset(texels, 0, WIMSY_SPRITE_BYTES);
    // A texel's centre in the mesh's whole numbers: the model's -1 to 1 is WIMSY_SPRITE texels.
    const int64_t step = 2 * WIMSY_MESH_SCALE / (int64_t)WIMSY_SPRITE;
    for (uint32_t t = 0; t + 2u < WIMSY_MESH_INDICES; t += 3u) {
        const WimsyMeshVertex *const a = &WIMSY_MESH_VERTEX[WIMSY_MESH_INDEX[t]];
        const WimsyMeshVertex *const b = &WIMSY_MESH_VERTEX[WIMSY_MESH_INDEX[t + 1u]];
        const WimsyMeshVertex *const c = &WIMSY_MESH_VERTEX[WIMSY_MESH_INDEX[t + 2u]];
        // Counter clockwise with y up is facing the eye; the others are behind it.
        if (Edge(a->x, a->y, b->x, b->y, c->x, c->y) <= 0) {
            continue;
        }
        const uint8_t *const colour = WIMSY_MESH_PALETTE[0][a->colour];
        for (uint32_t row = 0; row < WIMSY_SPRITE; ++row) {
            const int64_t py = WIMSY_MESH_SCALE - ((int64_t)row * step + step / 2);
            for (uint32_t column = 0; column < WIMSY_SPRITE; ++column) {
                const int64_t px = (int64_t)column * step + step / 2 - WIMSY_MESH_SCALE;
                if (Edge(a->x, a->y, b->x, b->y, px, py) >= 0 &&
                    Edge(b->x, b->y, c->x, c->y, px, py) >= 0 &&
                    Edge(c->x, c->y, a->x, a->y, px, py) >= 0) {
                    uint8_t *const texel = texels + ((size_t)row * WIMSY_SPRITE + column) * 4u;
                    texel[0] = colour[0];
                    texel[1] = colour[1];
                    texel[2] = colour[2];
                    texel[3] = 255u;
                }
            }
        }
    }
}

void WimsySpritesOf(const GameWorld *world, WimsySprite out[WIMSY_SPRITES]) {
    for (uint32_t d = 0; d < WIMSY_SPRITES; ++d) {
        // The world is 256 by 256 in 16.16; a sprite's corner runs from one sprite off the top
        // left to the bottom right corner, so the edges cut sprites too.
        out[d].x = (int32_t)(((int64_t)world->x[d] * (WIMSY_WIDTH + WIMSY_SPRITE)) >> 24) -
                   (int32_t)WIMSY_SPRITE;
        out[d].y = (int32_t)(((int64_t)world->y[d] * (WIMSY_HEIGHT + WIMSY_SPRITE)) >> 24) -
                   (int32_t)WIMSY_SPRITE;
        out[d].side = d % 4u == 0u ? WIMSY_SPRITE * 2u : WIMSY_SPRITE;
        out[d].mirrored = (d >> 2 & 1u) != 0u;
    }
}

/// The sprites' image inside the rectangle at @p x0, @p y0, @p width by @p height, @p stride
/// pixels a row of @p pixels.
static void SpritesInto(const WimsySprite *sprites, uint32_t count, const uint8_t *texels,
                        int32_t x0, int32_t y0, uint32_t width, uint32_t height, uint8_t *pixels,
                        uint32_t stride) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            memcpy(pixels + ((size_t)y * stride + x) * 4u, WIMSY_CLEAR, 4u);
        }
    }
    for (uint32_t i = 0; i < count; ++i) {
        const WimsySprite *const sprite = &sprites[i];
        const int32_t side = (int32_t)sprite->side;
        const int32_t left = sprite->x > x0 ? sprite->x : x0;
        const int32_t top = sprite->y > y0 ? sprite->y : y0;
        const int32_t right =
            sprite->x + side < x0 + (int32_t)width ? sprite->x + side : x0 + (int32_t)width;
        const int32_t bottom =
            sprite->y + side < y0 + (int32_t)height ? sprite->y + side : y0 + (int32_t)height;
        const uint32_t scale = sprite->side / WIMSY_SPRITE;
        for (int32_t y = top; y < bottom; ++y) {
            const uint32_t v = (uint32_t)(y - sprite->y) / scale;
            for (int32_t x = left; x < right; ++x) {
                const uint32_t across = (uint32_t)(x - sprite->x) / scale;
                const uint32_t u = sprite->mirrored ? WIMSY_SPRITE - 1u - across : across;
                const uint8_t *const texel = texels + ((size_t)v * WIMSY_SPRITE + u) * 4u;
                if (texel[3] != 0u) {
                    memcpy(pixels + ((size_t)(y - y0) * stride + (uint32_t)(x - x0)) * 4u, texel,
                           4u);
                }
            }
        }
    }
}

void WimsySpritesImage(const WimsySprite *sprites, uint32_t count, const uint8_t *texels,
                       uint8_t *pixels) {
    SpritesInto(sprites, count, texels, 0, 0, WIMSY_WIDTH, WIMSY_HEIGHT, pixels, WIMSY_WIDTH);
}

// Levels 1 and up.

/// The camera: the tangent of half its vertical angle is a half, and what it sees lies between
/// these two distances, mapped to depths nought and one.
#define VIEW_FOCAL 2.0f
#define VIEW_NEAR 0.5f
#define VIEW_FAR 256.0f
/// Level 2 sees four times as far.
#define SCENE_FAR 1024.0f
/// Level 1: how far the camera is at the path's start and how much farther at its end, the
/// model's turn a frame (a two hundred and fortieth of a turn) and its lean towards the eye.
#define ALONE_NEAR 3
#define ALONE_AWAY 45
#define ALONE_TURN 273u
#define ALONE_LEAN 2048u

static float FromQ30(int32_t value) {
    return (float)value / 1073741824.0f;
}

/// The instance of a model turned by @p rows, its middle at the world's and the camera @p away
/// from it down the z axis, looking at it.
static void InstanceFacing(WimsyInstance *out, const float rows[3][3], float away) {
    const float aspect = (float)WIMSY_WIDTH / (float)WIMSY_HEIGHT;
    const float deep = VIEW_FAR / (VIEW_NEAR - VIEW_FAR);
    memset(out, 0, sizeof(*out));
    for (uint32_t column = 0; column < 3u; ++column) {
        out->to_clip[column * 4u + 0u] = VIEW_FOCAL / aspect * rows[0][column];
        out->to_clip[column * 4u + 1u] = VIEW_FOCAL * rows[1][column];
        out->to_clip[column * 4u + 2u] = deep * rows[2][column];
        out->to_clip[column * 4u + 3u] = -rows[2][column];
    }
    out->to_clip[12u + 2u] = deep * -away + VIEW_NEAR * deep;
    out->to_clip[12u + 3u] = away;
    for (uint32_t row = 0; row < 3u; ++row) {
        for (uint32_t column = 0; column < 3u; ++column) {
            out->turn[row][column] = rows[row][column];
        }
    }
    out->tint[0] = out->tint[1] = out->tint[2] = out->tint[3] = 1.0f;
}

// Level 2: the camera starts in front of the first model, looking down the lane, and backs
// away and up over the run, thirty six units from the first model at its end.
#define SCENE_MODELS 7u
static const float SCENE_MODEL_Z[SCENE_MODELS] = { 0.0f,   -6.0f,   -14.0f, -30.0f,
                                                   -60.0f, -110.0f, -180.0f };
/// Levels 3 and 4 add a crowd, rows nine units apart; the game level a thicker one, rows three
/// and three quarter units apart and down the whole floor.
#define CROWD_MODELS 160u
#define CROWD_COLUMNS 8u
#define GAME_CROWD_MODELS 384u
/// The seed of everything chance decides in a level: where a member of the crowd stands off its
/// place and which drawing it is. One number, so two runs draw the same crowd.
#define CROWD_SEED 0x57494D53u
_Static_assert(SCENE_MODELS + CROWD_MODELS <= WIMSY_INSTANCES_MAX, "the crowd fits");
_Static_assert(SCENE_MODELS + GAME_CROWD_MODELS <= WIMSY_INSTANCES_MAX, "the game's crowd fits");
#define SCENE_MODEL_X 3.25f
#define SCENE_MODEL_Y 1.125f
/// The floor, from its edge nearest the camera's first place to its far one, in rows this deep.
#define FLOOR_NEAR 2
#define FLOOR_ROWS 34u
#define FLOOR_ROW 6
/// How many units of the floor one repeat of each texture covers.
#define FLOOR_REPEAT 8.0f
#define LANE_REPEAT 2.0f
#define SIGN_GAP 0.01953125f

/// A person's camera, when one was asked for in place of the walk.
static bool camera_asked;
static float camera_eye[3], camera_ahead[3];

void WimsyCameraAsk(const float eye[3], const float ahead[3]) {
    memcpy(camera_eye, eye, sizeof(camera_eye));
    memcpy(camera_ahead, ahead, sizeof(camera_ahead));
    camera_asked = true;
}

void WimsyCameraWalk(void) {
    camera_asked = false;
}

void WimsyViewOf(uint32_t level, uint32_t frame, uint32_t frames, float to_clip[16]) {
    memset(to_clip, 0, 16u * sizeof(float));
    if (level < 2u || level >= WIMSY_LEVELS) {
        return;
    }
    const float along = (float)WimsyPathAt(frame, frames) / 65536.0f;
    float eye[3], ahead[3];
    if (WimsyLevelHeavy(level) && camera_asked) {
        memcpy(eye, camera_eye, sizeof(camera_eye));
        memcpy(ahead, camera_ahead, sizeof(camera_ahead));
    } else if (WimsyLevelHeavy(level)) {
        WimsyWalkAt(along, eye, ahead);
    } else {
        // Level 2's camera, and the game level's, which looks at its crowd down the lane.
        eye[0] = 0.0f;
        eye[1] = 1.625f + 5.0f * along * along;
        eye[2] = 6.0f + 30.0f * along * along;
        const float target[3] = { 0.0f, 0.75f, -10.0f - 20.0f * along };
        float length = 0.0f;
        for (uint32_t k = 0; k < 3u; ++k) {
            ahead[k] = target[k] - eye[k];
            length += ahead[k] * ahead[k];
        }
        length = sqrtf(length);
        for (uint32_t k = 0; k < 3u; ++k) {
            ahead[k] /= length;
        }
    }
    WimsyViewFrom(eye, ahead, to_clip);
}

void WimsyLookAt(uint32_t heading, int32_t pitch, float ahead[3]) {
    int32_t sine = 0, cosine = 0, rise = 0, level = 0;
    WimsySinCos(heading & 0xFFFFu, &sine, &cosine);
    WimsySinCos((uint32_t)pitch & 0xFFFFu, &rise, &level);
    ahead[0] = -FromQ30(sine) * FromQ30(level);
    ahead[1] = FromQ30(rise);
    ahead[2] = -FromQ30(cosine) * FromQ30(level);
}

void WimsyWalkAt(float along, float eye[3], float ahead[3]) {
    // The walk's legs: where each ends, of the run's length, and what the camera does in it.
    static const float LEG[8] = { 0.15f, 0.40f, 0.45f, 0.62f, 0.66f, 0.90f, 1.0f, 2.0f };
    uint32_t leg = 0;
    while (along >= LEG[leg]) {
        ++leg;
    }
    const float from = leg == 0u ? 0.0f : LEG[leg - 1u];
    const float part = leg >= 7u ? 1.0f : (along - from) / (LEG[leg] - from);
    // A turn is 65536; a 360th of it is 182 and a bit.
    const float degree = 65536.0f / 360.0f;
    float heading = 0.0f, pitch = 0.0f;
    eye[0] = 0.0f;
    eye[1] = 4.5f;
    eye[2] = -28.0f;
    switch (leg) {
    case 0u:
        // Down the lane between the grass, rising to the screens' height, turning to the left.
        eye[1] = 1.625f + 2.875f * part;
        eye[2] = 6.0f - 34.0f * part;
        heading = 30.0f * part * part;
        pitch = -6.0f * (1.0f - part);
        break;
    case 1u:
        // Along the left wall, the compute textures, from its far end to its near one.
        heading = 30.0f + 120.0f * part;
        break;
    case 2u:
        // Round by the way it came.
        heading = 150.0f + 60.0f * part;
        break;
    case 3u:
        // Along the right wall, the chains and the loads, from its near end to its far one.
        heading = 210.0f + 120.0f * part;
        break;
    case 4u:
        heading = 330.0f + 30.0f * part;
        break;
    case 5u:
        // Down the lane again, lower, into the smoke and through it.
        eye[1] = 4.5f - 2.0f * part;
        eye[2] = -28.0f - 67.0f * part;
        break;
    default:
        // Past the smoke it rises and turns round to look back through it at the whole scene.
        eye[1] = 2.5f + 5.5f * part;
        eye[2] = -95.0f;
        heading = 180.0f * part;
        pitch = -8.0f * part;
        break;
    }
    WimsyLookAt((uint32_t)(heading * degree + 0.5f), (int32_t)(pitch * degree - 0.5f), ahead);
}

void WimsyViewFrom(const float eye[3], const float ahead[3], float to_clip[16]) {
    memset(to_clip, 0, 16u * sizeof(float));
    // The camera's own axes in the world: where it looks, its right and its up.
    float right[3], up[3];
    // It never looks along the world's up, so its right is level: ahead cross (0, 1, 0).
    const float level_length = sqrtf(ahead[0] * ahead[0] + ahead[2] * ahead[2]);
    right[0] = -ahead[2] / level_length;
    right[1] = 0.0f;
    right[2] = ahead[0] / level_length;
    up[0] = right[1] * ahead[2] - right[2] * ahead[1];
    up[1] = right[2] * ahead[0] - right[0] * ahead[2];
    up[2] = right[0] * ahead[1] - right[1] * ahead[0];
    const float aspect = (float)WIMSY_WIDTH / (float)WIMSY_HEIGHT;
    const float deep = SCENE_FAR / (VIEW_NEAR - SCENE_FAR);
    float behind = 0.0f, aside = 0.0f, above = 0.0f;
    for (uint32_t k = 0; k < 3u; ++k) {
        aside += right[k] * eye[k];
        above += up[k] * eye[k];
        behind += ahead[k] * eye[k];
    }
    for (uint32_t column = 0; column < 3u; ++column) {
        to_clip[column * 4u + 0u] = VIEW_FOCAL / aspect * right[column];
        to_clip[column * 4u + 1u] = VIEW_FOCAL * up[column];
        to_clip[column * 4u + 2u] = -deep * ahead[column];
        to_clip[column * 4u + 3u] = ahead[column];
    }
    to_clip[12u + 0u] = VIEW_FOCAL / aspect * -aside;
    to_clip[12u + 1u] = VIEW_FOCAL * -above;
    to_clip[12u + 2u] = deep * behind + VIEW_NEAR * deep;
    to_clip[12u + 3u] = -behind;
}

/// What chance gives model @p index, the same on every run: a whole number from the seed.
static uint32_t Chance(uint32_t index) {
    uint32_t chance = index * 2654435761u ^ CROWD_SEED;
    chance ^= chance >> 15;
    chance *= 0x2C1B3C6Du;
    chance ^= chance >> 12;
    return chance;
}

uint32_t WimsyInstanceVariant(uint32_t level, uint32_t index) {
    // The scene's seven are the first drawing; each of the crowd one of the five, by chance.
    return level >= 3u && index >= SCENE_MODELS ? Chance(index) % WIMSY_MESH_VARIANTS : 0u;
}

/// Level 2's models: each stands on the floor at its place down the lane, left and right of it by
/// turns, turning a two hundred and fortieth of a turn a frame from a seventh of a turn apart.
static uint32_t SceneInstances(uint32_t level, uint32_t frame, uint32_t frames, uint32_t first,
                               uint32_t wanted, WimsyInstance *out) {
    float view[16];
    WimsyViewOf(level, frame, frames, view);
    const uint32_t all = WimsyInstanceCount(level);
    const uint32_t end = first >= all ? first : wanted < all - first ? first + wanted : all;
    for (uint32_t i = first; i < end; ++i) {
        int32_t s = 0, c = 0;
        WimsySinCos(frame * ALONE_TURN + i * 9362u, &s, &c);
        float x = i % 2u == 0u ? -SCENE_MODEL_X : SCENE_MODEL_X;
        float z = i < SCENE_MODELS ? SCENE_MODEL_Z[i] : 0.0f;
        if (i >= SCENE_MODELS) {
            // The crowd: twenty rows of eight, four each side of the lane, nine units apart, each
            // member up to a unit aside and three along from its place by the run's one seed.
            const uint32_t member = i - SCENE_MODELS;
            const uint32_t column = member % CROWD_COLUMNS;
            const uint32_t chance = Chance(i);
            x = (6.0f + 3.0f * (float)(column / 2u)) * (column % 2u == 0u ? -1.0f : 1.0f) +
                0.25f * ((float)(chance >> 8 & 0xFu) * 0.5f - 3.75f);
            // The game level's rows are closer, so each member keeps nearer its place along.
            const bool game = level == WIMSY_LEVEL_GAME;
            z = -3.0f - (game ? 3.75f : 9.0f) * (float)(member / CROWD_COLUMNS) +
                (game ? 0.25f : 0.5f) * ((float)(chance >> 16 & 0xFu) * 0.75f - 5.625f);
        }
        const float rows[3][4] = {
            { FromQ30(c), 0.0f, FromQ30(s), x },
            { 0.0f, 1.0f, 0.0f, SCENE_MODEL_Y },
            { -FromQ30(s), 0.0f, FromQ30(c), z },
        };
        WimsyInstance *const instance = &out[i - first];
        memset(instance, 0, sizeof(*instance));
        for (uint32_t column = 0; column < 4u; ++column) {
            for (uint32_t row = 0; row < 4u; ++row) {
                float sum = column == 3u ? view[12u + row] : 0.0f;
                for (uint32_t k = 0; k < 3u; ++k) {
                    sum += view[k * 4u + row] * rows[k][column];
                }
                instance->to_clip[column * 4u + row] = sum;
            }
        }
        for (uint32_t row = 0; row < 3u; ++row) {
            for (uint32_t column = 0; column < 3u; ++column) {
                instance->turn[row][column] = rows[row][column];
            }
        }
        instance->tint[0] = instance->tint[1] = instance->tint[2] = instance->tint[3] = 1.0f;
        if (i >= SCENE_MODELS) {
            // Each of the crowd its own shade, so one drawn with another's uniform buffer shows.
            instance->tint[0] = 1.0f - 0.125f * (float)(i % 3u);
            instance->tint[1] = 1.0f - 0.125f * (float)(i % 4u);
            instance->tint[2] = 1.0f - 0.125f * (float)(i % 5u);
        }
        if (level == WIMSY_LEVEL_GAME) {
            // Which texel of its drawing's texture the fragment program reads (WimsyLookTexel).
            instance->tint[3] = (float)WimsyInstanceVariant(level, i);
        }
    }
    return end - first;
}

static WimsyWorldVertex WorldCorner(float x, float y, float z, float u, float v,
                                    const uint8_t colour[3]) {
    const WimsyWorldVertex vertex = { x,
                                      y,
                                      z,
                                      u,
                                      v,
                                      (float)colour[0] / 255.0f,
                                      (float)colour[1] / 255.0f,
                                      (float)colour[2] / 255.0f,
                                      1.0f };
    return vertex;
}

/// The hills start where the floor ends, 18 units out, a column every six.
#define HILL_EDGE 18
#define HILL_STEP 6
/// The seeds of the hills' heights and of the grass.
#define HILL_SEED 0x48494C4Cu
#define GRASS_SEED 0x47524153u
#define SMOKE_SEED 0x534D4F4Bu

/// What chance gives the hills at a place of a lattice, nought to 255.
static uint32_t HillChance(uint32_t side, uint32_t column, uint32_t row, uint32_t lattice) {
    return Chance(((side << 28) | (lattice << 24) | (column << 12) | row) ^ HILL_SEED) & 0xFFu;
}

int32_t WimsyHillHeight(uint32_t side, uint32_t column, uint32_t row) {
    // How high a hill may be at each column, in 256ths of a unit: nought at the floor's edge,
    // 24 units at the field's.
    static const int32_t RISE[WIMSY_HILL_COLUMNS + 1u] = { 0,    384,  1024, 1792, 2560,
                                                           3328, 4096, 5120, 6144 };
    if (side > 1u || column > WIMSY_HILL_COLUMNS || row > WIMSY_HILL_ROWS) {
        return 0;
    }
    // Three parts a slow rise and fall, chance at every second column and fourth row weighed
    // between by where the place is in the square, and one part chance at the place itself.
    const uint32_t c = column / 2u, r = row / 4u, fc = column % 2u, fr = row % 4u;
    const uint32_t slow = HillChance(side, c, r, 0u) * (2u - fc) * (4u - fr) +
                          HillChance(side, c + 1u, r, 0u) * fc * (4u - fr) +
                          HillChance(side, c, r + 1u, 0u) * (2u - fc) * fr +
                          HillChance(side, c + 1u, r + 1u, 0u) * fc * fr;
    const uint32_t own = HillChance(side, column, row, 1u);
    // slow is eight times a chance; of 255 * 32 in all.
    return (int32_t)((int64_t)RISE[column] * (int64_t)(slow * 3u + own * 8u) / (255 * 32));
}

/// The whole root of @p value.
static int64_t WholeRoot(int64_t value) {
    int64_t root = 0;
    for (int64_t bit = (int64_t)1 << 31; bit != 0; bit >>= 1) {
        const int64_t next = root | bit;
        if (next * next <= value) {
            root = next;
        }
    }
    return root;
}

/// The colour of a triangle of the hills whose corners, in 256ths of a unit, are @p at: grass
/// low, dry grass, rock and snow by its mean height, in the level's light by the cosine between
/// the light and the side of it that faces up. Whole numbers all the way, so every machine
/// gives the same bytes.
static void HillColour(const int64_t at[3][3], uint8_t colour[3]) {
    static const uint8_t BY_HEIGHT[4][3] = {
        { 58, 128, 52 }, { 104, 120, 72 }, { 122, 112, 104 }, { 236, 240, 244 }
    };
    // The light of WimsyLightOf, in hundredths.
    static const int64_t LIGHT[3] = { 30, 45, 84 };
    const int64_t mean = (at[0][1] + at[1][1] + at[2][1]) / 3;
    const uint8_t *const base =
        BY_HEIGHT[mean < 3 * 256 ? 0 : mean < 9 * 256 ? 1 : mean < 15 * 256 ? 2 : 3];
    const int64_t a[3] = { at[1][0] - at[0][0], at[1][1] - at[0][1], at[1][2] - at[0][2] };
    const int64_t b[3] = { at[2][0] - at[0][0], at[2][1] - at[0][1], at[2][2] - at[0][2] };
    int64_t normal[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                          a[0] * b[1] - a[1] * b[0] };
    if (normal[1] < 0) {
        normal[0] = -normal[0];
        normal[1] = -normal[1];
        normal[2] = -normal[2];
    }
    // A side is at most 6144 by 1536 of those 256ths, so the squares' sum is well inside 63 bits.
    const int64_t length =
        WholeRoot(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    const int64_t facing = normal[0] * LIGHT[0] + normal[1] * LIGHT[1] + normal[2] * LIGHT[2];
    // Two fifths of its colour turned away, all of it turned to the light: of 256.
    const int64_t shade =
        102 + (facing > 0 && length > 0 ? 154 * facing / (length * 100) : 0);
    for (uint32_t k = 0; k < 3u; ++k) {
        const int64_t value = (int64_t)base[k] * (shade > 256 ? 256 : shade) / 256;
        colour[k] = (uint8_t)value;
    }
}

/// Six vertices over four corners given around the quad.
static void WorldQuad(WimsyWorldVertex *out, uint32_t *count, const WimsyWorldVertex corner[4]) {
    static const uint32_t ORDER[6] = { 0, 1, 2, 0, 2, 3 };
    for (uint32_t i = 0; i < 6u; ++i) {
        out[(*count)++] = corner[ORDER[i]];
    }
}

/// A quad lying on the floor from (@p x0, @p z0) to (@p x1, @p z1), its texture coordinates the
/// place over @p repeat.
static void FloorQuad(WimsyWorldVertex *out, uint32_t *count, float x0, float z0, float x1,
                      float z1, float repeat, const uint8_t colour[3]) {
    const WimsyWorldVertex corner[4] = {
        WorldCorner(x0, 0.0f, z0, x0 / repeat, -z0 / repeat, colour),
        WorldCorner(x1, 0.0f, z0, x1 / repeat, -z0 / repeat, colour),
        WorldCorner(x1, 0.0f, z1, x1 / repeat, -z1 / repeat, colour),
        WorldCorner(x0, 0.0f, z1, x0 / repeat, -z1 / repeat, colour),
    };
    WorldQuad(out, count, corner);
}

/// A quad standing at @p z, facing the camera, from (@p x0, @p y0) to (@p x1, @p y1).
static void StandingQuad(WimsyWorldVertex *out, uint32_t *count, float x0, float y0, float x1,
                         float y1, float z, const uint8_t colour[3]) {
    const WimsyWorldVertex corner[4] = {
        WorldCorner(x0, y0, z, 0.0f, 0.0f, colour),
        WorldCorner(x1, y0, z, 0.0f, 0.0f, colour),
        WorldCorner(x1, y1, z, 0.0f, 0.0f, colour),
        WorldCorner(x0, y1, z, 0.0f, 0.0f, colour),
    };
    WorldQuad(out, count, corner);
}

/// The walls stand an eighth of a unit inside the floor's edges, from its near end 64 units down
/// it, 7 units tall. A texture's screen is 2 units square with its top 5.5 units up, a texture
/// every 3.25 units from 2 units down the wall; its plaque is half a unit tall under it.
#define WALL_X 17.875f
#define WALL_NEAR 2.0f
#define WALL_LENGTH 64.0f
#define WALL_HEIGHT 7.0f
#define SCREEN_GAP 0.015625f
#define SCREEN_FIRST (-2.0f)
#define SCREEN_STEP 3.25f
#define SCREEN_SIDE 2.0f
#define SCREEN_TOP 5.5f
#define PLAQUE_TOP 3.375f
#define PLAQUE_HEIGHT 0.5f

/// Whether the plaques are drawn.
static bool legend_asked = true;

/// A quad on wall @p side (0 the left, at -@p x, 1 the right, at +@p x) as someone in the lane
/// reads it: from @p start down the lane, @p width wide, from @p top down to @p bottom, showing
/// its texture from (part[0], part[1]) at its top left to (part[2], part[3]); no texture when
/// @p part is NULL. On the left wall a reader's right is down the lane, on the right wall up it.
static void WallQuad(WimsyWorldVertex *out, uint32_t *count, uint32_t side, float x, float start,
                     float width, float top, float bottom, const float part[4],
                     const uint8_t colour[3]) {
    static const float NONE[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    const float *const uv = part != NULL ? part : NONE;
    const float at = side == 0u ? -x : x;
    const float first = side == 0u ? start : start - width;
    const float second = side == 0u ? start - width : start;
    const WimsyWorldVertex corner[4] = {
        WorldCorner(at, top, first, uv[0], uv[1], colour),
        WorldCorner(at, top, second, uv[2], uv[1], colour),
        WorldCorner(at, bottom, second, uv[2], uv[3], colour),
        WorldCorner(at, bottom, first, uv[0], uv[3], colour),
    };
    WorldQuad(out, count, corner);
}

uint32_t WimsyWorldOf(uint32_t level, WimsyWorldVertex *vertices, uint32_t *vertex_count,
                      WimsyWorldDraw *draws) {
    *vertex_count = 0;
    if (level < 2u || level >= WIMSY_LEVELS) {
        return 0;
    }
    memset(draws, 0, WIMSY_WORLD_DRAWS_MAX * sizeof(draws[0]));
    static const uint8_t WHITE[3] = { 255, 255, 255 };
    static const uint8_t WALL[3] = { 200, 40, 40 };
    static const uint8_t SIGN[3] = { 40, 200, 80 };
    static const uint8_t MARK[3] = { 240, 200, 40 };
    uint32_t count = 0, draw = 0;
    // The floor either side of the lane, a row at a time from the camera's end.
    static const float COLUMNS[7] = { -18.0f, -12.0f, -6.0f, -1.0f, 1.0f, 6.0f, 12.0f };
    static const float WIDTHS[7] = { 6.0f, 6.0f, 5.0f, 2.0f, 5.0f, 6.0f, 6.0f };
    draws[draw].first = count;
    for (uint32_t row = 0; row < FLOOR_ROWS; ++row) {
        const float z0 = (float)(FLOOR_NEAR - (int32_t)row * FLOOR_ROW);
        for (uint32_t column = 0; column < 7u; ++column) {
            if (column != 3u) {
                FloorQuad(vertices, &count, COLUMNS[column], z0, COLUMNS[column] + WIDTHS[column],
                          z0 - (float)FLOOR_ROW, FLOOR_REPEAT, WHITE);
            }
        }
    }
    draws[draw].count = count - draws[draw].first;
    draws[draw++].material = WIMSY_MATERIAL_FLOOR;
    // The lane between them, its texture once across and once every two units along.
    draws[draw].first = count;
    for (uint32_t row = 0; row < FLOOR_ROWS; ++row) {
        const float z0 = (float)(FLOOR_NEAR - (int32_t)row * FLOOR_ROW);
        const float z1 = z0 - (float)FLOOR_ROW;
        const WimsyWorldVertex corner[4] = {
            WorldCorner(-1.0f, 0.0f, z0, 0.0f, -z0 / LANE_REPEAT, WHITE),
            WorldCorner(1.0f, 0.0f, z0, 1.0f, -z0 / LANE_REPEAT, WHITE),
            WorldCorner(1.0f, 0.0f, z1, 1.0f, -z1 / LANE_REPEAT, WHITE),
            WorldCorner(-1.0f, 0.0f, z1, 0.0f, -z1 / LANE_REPEAT, WHITE),
        };
        WorldQuad(vertices, &count, corner);
    }
    draws[draw].count = count - draws[draw].first;
    draws[draw++].material = WIMSY_MATERIAL_LANE;
    // Two walls forty units down, a sign five two hundred and fifty sixths of a unit in front of
    // each: from the camera's last place, 76 units off, that is 28 steps of a 24 bit depth
    // buffer and a ninth of a step of a 16 bit one. On the left the sign is drawn first and on
    // the right the wall, so the depth test decides both ways round.
    draws[draw].first = count;
    StandingQuad(vertices, &count, -8.5f, 0.5f, -4.5f, 3.5f, -40.0f + SIGN_GAP, SIGN);
    StandingQuad(vertices, &count, -10.0f, 0.0f, -3.0f, 4.5f, -40.0f, WALL);
    StandingQuad(vertices, &count, 3.0f, 0.0f, 10.0f, 4.5f, -40.0f, WALL);
    StandingQuad(vertices, &count, 4.5f, 0.5f, 8.5f, 3.5f, -40.0f + SIGN_GAP, SIGN);
    draws[draw].count = count - draws[draw].first;
    draws[draw++].material = WIMSY_MATERIAL_FLAT;
    // Marks painted on the floor, in its plane, nearer and farther.
    draws[draw].first = count;
    static const float MARKS[4][2] = { { -2.0f, -5.0f }, { -20.0f, -26.0f }, { -80.0f, -92.0f },
                                       { -150.0f, -174.0f } };
    for (uint32_t i = 0; i < 4u; ++i) {
        FloorQuad(vertices, &count, 2.0f, MARKS[i][0], 4.0f, MARKS[i][1], FLOOR_REPEAT, MARK);
    }
    draws[draw].count = count - draws[draw].first;
    draws[draw++].material = WIMSY_MATERIAL_MARK;
    if (level >= 3u) {
        // The hills, either side: a square of the field two triangles, the left side's mirrored.
        draws[draw].first = count;
        for (uint32_t side = 0; side < 2u; ++side) {
            for (uint32_t row = 0; row < WIMSY_HILL_ROWS; ++row) {
                for (uint32_t column = 0; column < WIMSY_HILL_COLUMNS; ++column) {
                    static const uint32_t CORNER[2][3][2] = { { { 0, 0 }, { 1, 0 }, { 1, 1 } },
                                                              { { 0, 0 }, { 1, 1 }, { 0, 1 } } };
                    for (uint32_t half = 0; half < 2u; ++half) {
                        int64_t at[3][3];
                        for (uint32_t k = 0; k < 3u; ++k) {
                            const uint32_t c = column + CORNER[half][k][0];
                            const uint32_t r = row + CORNER[half][k][1];
                            const int64_t out = (int64_t)(HILL_EDGE + HILL_STEP * (int32_t)c) * 256;
                            at[k][0] = side == 0u ? -out : out;
                            at[k][1] = WimsyHillHeight(side, c, r);
                            at[k][2] = (int64_t)(FLOOR_NEAR - (int32_t)r * FLOOR_ROW) * 256;
                        }
                        uint8_t colour[3];
                        HillColour(at, colour);
                        for (uint32_t k = 0; k < 3u; ++k) {
                            vertices[count++] =
                                WorldCorner((float)at[k][0] / 256.0f, (float)at[k][1] / 256.0f,
                                            (float)at[k][2] / 256.0f, 0.0f, 0.0f, colour);
                        }
                    }
                }
            }
        }
        draws[draw].count = count - draws[draw].first;
        draws[draw++].material = WIMSY_MATERIAL_FLAT;
    }
    if (WimsyLevelHeavy(level)) {
        // The two walls, one along each edge of the floor, facing the lane.
        static const uint8_t WALL_COLOUR[3] = { 56, 60, 72 };
        draws[draw].first = count;
        for (uint32_t side = 0; side < 2u; ++side) {
            WallQuad(vertices, &count, side, WALL_X, WALL_NEAR, WALL_LENGTH, WALL_HEIGHT, 0.0f,
                     NULL, WALL_COLOUR);
        }
        draws[draw].count = count - draws[draw].first;
        draws[draw++].material = WIMSY_MATERIAL_FLAT;
        // The screens, a 64th of a unit in front of their wall, a draw each. On the left wall a
        // compute texture every 3.25 units: its first level 2 units square, the others half
        // the one before, in a column beside it.
        static const uint8_t WHITE_SCREEN[3] = { 255, 255, 255 };
        static const float WHOLE[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
        for (uint32_t texture = 0; texture < WIMSY_COMPUTE_TEXTURES; ++texture) {
            const float start = SCREEN_FIRST - SCREEN_STEP * (float)texture;
            float top = SCREEN_TOP;
            for (uint32_t mip = 0; mip < WIMSY_COMPUTE_LEVELS; ++mip) {
                const float size = SCREEN_SIDE / (float)(1u << mip);
                WimsyWorldDraw *const screen = &draws[draw++];
                screen->first = count;
                WallQuad(vertices, &count, 0u, WALL_X - SCREEN_GAP,
                         mip == 0u ? start : start - SCREEN_SIDE - 0.125f, size, top, top - size, WHOLE,
                         WHITE_SCREEN);
                screen->count = count - screen->first;
                screen->material = WIMSY_MATERIAL_SCREEN;
                screen->screen = WIMSY_SCREEN_COMPUTE;
                screen->index = texture;
                screen->mip = mip;
                // Level 1 starts the column at the top again; each level after it sits a 16th
                // of a unit under the one before.
                top = mip == 0u ? SCREEN_TOP : top - size - 0.0625f;
            }
        }
        // On the right wall every chain's last target, then the frame's two loads, the first 64
        // texels of a load's 512 either way.
        for (uint32_t shown = 0; shown < WIMSY_CHAINS + WIMSY_LOADS; ++shown) {
            static const float PART[4] = { 0.0f, 0.0f, (float)WIMSY_LOAD_SHOWN / (float)WIMSY_LOAD_SIDE,
                                           (float)WIMSY_LOAD_SHOWN / (float)WIMSY_LOAD_SIDE };
            const bool load = shown >= WIMSY_CHAINS;
            WimsyWorldDraw *const screen = &draws[draw++];
            screen->first = count;
            WallQuad(vertices, &count, 1u, WALL_X - SCREEN_GAP, SCREEN_FIRST - SCREEN_STEP * (float)shown,
                     SCREEN_SIDE, SCREEN_TOP, SCREEN_TOP - SCREEN_SIDE, load ? PART : WHOLE,
                     WHITE_SCREEN);
            screen->count = count - screen->first;
            screen->material = WIMSY_MATERIAL_SCREEN;
            screen->screen = load ? WIMSY_SCREEN_LOAD : WIMSY_SCREEN_CHAIN;
            screen->index = load ? shown - WIMSY_CHAINS : shown;
            screen->mip = 0u;
        }
        if (legend_asked) {
            // The plaques, one draw: under each compute texture, chain and load, its name.
            WimsyWorldDraw *const plaques = &draws[draw++];
            plaques->first = count;
            for (uint32_t plaque = 0; plaque < WIMSY_PLAQUES; ++plaque) {
                const uint32_t row = plaque / (WIMSY_PLAQUES_SIDE / WIMSY_PLAQUE_WIDTH);
                const uint32_t column = plaque % (WIMSY_PLAQUES_SIDE / WIMSY_PLAQUE_WIDTH);
                const float part[4] = {
                    (float)(column * WIMSY_PLAQUE_WIDTH) / (float)WIMSY_PLAQUES_SIDE,
                    (float)(row * WIMSY_PLAQUE_HEIGHT) / (float)WIMSY_PLAQUES_SIDE,
                    (float)((column + 1u) * WIMSY_PLAQUE_WIDTH) / (float)WIMSY_PLAQUES_SIDE,
                    (float)((row + 1u) * WIMSY_PLAQUE_HEIGHT) / (float)WIMSY_PLAQUES_SIDE,
                };
                const bool left = plaque < WIMSY_COMPUTE_TEXTURES;
                const uint32_t place = left ? plaque : plaque - WIMSY_COMPUTE_TEXTURES;
                WallQuad(vertices, &count, left ? 0u : 1u, WALL_X - SCREEN_GAP,
                         SCREEN_FIRST - SCREEN_STEP * (float)place, SCREEN_SIDE, PLAQUE_TOP,
                         PLAQUE_TOP - PLAQUE_HEIGHT, part, WHITE_SCREEN);
            }
            plaques->count = count - plaques->first;
            plaques->material = WIMSY_MATERIAL_SCREEN;
            plaques->screen = WIMSY_SCREEN_PLAQUES;
            plaques->index = 0u;
            plaques->mip = 0u;
        }
    }
    *vertex_count = count;
    return draw;
}

uint32_t WimsyBladeCount(uint32_t density) {
    static const uint32_t COUNT[WIMSY_GRASS_DENSITIES] = { 0u, 2048u, 16384u, 65536u,
                                                           WIMSY_BLADES_MAX };
    return density < WIMSY_GRASS_DENSITIES ? COUNT[density] : 0u;
}

/// The density asked for at every level, or WIMSY_GRASS_DENSITIES for each level's own.
static uint32_t grass_asked = WIMSY_GRASS_DENSITIES;

void WimsyGrassAsk(uint32_t density) {
    grass_asked = density < WIMSY_GRASS_DENSITIES ? density : WIMSY_GRASS_DENSITIES;
}

uint32_t WimsyGrassOf(uint32_t level) {
    if (!WimsyLevelHeavy(level)) {
        return 0;
    }
    return grass_asked < WIMSY_GRASS_DENSITIES ? grass_asked : level;
}

uint32_t WimsyBladesOf(uint32_t first, uint32_t count, WimsyBlade *out) {
    uint32_t made = 0;
    for (uint32_t i = first; i < WIMSY_BLADES_MAX && made < count; ++i) {
        const uint32_t chance = Chance(i ^ GRASS_SEED);
        const uint32_t other = Chance((i + WIMSY_BLADES_MAX) ^ GRASS_SEED);
        WimsyBlade *const blade = &out[made++];
        // Either side of the lane and its marks, from 4.25 to 17.75 out, down the floor's 200
        // units; three eighths to thirteen sixteenths of a unit tall, its tip up to 15/64 aside.
        const float out_x = 4.25f + (float)(chance & 0xFFFFu) * (13.5f / 65536.0f);
        blade->x = (i & 1u) == 0u ? -out_x : out_x;
        blade->z = 1.0f - (float)(other & 0xFFFFu) * (200.0f / 65536.0f);
        blade->height = 0.375f + (float)(chance >> 16 & 7u) * 0.0625f;
        blade->lean = ((float)(chance >> 19 & 15u) - 7.5f) * 0.03125f;
        const uint32_t green = other >> 16 & 3u;
        blade->colour[0] = (uint8_t)(40u + 8u * green);
        blade->colour[1] = (uint8_t)(150u + 12u * green);
        blade->colour[2] = 50u;
        blade->colour[3] = 255u;
    }
    return made;
}

uint32_t WimsyPuffCount(uint32_t density) {
    static const uint32_t COUNT[WIMSY_SMOKE_DENSITIES] = { 0u, 64u, 256u, WIMSY_PUFFS_MAX };
    return density < WIMSY_SMOKE_DENSITIES ? COUNT[density] : 0u;
}

/// The density asked for at every level, or WIMSY_SMOKE_DENSITIES for each level's own.
static uint32_t smoke_asked = WIMSY_SMOKE_DENSITIES;

void WimsySmokeAsk(uint32_t density) {
    smoke_asked = density < WIMSY_SMOKE_DENSITIES ? density : WIMSY_SMOKE_DENSITIES;
}

uint32_t WimsySmokeOf(uint32_t level) {
    if (!WimsyLevelHeavy(level)) {
        return 0;
    }
    return smoke_asked < WIMSY_SMOKE_DENSITIES ? smoke_asked : level - 1u;
}

uint32_t WimsyPuffsOf(uint32_t count, uint32_t frame, WimsyPuff *out) {
    uint32_t made = 0;
    for (uint32_t i = 0; i < WIMSY_PUFFS_MAX && made < count; ++i) {
        const uint32_t chance = Chance(i ^ SMOKE_SEED);
        const uint32_t other = Chance((i + WIMSY_PUFFS_MAX) ^ SMOKE_SEED);
        WimsyPuff *const puff = &out[made++];
        // Where it starts: across the floor, 50 to 90 units down it, half a unit to four and a
        // half up; and how far into its 240 frames it is, each puff from a frame of its own.
        const uint32_t age = (frame + (other >> 16 & 0xFFu)) % WIMSY_PUFF_FRAMES;
        const float along = (float)age / (float)WIMSY_PUFF_FRAMES;
        puff->x = -16.0f + (float)(chance & 0xFFFFu) * (32.0f / 65536.0f) + 1.5f * along;
        puff->y = 0.5f + (float)(chance >> 16 & 0xFFu) * (4.0f / 256.0f) + 3.0f * along;
        puff->z = -50.0f - (float)(other & 0xFFFFu) * (40.0f / 65536.0f);
        puff->size = 1.0f + (float)(chance >> 24) * (2.0f / 256.0f);
        const uint8_t grey = (uint8_t)(176u + (other >> 24 & 63u));
        puff->colour[0] = puff->colour[1] = grey;
        puff->colour[2] = (uint8_t)(grey + 8u);
        // It hides an eighth to a quarter at its thickest, half way through, and nothing at
        // either end, so none appears or goes all at once.
        const uint32_t thick = 32u + (other >> 30) * 10u;
        const uint32_t half = WIMSY_PUFF_FRAMES / 2u;
        puff->colour[3] = (uint8_t)(thick * (age < half ? age : WIMSY_PUFF_FRAMES - age) / half);
    }
    return made;
}

void WimsyPuffScale(float out[2]) {
    out[0] = VIEW_FOCAL * (float)WIMSY_HEIGHT / (float)WIMSY_WIDTH;
    out[1] = VIEW_FOCAL;
}

float WimsyWindOf(uint32_t frame) {
    return (float)(frame % WIMSY_WIND_FRAMES) / (float)WIMSY_WIND_FRAMES;
}

void WimsyBladeCorner(const WimsyBlade *blade, float wind, uint32_t corner, float out[3]) {
    static const float UNIT[3][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f } };
    const float *const unit = UNIT[corner % 3u];
    // Where the blade is in its sway: the wind, later the farther right and down the floor it
    // stands, back and forth at an even pace.
    float phase = wind + blade->x * 0.125f + blade->z * 0.0625f;
    phase -= floorf(phase);
    const float sway = (fabsf(phase * 2.0f - 1.0f) - 0.5f) * (2.0f * WIMSY_BLADE_SWAY);
    out[0] = blade->x + unit[0] * WIMSY_BLADE_HALF_WIDTH + unit[1] * (blade->lean + sway);
    out[1] = unit[1] * blade->height;
    out[2] = blade->z;
}

uint32_t WimsyTextureSide(WimsyTexture texture) {
    static const uint32_t SIDES[WIMSY_TEXTURES] = { 2048u, 1024u, 4096u, 8192u };
    return texture < WIMSY_TEXTURES ? SIDES[texture] : 1u;
}

uint32_t WimsyTextureLevels(WimsyTexture texture) {
    static const uint32_t LEVELS[WIMSY_TEXTURES] = { 12u, 11u, 13u, 14u };
    return texture < WIMSY_TEXTURES ? LEVELS[texture] : 1u;
}

WimsyTexture WimsyFloorTexture(uint32_t level) {
    return level == 3u ? WIMSY_TEXTURE_FLOOR_4K : level == 4u ? WIMSY_TEXTURE_FLOOR_8K
                                                             : WIMSY_TEXTURE_FLOOR;
}

uint32_t WimsyTextureBlock(WimsyTexture texture) {
    return texture == WIMSY_TEXTURE_FLOOR_4K || texture == WIMSY_TEXTURE_FLOOR_8K ? 8u : 0u;
}

void WimsyTextureBlockAt(WimsyTexture texture, uint32_t level, uint32_t bx, uint32_t by,
                         uint8_t out[16]) {
    uint8_t colour[4];
    WimsyTexel(texture, level, bx * 8u, by * 8u, colour);
    // A void extent of the LDR profile (the ASTC chapter of the Khronos Data Format
    // Specification, 23.17): nine bits of 0x1FC, the dynamic range bit clear, two reserved ones
    // set, four extent coordinates of thirteen ones for no extent, then the colour, sixteen bits
    // a channel, each byte twice so every way of making eight bits of it gives the byte back.
    static const uint8_t HEAD[8] = { 0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    memcpy(out, HEAD, 8u);
    for (uint32_t k = 0; k < 4u; ++k) {
        out[8u + k * 2u] = colour[k];
        out[9u + k * 2u] = colour[k];
    }
}

void WimsyTexel(WimsyTexture texture, uint32_t level, uint32_t x, uint32_t y, uint8_t out[4]) {
    // The lane's levels, each far from its neighbours in some channel.
    static const uint8_t LANE[11][3] = {
        { 230, 40, 40 },  { 40, 200, 60 },  { 50, 80, 230 },   { 230, 210, 40 },
        { 220, 60, 210 }, { 40, 210, 220 }, { 240, 240, 240 }, { 240, 130, 30 },
        { 110, 50, 180 }, { 30, 110, 60 },  { 90, 90, 90 },
    };
    static const uint8_t STONE[4][3] = {
        { 96, 96, 104 }, { 124, 118, 110 }, { 84, 92, 100 }, { 136, 132, 126 }
    };
    out[3] = 255u;
    if (texture == WIMSY_TEXTURE_LANE) {
        memcpy(out, LANE[level < 11u ? level : 10u], 3u);
        return;
    }
    if (level >= 5u) {
        // The greys' mean, which smaller levels of a picture come to.
        out[0] = out[1] = out[2] = 110u;
        return;
    }
    // A stone is 128 texels of level nought. Each level is a fifth nearer the mean, as a level
    // made by averaging the one before loses its contrast.
    uint32_t stone = (x >> (7u - level)) * 73856093u ^ (y >> (7u - level)) * 19349663u;
    stone ^= stone >> 13;
    stone *= 0x5BD1E995u;
    stone ^= stone >> 15;
    for (uint32_t k = 0; k < 3u; ++k) {
        out[k] = (uint8_t)((STONE[stone & 3u][k] * (5u - level) + 110u * level + 2u) / 5u);
    }
}

uint32_t WimsyInstanceCount(uint32_t level) {
    return level == 1u                 ? 1u
           : level == 2u               ? SCENE_MODELS
           : WimsyLevelHeavy(level)    ? SCENE_MODELS + CROWD_MODELS
           : level == WIMSY_LEVEL_GAME ? SCENE_MODELS + WimsyShapeOf()->value[WIMSY_SHAPE_CROWD]
                                       : 0u;
}

/// Each key of the game level's shape: its name, its default, its range, the words of a word key,
/// and how a refusal says what it is not and what the run keeps.
static const struct {
    const char *name;
    uint32_t standard;
    uint32_t least;
    uint32_t most;
    const char *words[2];
    const char *not_a;
    const char *keeps;
} SHAPE[WIMSY_SHAPE_KEYS] = {
    { "crowd", GAME_CROWD_MODELS, 0u, WIMSY_CROWD_MOST, { NULL, NULL }, "a crowd",
      "the game level has" },
    { "parts", WIMSY_MESH_PARTS, 1u, WIMSY_MESH_PARTS, { NULL, NULL }, "a count of draws",
      "a model is drawn in" },
    { "submits", 1u, 1u, WIMSY_SUBMITS_MOST, { NULL, NULL }, "a count of lists",
      "the frame goes in" },
    { "ring", 1u, 1u, WIMSY_RING_MOST, { NULL, NULL }, "a count of places",
      "the uniform buffers keep" },
    { "binds", 0u, 0u, 1u, { "every", "changed" }, NULL, "the run has" },
    { "materials", WIMSY_MATERIALS_MOST, 1u, WIMSY_MATERIALS_MOST, { NULL, NULL },
      "a count of programs", "the parts take turns with" },
    { "order", 0u, 0u, 1u, { "material", "model" }, NULL, "the run has" },
    { "textures", 0u, 0u, 1u, { "on", "off" }, NULL, "the run has" },
};
_Static_assert(SCENE_MODELS + WIMSY_CROWD_MOST <= WIMSY_INSTANCES_MAX, "the largest crowd fits");

WimsyShape WimsyShapeDefault(void) {
    WimsyShape shape;
    for (uint32_t k = 0; k < WIMSY_SHAPE_KEYS; ++k) {
        shape.value[k] = SHAPE[k].standard;
    }
    return shape;
}

bool WimsyShapeIsDefault(const WimsyShape *shape) {
    for (uint32_t k = 0; k < WIMSY_SHAPE_KEYS; ++k) {
        if (shape->value[k] != SHAPE[k].standard) {
            return false;
        }
    }
    return true;
}

const char *WimsyShapeName(WimsyShapeKey key) {
    return key < WIMSY_SHAPE_KEYS ? SHAPE[key].name : "no key";
}

WimsyShapeKey WimsyShapeKeyOf(const char *word, size_t length) {
    for (uint32_t k = 0; k < WIMSY_SHAPE_KEYS; ++k) {
        if (strlen(SHAPE[k].name) == length && memcmp(SHAPE[k].name, word, length) == 0) {
            return (WimsyShapeKey)k;
        }
    }
    return WIMSY_SHAPE_KEYS;
}

bool WimsyShapeParse(WimsyShapeKey key, const char *text, size_t length, uint32_t *out) {
    if (key >= WIMSY_SHAPE_KEYS || length == 0u) {
        return false;
    }
    if (SHAPE[key].words[0] != NULL) {
        for (uint32_t w = 0; w < 2u; ++w) {
            if (strlen(SHAPE[key].words[w]) == length &&
                memcmp(SHAPE[key].words[w], text, length) == 0) {
                *out = w;
                return true;
            }
        }
        return false;
    }
    uint32_t number = 0;
    for (size_t i = 0; i < length; ++i) {
        // Checked before each digit is added, so no length of digits wraps to a good number; a
        // leading nought is refused, so each value has one spelling.
        if (text[i] < '0' || text[i] > '9' || number > SHAPE[key].most ||
            (i == 0u && text[i] == '0' && length > 1u)) {
            return false;
        }
        number = number * 10u + (uint32_t)(text[i] - '0');
    }
    if (number < SHAPE[key].least || number > SHAPE[key].most) {
        return false;
    }
    *out = number;
    return true;
}

const char *WimsyShapeSay(WimsyShapeKey key, uint32_t value, char *out, size_t out_size) {
    if (key < WIMSY_SHAPE_KEYS && SHAPE[key].words[0] != NULL) {
        snprintf(out, out_size, "%s", SHAPE[key].words[value != 0u ? 1u : 0u]);
    } else {
        snprintf(out, out_size, "%u", (unsigned)value);
    }
    return out;
}

size_t WimsyShapeRefusal(char *out, size_t out_size, WimsyShapeKey key, const char *quoted,
                         bool cut, uint32_t kept) {
    if (out == NULL || out_size == 0u) {
        return 0;
    }
    out[0] = '\0';
    if (key >= WIMSY_SHAPE_KEYS) {
        return 0;
    }
    char value[16];
    WimsyShapeSay(key, kept, value, sizeof(value));
    if (SHAPE[key].words[0] != NULL) {
        snprintf(out, out_size, "%s=%s%s is not %s or %s: %s %s", SHAPE[key].name, quoted,
                 cut ? "..." : "", SHAPE[key].words[0], SHAPE[key].words[1], SHAPE[key].keeps,
                 value);
    } else {
        snprintf(out, out_size, "%s=%s%s is not %s from %u to %u: %s %s%s", SHAPE[key].name,
                 quoted, cut ? "..." : "", SHAPE[key].not_a, (unsigned)SHAPE[key].least,
                 (unsigned)SHAPE[key].most, SHAPE[key].keeps, value,
                 key == WIMSY_SHAPE_RING ? (kept == 1u ? " address" : " addresses") : "");
    }
    return strlen(out);
}

size_t WimsyShapeDescribe(char *out, size_t out_size, const WimsyShape *shape) {
    if (out == NULL || out_size == 0u) {
        return 0;
    }
    out[0] = '\0';
    for (uint32_t k = 0; k < WIMSY_SHAPE_KEYS; ++k) {
        if (shape->value[k] == SHAPE[k].standard) {
            continue;
        }
        char value[16];
        const size_t used = strlen(out);
        snprintf(out + used, out_size - used, "%s%s %s", used > 0u ? ", " : "", SHAPE[k].name,
                 WimsyShapeSay((WimsyShapeKey)k, shape->value[k], value, sizeof(value)));
    }
    return strlen(out);
}

size_t WimsyShapeTag(char *out, size_t out_size, const WimsyShape *shape) {
    if (out == NULL || out_size == 0u) {
        return 0;
    }
    out[0] = '\0';
    for (uint32_t k = 0; k < WIMSY_SHAPE_KEYS; ++k) {
        if (shape->value[k] == SHAPE[k].standard) {
            continue;
        }
        const size_t used = strlen(out);
        if (SHAPE[k].words[0] != NULL) {
            snprintf(out + used, out_size - used, "%s%c%c", used > 0u ? " " : "",
                     SHAPE[k].name[0], SHAPE[k].words[shape->value[k] != 0u ? 1u : 0u][0]);
        } else {
            snprintf(out + used, out_size - used, "%s%c%u", used > 0u ? " " : "",
                     SHAPE[k].name[0], (unsigned)shape->value[k]);
        }
    }
    return strlen(out);
}

/// The shape asked for, the default until a run asks another.
static WimsyShape shape_asked;
static bool shape_set;

void WimsyShapeAsk(const WimsyShape *shape) {
    shape_asked = *shape;
    shape_set = true;
}

const WimsyShape *WimsyShapeOf(void) {
    if (!shape_set) {
        shape_asked = WimsyShapeDefault();
        shape_set = true;
    }
    return &shape_asked;
}

void WimsyShapeRun(const WimsyShape *shape, uint32_t run, uint32_t *first_index,
                   uint32_t *index_count) {
    const uint32_t runs = shape->value[WIMSY_SHAPE_PARTS];
    const uint32_t first = runs == 0u ? 0u : run * WIMSY_MESH_PARTS / runs;
    const uint32_t end = runs == 0u ? 0u : (run + 1u) * WIMSY_MESH_PARTS / runs;
    *first_index = first < WIMSY_MESH_PARTS ? WIMSY_MESH_PART[first].first_index : 0u;
    *index_count = 0u;
    for (uint32_t part = first; part < end && part < WIMSY_MESH_PARTS; ++part) {
        *index_count += WIMSY_MESH_PART[part].index_count;
    }
}

uint32_t WimsyShapeDraws(const WimsyShape *shape) {
    // The world's five draws and the one that shows the frame.
    return (SCENE_MODELS + shape->value[WIMSY_SHAPE_CROWD]) * shape->value[WIMSY_SHAPE_PARTS] + 6u;
}

void WimsyLookTexel(uint32_t texture, uint32_t x, uint32_t y, uint8_t out[4]) {
    const uint8_t value = x == texture && y == 0u ? 255u : 0u;
    out[0] = out[1] = out[2] = value;
    out[3] = 255u;
}

uint32_t WimsyInstancesFrom(uint32_t level, uint32_t frame, uint32_t frames, uint32_t first,
                            uint32_t count, WimsyInstance *out) {
    if (level >= 2u && level < WIMSY_LEVELS) {
        return SceneInstances(level, frame, frames, first, count, out);
    }
    return first == 0u && count > 0u ? WimsyInstancesOf(level, frame, frames, out) : 0u;
}

uint32_t WimsyInstancesOf(uint32_t level, uint32_t frame, uint32_t frames, WimsyInstance *out) {
    if (level >= 2u && level < WIMSY_LEVELS) {
        return SceneInstances(level, frame, frames, 0u, WIMSY_INSTANCES_MAX, out);
    }
    if (level != 1u) {
        return 0;
    }
    int32_t s = 0, c = 0, lean_s = 0, lean_c = 0;
    WimsySinCos(frame * ALONE_TURN, &s, &c);
    WimsySinCos(ALONE_LEAN, &lean_s, &lean_c);
    // A turn about the model's own y, then the lean about x that brings its top towards the eye.
    const float rows[3][3] = {
        { FromQ30(c), 0.0f, FromQ30(s) },
        { FromQ30(lean_s) * FromQ30(s), FromQ30(lean_c), -FromQ30(lean_s) * FromQ30(c) },
        { -FromQ30(lean_c) * FromQ30(s), FromQ30(lean_s), FromQ30(lean_c) * FromQ30(c) },
    };
    // The square of the way along, so the camera leaves slowly and the model is large for longer.
    const uint64_t along = WimsyPathAt(frame, frames);
    const uint32_t away = (uint32_t)ALONE_NEAR * 65536u +
                          (uint32_t)(((uint64_t)ALONE_AWAY * along * along) >> 16);
    InstanceFacing(&out[0], rows, (float)away / 65536.0f);
    return 1;
}

void WimsyLightOf(uint32_t level, WimsyLight *out) {
    (void)level;
    // From above the eye's right shoulder; a face turned away keeps two fifths of its colour.
    const WimsyLight light = { { 0.30f, 0.45f, 0.84f, 0.0f }, { 0.40f, 0.60f, 0.0f, 0.0f } };
    *out = light;
}

void WimsyComputeTexel(uint32_t texture, uint32_t level, uint32_t frame, uint32_t x, uint32_t y,
                       uint8_t out[4]) {
    out[0] = (uint8_t)(x * 5u + frame * 3u + texture * 16u);
    out[1] = (uint8_t)(y * 7u + frame + level * 32u);
    out[2] = (uint8_t)((x ^ y) * 9u + texture * 8u + frame * 2u);
    out[3] = 255u;
}

void WimsyChainClear(uint32_t chain, uint8_t out[4]) {
    out[0] = (uint8_t)(16u + chain * 8u);
    out[1] = 24u;
    out[2] = 40u;
    out[3] = 255u;
}

void WimsyChainSquareOf(uint32_t chain, uint32_t step, uint32_t frame, WimsyChainSquare *out) {
    static const uint8_t COLOURS[8][3] = {
        { 230, 60, 60 },  { 60, 200, 80 },  { 70, 100, 230 },  { 230, 210, 60 },
        { 210, 80, 210 }, { 60, 210, 220 }, { 240, 240, 240 }, { 240, 140, 40 },
    };
    // Anywhere the square fits whole, 49 places a side.
    const uint32_t places = WIMSY_CHAIN_SIDE - WIMSY_CHAIN_SQUARE + 1u;
    out->x = (chain * 7u + step * 5u + frame) % places;
    out->y = (step * 11u + chain * 3u + frame / 2u) % places;
    memcpy(out->colour, COLOURS[(chain + step) % 8u], 3u);
    out->colour[3] = 255u;
}

void WimsyChainTexel(uint32_t chain, uint32_t frame, uint32_t x, uint32_t y, uint8_t out[4]) {
    // The last square drawn over the texel, or the first target's clear.
    for (uint32_t step = WIMSY_CHAIN_STEPS; step-- > 0u;) {
        WimsyChainSquare square;
        WimsyChainSquareOf(chain, step, frame, &square);
        if (x >= square.x && x < square.x + WIMSY_CHAIN_SQUARE && y >= square.y &&
            y < square.y + WIMSY_CHAIN_SQUARE) {
            memcpy(out, square.colour, 4u);
            return;
        }
    }
    WimsyChainClear(chain, out);
}

void WimsyLoadTexel(uint32_t load, uint32_t x, uint32_t y, uint8_t out[4]) {
    const uint32_t bx = x / 8u, by = y / 8u;
    out[0] = (uint8_t)(bx * 29u + load * 7u);
    out[1] = (uint8_t)(by * 31u + load * 3u);
    out[2] = (uint8_t)((bx + by) * 17u + load * 11u);
    out[3] = 255u;
}

void WimsyLoadBlock(uint32_t load, uint32_t bx, uint32_t by, uint8_t out[16]) {
    uint8_t colour[4];
    WimsyLoadTexel(load, bx * 8u, by * 8u, colour);
    // A void extent, as the floor's blocks are (WimsyTextureBlockAt).
    static const uint8_t HEAD[8] = { 0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    memcpy(out, HEAD, 8u);
    for (uint32_t k = 0; k < 4u; ++k) {
        out[8u + k * 2u] = colour[k];
        out[9u + k * 2u] = colour[k];
    }
}

/// A plaque's board and its letters.
static const uint8_t PLAQUE_BOARD[4] = { 24, 28, 40, 255 };
static const uint8_t PLAQUE_INK[4] = { 240, 236, 220, 255 };

/// Each plaque's two lines, written once: a texel lookup reads them rather than formatting them.
static char plaque_line[WIMSY_PLAQUES][2][24];
static bool plaque_lines_made;

static void MakePlaqueLines(void) {
    for (uint32_t plaque = 0; plaque < WIMSY_PLAQUES; ++plaque) {
        char(*const line)[24] = plaque_line[plaque];
        if (plaque < WIMSY_COMPUTE_TEXTURES) {
            snprintf(line[0], sizeof(line[0]), "COMPUTE %02u", (unsigned)plaque);
            snprintf(line[1], sizeof(line[1]), "%u LEVELS", (unsigned)WIMSY_COMPUTE_LEVELS);
        } else if (plaque < WIMSY_COMPUTE_TEXTURES + WIMSY_CHAINS) {
            snprintf(line[0], sizeof(line[0]), "CHAIN %02u",
                     (unsigned)(plaque - WIMSY_COMPUTE_TEXTURES));
            snprintf(line[1], sizeof(line[1]), "%u PASSES", (unsigned)WIMSY_CHAIN_STEPS);
        } else {
            snprintf(line[0], sizeof(line[0]), "LOAD %u",
                     (unsigned)(plaque - WIMSY_COMPUTE_TEXTURES - WIMSY_CHAINS));
            snprintf(line[1], sizeof(line[1]), "ASTC 8X8");
        }
    }
    plaque_lines_made = true;
}

void WimsyPlaqueTexel(uint32_t x, uint32_t y, uint8_t out[4]) {
    memcpy(out, PLAQUE_BOARD, 4u);
    const uint32_t plaque = y / WIMSY_PLAQUE_HEIGHT * (WIMSY_PLAQUES_SIDE / WIMSY_PLAQUE_WIDTH) +
                            x / WIMSY_PLAQUE_WIDTH;
    if (x >= WIMSY_PLAQUES_SIDE || plaque >= WIMSY_PLAQUES) {
        return;
    }
    if (!plaque_lines_made) {
        MakePlaqueLines();
    }
    const uint32_t column = x % WIMSY_PLAQUE_WIDTH / FONTVGA_WIDTH;
    const char *const text = plaque_line[plaque][y % WIMSY_PLAQUE_HEIGHT / FONTVGA_HEIGHT];
    if (column >= strlen(text)) {
        return;
    }
    const uint8_t row = FONTVGA[(uint8_t)text[column]][y % FONTVGA_HEIGHT];
    if ((row >> (7u - x % FONTVGA_WIDTH) & 1u) != 0u) {
        memcpy(out, PLAQUE_INK, 4u);
    }
}

void WimsyLegendAsk(bool on) {
    legend_asked = on;
}

bool WimsyLegendOf(void) {
    return legend_asked;
}

WimsyMachine WimsyMachineRight(uint32_t level) {
    const WimsyMachine machine = {
        level == 0u ? 1u : 4u, level != 0u, true, true, 0u,   0u,   true,
        0u,                    true,        0u,   false, 0u,  true, true, true, 0u,   true
    };
    return machine;
}

// The reference rasteriser. A frame is worked out a tile at a time, so what it keeps a sample is
// a tile's worth whatever the target's size.

#define TILE 32u
#define SAMPLES_MAX 4u
/// A sample and the four places WIMSY_EDGE_MARGIN from it.
#define PLACES 5u
static const double PLACE[PLACES][2] = {
    { 0.0, 0.0 }, { 1.0, 0.0 }, { -1.0, 0.0 }, { 0.0, 1.0 }, { 0.0, -1.0 },
};

/// A model's corner in the target: its pixel, its depth, one over its w, and its normal turned
/// into the world.
typedef struct {
    double x, y, z, over_w;
    double normal[3];
    /// A world vertex's texture coordinates.
    double u, v;
    /// Where it is in clip space, before the divide: what the near distance cuts by.
    double clip[4];
} Corner;

/// A triangle set up for a tile: its three edge functions, positive inside whichever way it is
/// wound, its depth as a plane over the target, and what its shading interpolates.
typedef struct {
    double a[3], b[3], c[3];
    /// How much an edge function changes over WIMSY_EDGE_MARGIN at most, and the depth; and
    /// over a pixel, from its centre to any sample's farthest place.
    double reach[3];
    double pixel_reach[3];
    double depth_x, depth_y, depth_0, depth_reach;
    double over_w[3];
    double normal[3][3];
    double colour[3];
    double left, right, top, bottom;
    /// Facing the eye, by more than a rounding could undo.
    bool front;
    /// Not facing away by more than a rounding could undo: it may be drawn.
    bool maybe;
    /// What a machine draws: facing the eye as its own corners have it.
    bool drawn;
    WimsyMaterial material;
    /// The texture coordinates over w and one over w, each a plane over the target: at (x, y)
    /// the coordinate is its plane's value over the last one's.
    double u_plane[3], v_plane[3], w_plane[3];
    /// Which surface it is a piece of: a model, the world, or a blade of grass by itself. The
    /// triangles of one meet edge to edge, so where one stops the next begins.
    uint32_t surface;
    /// A screen's texture, as its draw says.
    WimsyScreen screen;
    uint32_t index;
    uint32_t mip;
} Triangle;

/// The world's surface, and the first blade's; a model's is its number.
#define SURFACE_WORLD 0x10000u
#define SURFACE_BLADE 0x20000u
#define SURFACE_NONE UINT32_MAX

typedef struct {
    /// The nearest fragment of the surface in hand at each of the sample's places, FLT_MAX
    /// where it has none, and which surface that is.
    float nearest[PLACES];
    uint32_t surface;
    /// The depth nothing farther can show through: the least, over the surfaces that have a
    /// fragment at every place, of the surface's farthest of the five; FLT_MAX when no surface
    /// has, and the clear colour may show. One surface, not several between them: two blades
    /// of grass that each reach some of the places may both miss the sample itself, where a
    /// model's triangles, meeting edge to edge, cannot.
    float cover;
    /// The nearest fragment of any surface at any place.
    float least;
    /// The range of the colours that may show.
    uint8_t low[3];
    uint8_t high[3];
    bool any;
} Sample;

/// What the ideal machine keeps a sample.
typedef struct {
    float depth;
    uint8_t colour[3];
} Drawn;

/// What one thread of a frame's work keeps to itself (cores.h), the rest of a scene being read by
/// all of them: the model it holds turned into the target, and which; the tile in hand, its
/// samples and its pixels' ranges; the triangle it sets up; and the blades that reach its row of
/// tiles, in their order, for the scene that made them, since a tile looks at its row's alone, not
/// at the whole field.
typedef struct {
    Corner corners[WIMSY_MESH_VERTICES];
    Sample samples[TILE * TILE * SAMPLES_MAX];
    Drawn drawn[TILE * TILE * SAMPLES_MAX];
    uint8_t tile_low[TILE * TILE][4];
    uint8_t tile_high[TILE * TILE][4];
    Triangle triangle;
    uint32_t blade_row[WIMSY_BLADES_MAX];
    uint32_t blade_row_count;
    uint32_t blade_row_down;
    uint32_t blade_row_scene;
} Worker;

static Worker workers[CORES_MAX];

static WimsyInstance scene_instance[WIMSY_INSTANCES_MAX];
static WimsyWorldVertex world_vertices[WIMSY_WORLD_VERTICES_MAX];
static WimsyWorldDraw world_draws[WIMSY_WORLD_DRAWS_MAX];
static Corner world_corners[WIMSY_WORLD_VERTICES_MAX];
// The grass, and the tiles each blade may reach, first and last across and down: a field is too
// many triangles to try each against every tile.
static WimsyBlade scene_blades[WIMSY_BLADES_MAX];
// The smoke: the frame's puffs, and each one's middle on the target with its reach across and
// down in pixels; a reach of nought for a puff the near or the far distance cuts away.
static WimsyPuff scene_puffs[WIMSY_PUFFS_MAX];
static Corner puff_middle[WIMSY_PUFFS_MAX];
static double puff_reach[WIMSY_PUFFS_MAX][2];
static uint8_t blade_tiles[WIMSY_BLADES_MAX][4];
// How many scenes have been made, each one's number its own (Scene.made).
static uint32_t scenes_made;
static uint8_t sprite_texels[WIMSY_SPRITE_BYTES];
static bool sprite_made;
static GameWorld sprite_world;
static WimsySprite frame_sprites[WIMSY_SPRITES];

/// A frame as the reference draws it.
typedef struct {
    uint32_t level;
    uint32_t sample_count;
    uint32_t instances;
    uint32_t world_count;
    uint32_t draws;
    /// The grass: how many blades, the wind they stand in, and the matrix they are seen through.
    uint32_t blades;
    /// Which scene this is (scenes_made), for what is kept of it between tiles (blade_row).
    uint32_t made;
    float wind;
    float view[16];
    uint32_t puffs;
    /// The judge's frame, whose colours are ranges, or a machine's, whose colours are its own.
    bool judging;
    /// The frame whose buffers the machine reads: this one, or an earlier one's when it is late.
    uint32_t shown;
    WimsyLight light;
    WimsyMachine machine;
    /// Whose copy of the scene this is: the worker that reads it, and whose state it works in.
    uint32_t worker;
    /// Which instance the worker's corners hold, and the target rectangle its corners span; and
    /// every instance's rectangle, left, right, top and bottom, so one that misses a tile is not
    /// held.
    uint32_t held;
    double left, right, top, bottom;
    double span[WIMSY_INSTANCES_MAX][4];
    /// Where each sample is inside a pixel, by the pixel's place in the 2 by 2 grid the sample
    /// locations are programmed over: the standard ones for four samples, the centre for one.
    double place[2][2][SAMPLES_MAX][2];
    /// The machine's nudge in pixels, its 128ths as a double.
    double nudge;
    /// The shift that divides by sample_count, one or four: what the samples' mean takes.
    uint32_t sample_shift;
} Scene;

static void SamplePlaces(Scene *scene) {
    for (uint32_t py = 0; py < 2u; ++py) {
        for (uint32_t px = 0; px < 2u; ++px) {
            for (uint32_t s = 0; s < SAMPLES_MAX; ++s) {
                const uint8_t location = scene->sample_count == 4u
                                             ? CoverageLocation(COVERAGE_STANDARD_4X, 4u, px, py, s)
                                             : 0x88u;
                scene->place[py][px][s][0] = (double)(location & 0xFu) / 16.0;
                scene->place[py][px][s][1] = (double)(location >> 4) / 16.0;
            }
        }
    }
}

/// Where sample @p s of the pixel at (@p px, @p py) is inside it: a machine's place moved by its
/// nudge, which SceneOf works out once, the judge's as it is.
static void SamplePlace(const Scene *scene, uint32_t px, uint32_t py, uint32_t s, double *x,
                        double *y) {
    *x = scene->place[py & 1u][px & 1u][s][0] + (scene->judging ? 0.0 : scene->nudge);
    *y = scene->place[py & 1u][px & 1u][s][1];
}

/// A corner's place on the target and its depth from its place in clip space. One behind the
/// near distance has none that means anything: Emit cuts its triangle before any is read.
static void Divide(Corner *corner) {
    corner->over_w = 1.0 / corner->clip[3];
    corner->x = (corner->clip[0] * corner->over_w + 1.0) * 0.5 * (double)WIMSY_WIDTH;
    corner->y = (1.0 - corner->clip[1] * corner->over_w) * 0.5 * (double)WIMSY_HEIGHT;
    corner->z = corner->clip[2] * corner->over_w;
}

/// Whether a corner is behind the near distance, where clip space's depth is under nought.
static bool Behind(const Corner *corner) {
    return corner->clip[2] < 0.0;
}

/// The model's vertices and normals as the vertex buffer's floats give them, every instance's the
/// same: worked out once, not for every tile each instance is held for.
static double mesh_place[WIMSY_MESH_VERTICES][3];
static double mesh_normal[WIMSY_MESH_VERTICES][3];
static bool mesh_made;

static void MakeMesh(void) {
    for (uint32_t v = 0; v < WIMSY_MESH_VERTICES; ++v) {
        const WimsyMeshVertex *const vertex = &WIMSY_MESH_VERTEX[v];
        mesh_place[v][0] = (double)((float)vertex->x / (float)WIMSY_MESH_SCALE);
        mesh_place[v][1] = (double)((float)vertex->y / (float)WIMSY_MESH_SCALE);
        mesh_place[v][2] = (double)((float)vertex->z / (float)WIMSY_MESH_SCALE);
        mesh_normal[v][0] = (double)((float)vertex->nx / 127.0f);
        mesh_normal[v][1] = (double)((float)vertex->ny / 127.0f);
        mesh_normal[v][2] = (double)((float)vertex->nz / 127.0f);
    }
    mesh_made = true;
}

/// Turns instance @p index's model into the target.
static void HoldInstance(Scene *scene, uint32_t index) {
    const WimsyInstance *const instance = &scene_instance[index];
    const float *const m = instance->to_clip;
    scene->left = scene->top = DBL_MAX;
    scene->right = scene->bottom = -DBL_MAX;
    if (!mesh_made) {
        MakeMesh();
    }
    uint32_t behind = 0;
    for (uint32_t v = 0; v < WIMSY_MESH_VERTICES; ++v) {
        // The floats the vertex buffer holds, through the matrix the uniform buffer holds.
        const double x = mesh_place[v][0];
        const double y = mesh_place[v][1];
        const double z = mesh_place[v][2];
        const double cx = (double)m[0] * x + (double)m[4] * y + (double)m[8] * z + (double)m[12];
        const double cy = (double)m[1] * x + (double)m[5] * y + (double)m[9] * z + (double)m[13];
        const double cz = (double)m[2] * x + (double)m[6] * y + (double)m[10] * z + (double)m[14];
        const double cw = (double)m[3] * x + (double)m[7] * y + (double)m[11] * z + (double)m[15];
        Corner *const corner = &workers[scene->worker].corners[v];
        corner->clip[0] = cx;
        corner->clip[1] = cy;
        corner->clip[2] = cz;
        corner->clip[3] = cw;
        Divide(corner);
        behind += Behind(corner) ? 1u : 0u;
        const double *const n = mesh_normal[v];
        for (uint32_t row = 0; row < 3u; ++row) {
            corner->normal[row] = (double)instance->turn[row][0] * n[0] +
                                  (double)instance->turn[row][1] * n[1] +
                                  (double)instance->turn[row][2] * n[2];
        }
        if (!Behind(corner)) {
            scene->left = corner->x < scene->left ? corner->x : scene->left;
            scene->right = corner->x > scene->right ? corner->x : scene->right;
            scene->top = corner->y < scene->top ? corner->y : scene->top;
            scene->bottom = corner->y > scene->bottom ? corner->y : scene->bottom;
        }
    }
    if (behind != 0u && behind != WIMSY_MESH_VERTICES) {
        // The near distance cuts the model: what is left of it may land anywhere.
        scene->left = scene->top = 0.0;
        scene->right = (double)WIMSY_WIDTH;
        scene->bottom = (double)WIMSY_HEIGHT;
    }
    scene->held = index;
}

static double Least(double a, double b, double c) {
    const double least = a < b ? a : b;
    return least < c ? least : c;
}

static double Most(double a, double b, double c) {
    const double most = a > b ? a : b;
    return most > c ? most : c;
}

/// Sets up the triangle of corners @p v, drawn with @p material in @p colour. False when it lies
/// outside the tile at (@p x0, @p y0) or has no area at all.
static bool SetUp(const Scene *scene, const Corner *const v[3], const double colour[3],
                  WimsyMaterial material, double x0, double y0, Triangle *out) {
    out->left = Least(v[0]->x, v[1]->x, v[2]->x) - WIMSY_EDGE_MARGIN;
    out->right = Most(v[0]->x, v[1]->x, v[2]->x) + WIMSY_EDGE_MARGIN;
    out->top = Least(v[0]->y, v[1]->y, v[2]->y) - WIMSY_EDGE_MARGIN;
    out->bottom = Most(v[0]->y, v[1]->y, v[2]->y) + WIMSY_EDGE_MARGIN;
    if (out->right < x0 || out->left > x0 + (double)TILE || out->bottom < y0 ||
        out->top > y0 + (double)TILE) {
        return false;
    }
    // Twice the area with y downwards: negative for a triangle counter clockwise in clip space,
    // which is the front (the fixed suite's faces case).
    const double area = (v[1]->x - v[0]->x) * (v[2]->y - v[0]->y) -
                        (v[1]->y - v[0]->y) * (v[2]->x - v[0]->x);
    const double size = fabs(area);
    if (size < 1e-12) {
        return false;
    }
    // Only a model's faces are culled; the world's quads are drawn whichever way they face. A
    // triangle thinner than the margin faces whichever way a machine's own corners make it: it
    // may be drawn, and it is sure to face the eye only when it is thicker than that.
    const bool culled = material == WIMSY_MATERIAL_MODEL && scene->machine.cull;
    const double longest =
        Most(hypot(v[1]->x - v[0]->x, v[1]->y - v[0]->y), hypot(v[2]->x - v[1]->x, v[2]->y - v[1]->y),
             hypot(v[0]->x - v[2]->x, v[0]->y - v[2]->y));
    const double thin = longest * WIMSY_EDGE_MARGIN;
    out->front = culled ? area < -thin : size > thin;
    out->maybe = !culled || area < thin;
    out->drawn = !culled || area < (scene->machine.thin_faces ? thin : 0.0);
    out->material = material;
    const double sign = area < 0.0 ? -1.0 : 1.0;
    memset(out->u_plane, 0, sizeof(out->u_plane));
    memset(out->v_plane, 0, sizeof(out->v_plane));
    memset(out->w_plane, 0, sizeof(out->w_plane));
    for (uint32_t i = 0; i < 3u; ++i) {
        // Edge i is the one across from corner i, so its function over the area is that corner's
        // weight.
        const Corner *const from = v[(i + 1u) % 3u];
        const Corner *const to = v[(i + 2u) % 3u];
        out->a[i] = -(to->y - from->y) * sign;
        out->b[i] = (to->x - from->x) * sign;
        out->c[i] = -(out->a[i] * from->x + out->b[i] * from->y);
        const double steepest = fabs(out->a[i]) > fabs(out->b[i]) ? fabs(out->a[i])
                                                                 : fabs(out->b[i]);
        out->reach[i] = steepest * WIMSY_EDGE_MARGIN;
        out->pixel_reach[i] = (fabs(out->a[i]) + fabs(out->b[i])) * (0.5 + WIMSY_EDGE_MARGIN);
        out->over_w[i] = v[i]->over_w / size;
        memcpy(out->normal[i], v[i]->normal, sizeof(out->normal[i]));
        const double edge[3] = { out->a[i], out->b[i], out->c[i] };
        for (uint32_t k = 0; k < 3u; ++k) {
            out->u_plane[k] += edge[k] * out->over_w[i] * v[i]->u;
            out->v_plane[k] += edge[k] * out->over_w[i] * v[i]->v;
            out->w_plane[k] += edge[k] * out->over_w[i];
        }
    }
    out->depth_x = (out->a[0] * v[0]->z + out->a[1] * v[1]->z + out->a[2] * v[2]->z) / size;
    out->depth_y = (out->b[0] * v[0]->z + out->b[1] * v[1]->z + out->b[2] * v[2]->z) / size;
    out->depth_0 = (out->c[0] * v[0]->z + out->c[1] * v[1]->z + out->c[2] * v[2]->z) / size;
    const double steepest = fabs(out->depth_x) > fabs(out->depth_y) ? fabs(out->depth_x)
                                                                    : fabs(out->depth_y);
    out->depth_reach = steepest * WIMSY_EDGE_MARGIN;
    if (material == WIMSY_MATERIAL_MARK && scene->machine.bias) {
        // Towards the eye by the bias's slope part, its factor times the steepest change over a
        // pixel, and its steps of a 24 bit buffer.
        out->depth_0 += (double)WIMSY_MARK_BIAS_SLOPE * steepest +
                        (double)WIMSY_MARK_BIAS_UNITS / 16777216.0;
    }
    memcpy(out->colour, colour, sizeof(out->colour));
    return true;
}

/// The texel of @p texture's level @p level at (@p x, @p y), which wrap around its sides. Every
/// side is a power of two, so the wrap is a mask; a side that is not takes the remainder. ucas
/// proves wrapold(x: i64) = ((x % S) + S) % S and wrapnew(x: i64) = i64(u64(x) & (S - 1)) equal
/// for every x by SAT (equiv wrapold wrapnew), for each side S from 1 to 8192.
static void TexelAt(WimsyTexture texture, uint32_t level, int64_t x, int64_t y, double out[3]) {
    const int64_t side = (int64_t)(WimsyTextureSide(texture) >> level);
    const int64_t size = side > 0 ? side : 1;
    const bool power = (size & (size - 1)) == 0;
    const uint64_t mask = (uint64_t)size - 1u;
    const uint32_t wx = power ? (uint32_t)((uint64_t)x & mask) : (uint32_t)(((x % size) + size) % size);
    const uint32_t wy = power ? (uint32_t)((uint64_t)y & mask) : (uint32_t)(((y % size) + size) % size);
    uint8_t texel[4];
    WimsyTexel(texture, level, wx, wy, texel);
    out[0] = RefCodeDouble(texel[0]);
    out[1] = RefCodeDouble(texel[1]);
    out[2] = RefCodeDouble(texel[2]);
}

/// What a lookup of level @p level at (@p u, @p v) gives, the four texels around it weighed.
static void Bilinear(WimsyTexture texture, uint32_t level, double u, double v, double out[3]) {
    const double side = (double)(WimsyTextureSide(texture) >> level);
    const double x = u * (side > 1.0 ? side : 1.0) - 0.5, y = v * (side > 1.0 ? side : 1.0) - 0.5;
    const double below_x = RefFloor(x), below_y = RefFloor(y);
    const double fx = x - below_x, fy = y - below_y;
    const int64_t tx = (int64_t)below_x, ty = (int64_t)below_y;
    double texel[4][3];
    for (uint32_t i = 0; i < 4u; ++i) {
        TexelAt(texture, level, tx + (int64_t)(i & 1u), ty + (int64_t)(i >> 1), texel[i]);
    }
    for (uint32_t k = 0; k < 3u; ++k) {
        const double top = texel[0][k] + (texel[1][k] - texel[0][k]) * fx;
        const double bottom = texel[2][k] + (texel[3][k] - texel[2][k]) * fx;
        out[k] = top + (bottom - top) * fy;
    }
}

/// The range a lookup at (@p u, @p v) may give at any level of detail from @p least to @p most:
/// every texel a lookup there can weigh, on every level it can reach.
static void TexelRange(WimsyTexture texture, double u, double v, double least, double most,
                       double low[3], double high[3]) {
    const uint32_t last = WimsyTextureLevels(texture) - 1u;
    const uint32_t from = least <= 0.0 ? 0u : (uint32_t)RefFloor(least);
    const uint32_t to = most <= 0.0 ? 0u : most >= (double)last ? last : (uint32_t)RefCeil(most);
    for (uint32_t k = 0; k < 3u; ++k) {
        low[k] = 255.0;
        high[k] = 0.0;
    }
    for (uint32_t level = from < last ? from : last; level <= to; ++level) {
        const double side = (double)(WimsyTextureSide(texture) >> level);
        const double x = u * (side > 1.0 ? side : 1.0) - 0.5, y = v * (side > 1.0 ? side : 1.0) - 0.5;
        // A sixteenth of a texel either way, for where a machine's own arithmetic puts the lookup.
        const int64_t first_x = (int64_t)RefFloor(x - 0.0625);
        const int64_t last_x = (int64_t)RefFloor(x + 0.0625) + 1;
        const int64_t first_y = (int64_t)RefFloor(y - 0.0625);
        const int64_t last_y = (int64_t)RefFloor(y + 0.0625) + 1;
        for (int64_t ty = first_y; ty <= last_y; ++ty) {
            for (int64_t tx = first_x; tx <= last_x; ++tx) {
                double texel[3];
                TexelAt(texture, level, tx, ty, texel);
                for (uint32_t k = 0; k < 3u; ++k) {
                    low[k] = texel[k] < low[k] ? texel[k] : low[k];
                    high[k] = texel[k] > high[k] ? texel[k] : high[k];
                }
            }
        }
    }
}

/// A textured triangle's coordinates at (@p x, @p y) and, in texels of level nought, the larger
/// of each one's two changes over a pixel. False where the triangle's plane is behind the eye.
static bool Coordinates(const Triangle *t, WimsyTexture texture, double x, double y, double *u,
                        double *v, double change[4]) {
    const double w = t->w_plane[0] * x + t->w_plane[1] * y + t->w_plane[2];
    if (w <= 0.0) {
        return false;
    }
    *u = (t->u_plane[0] * x + t->u_plane[1] * y + t->u_plane[2]) / w;
    *v = (t->v_plane[0] * x + t->v_plane[1] * y + t->v_plane[2]) / w;
    const double side = (double)WimsyTextureSide(texture);
    change[0] = (t->u_plane[0] - *u * t->w_plane[0]) / w * side;
    change[1] = (t->u_plane[1] - *u * t->w_plane[1]) / w * side;
    change[2] = (t->v_plane[0] - *v * t->w_plane[0]) / w * side;
    change[3] = (t->v_plane[1] - *v * t->w_plane[1]) / w * side;
    return true;
}

/// A textured triangle's colour at (@p x, @p y): a machine's own, or for the judge the range of
/// what any machine the specification allows may give.
static void ShadeTexture(const Scene *scene, const Triangle *t, double x, double y, double low[3],
                         double high[3]) {
    const WimsyTexture texture = t->material == WIMSY_MATERIAL_FLOOR
                                     ? WimsyFloorTexture(scene->level)
                                     : WIMSY_TEXTURE_LANE;
    const double last = (double)(WimsyTextureLevels(texture) - 1u);
    double u = 0.0, v = 0.0, change[4];
    if (!Coordinates(t, texture, x, y, &u, &v, change)) {
        for (uint32_t k = 0; k < 3u; ++k) {
            low[k] = 0.0;
            high[k] = 255.0;
        }
        return;
    }
    if (!scene->judging) {
        // The level of detail the specification's own formula gives: the longer of the two
        // changes over a pixel, each a length.
        const double along_x = sqrt(change[0] * change[0] + change[2] * change[2]);
        const double along_y = sqrt(change[1] * change[1] + change[3] * change[3]);
        const double longer = along_x > along_y ? along_x : along_y;
        double level = (longer > 0.0 ? log2(longer) : 0.0) + (double)scene->machine.coarser;
        level = level < 0.0 ? 0.0 : level > last ? last : level;
        if (!scene->machine.between_levels) {
            level = RefFloor(level + 0.5);
        }
        double finer[3], coarser[3];
        Bilinear(texture, (uint32_t)RefFloor(level), u, v, finer);
        Bilinear(texture, (uint32_t)RefCeil(level), u, v, coarser);
        for (uint32_t k = 0; k < 3u; ++k) {
            low[k] = high[k] = finer[k] + (coarser[k] - finer[k]) * (level - RefFloor(level));
        }
        return;
    }
    // A machine measures the changes over a block of two by two pixels, so anywhere within a
    // pixel of this one; and may take any level from the larger of the two coordinates' changes
    // to their sum (OpenGL 4.6, 8.14.1), an eighth of a level either way.
    double least = 1e30, most = 0.0;
    static const double AROUND[5][2] = { { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (uint32_t i = 0; i < 5u; ++i) {
        double pu = 0.0, pv = 0.0;
        if (i > 0u && !Coordinates(t, texture, x + AROUND[i][0], y + AROUND[i][1], &pu, &pv, change)) {
            continue;
        }
        const double in_u = fabs(change[0]) > fabs(change[1]) ? fabs(change[0]) : fabs(change[1]);
        const double in_v = fabs(change[2]) > fabs(change[3]) ? fabs(change[2]) : fabs(change[3]);
        const double larger = in_u > in_v ? in_u : in_v;
        least = larger < least ? larger : least;
        most = in_u + in_v > most ? in_u + in_v : most;
    }
    double from = (least > 0.0 ? log2(least) : -64.0) - WIMSY_LOD_MARGIN;
    double to = (most > 0.0 ? log2(most) : -64.0) + WIMSY_LOD_MARGIN;
    from = from < 0.0 ? 0.0 : from > last ? last : from;
    to = to < 0.0 ? 0.0 : to > last ? last : to;
    if (texture != WIMSY_TEXTURE_LANE) {
        TexelRange(texture, u, v, from, to, low, high);
        if (WimsyTextureBlock(texture) != 0u) {
            for (uint32_t k = 0; k < 3u; ++k) {
                low[k] = low[k] > WIMSY_ASTC_MARGIN ? low[k] - WIMSY_ASTC_MARGIN : 0.0;
                high[k] = high[k] < 255.0 - WIMSY_ASTC_MARGIN ? high[k] + WIMSY_ASTC_MARGIN : 255.0;
            }
        }
        return;
    }
    // The lane's levels are each one colour, so a level between two is that far from one to the
    // other: the range is over the levels of detail alone, its ends and each whole level between.
    for (uint32_t k = 0; k < 3u; ++k) {
        low[k] = 255.0;
        high[k] = 0.0;
    }
    for (double level = from;; level = RefFloor(level) + 1.0 < to ? RefFloor(level) + 1.0 : to) {
        double finer[3], coarser[3];
        TexelAt(texture, (uint32_t)RefFloor(level), 0, 0, finer);
        TexelAt(texture, (uint32_t)RefCeil(level), 0, 0, coarser);
        for (uint32_t k = 0; k < 3u; ++k) {
            const double value = finer[k] + (coarser[k] - finer[k]) * (level - RefFloor(level));
            low[k] = value < low[k] ? value : low[k];
            high[k] = value > high[k] ? value : high[k];
        }
        if (level >= to) {
            break;
        }
    }
}

/// How many texels a side a screen's texture is.
static uint32_t ScreenSide(const Triangle *t) {
    return t->screen == WIMSY_SCREEN_COMPUTE
               ? WIMSY_COMPUTE_SIDE >> t->mip
               : t->screen == WIMSY_SCREEN_CHAIN
                     ? WIMSY_CHAIN_SIDE
                     : t->screen == WIMSY_SCREEN_LOAD ? WIMSY_LOAD_SIDE : WIMSY_PLAQUES_SIDE;
}

/// The texel of a screen's texture at (@p x, @p y), kept inside it as the sampler keeps it.
static void ScreenTexel(const Scene *scene, const Triangle *t, int64_t x, int64_t y,
                        uint8_t out[4]) {
    const int64_t side = (int64_t)ScreenSide(t);
    const uint32_t tx = (uint32_t)(x < 0 ? 0 : x >= side ? side - 1 : x);
    const uint32_t ty = (uint32_t)(y < 0 ? 0 : y >= side ? side - 1 : y);
    // The frame's textures, or the frame before's on a machine whose screens are late.
    const uint32_t frame = scene->machine.screens || scene->shown == 0u ? scene->shown
                                                                       : scene->shown - 1u;
    if (t->screen == WIMSY_SCREEN_COMPUTE) {
        WimsyComputeTexel(t->index, t->mip, frame, tx, ty, out);
    } else if (t->screen == WIMSY_SCREEN_CHAIN) {
        WimsyChainTexel(t->index, frame, tx, ty, out);
    } else if (t->screen == WIMSY_SCREEN_LOAD) {
        WimsyLoadTexel(frame * WIMSY_LOADS + t->index, tx, ty, out);
    } else {
        WimsyPlaqueTexel(tx, ty, out);
    }
}

/// A screen's colour at (@p x, @p y). A machine's own: the texel under the place. The judge's:
/// the range of the texels under the pixel the place is in, a 32nd of a pixel to spare, since a
/// machine shades a pixel wherever in it it likes; any colour where that is more than sixteen
/// texels a side, a screen too far or too slanted to hold to its texels.
static void ShadeScreen(const Scene *scene, const Triangle *t, double x, double y, double low[3],
                        double high[3]) {
    const double side = (double)ScreenSide(t);
    for (uint32_t k = 0; k < 3u; ++k) {
        low[k] = 0.0;
        high[k] = 255.0;
    }
    uint8_t texel[4];
    if (!scene->judging) {
        const double w = t->w_plane[0] * x + t->w_plane[1] * y + t->w_plane[2];
        if (w <= 0.0) {
            return;
        }
        const double u = (t->u_plane[0] * x + t->u_plane[1] * y + t->u_plane[2]) / w;
        const double v = (t->v_plane[0] * x + t->v_plane[1] * y + t->v_plane[2]) / w;
        ScreenTexel(scene, t, (int64_t)RefFloor(u * side), (int64_t)RefFloor(v * side), texel);
        for (uint32_t k = 0; k < 3u; ++k) {
            low[k] = high[k] = (double)texel[k];
        }
        return;
    }
    double least[2] = { DBL_MAX, DBL_MAX }, most[2] = { -DBL_MAX, -DBL_MAX };
    const double pixel_x = RefFloor(x), pixel_y = RefFloor(y);
    for (uint32_t corner = 0; corner < 4u; ++corner) {
        const double cx = pixel_x + (corner % 2u == 0u ? -WIMSY_EDGE_MARGIN : 1.0 + WIMSY_EDGE_MARGIN);
        const double cy = pixel_y + (corner / 2u == 0u ? -WIMSY_EDGE_MARGIN : 1.0 + WIMSY_EDGE_MARGIN);
        const double w = t->w_plane[0] * cx + t->w_plane[1] * cy + t->w_plane[2];
        if (w <= 0.0) {
            return;
        }
        const double at[2] = { (t->u_plane[0] * cx + t->u_plane[1] * cy + t->u_plane[2]) / w * side,
                               (t->v_plane[0] * cx + t->v_plane[1] * cy + t->v_plane[2]) / w * side };
        for (uint32_t k = 0; k < 2u; ++k) {
            least[k] = at[k] < least[k] ? at[k] : least[k];
            most[k] = at[k] > most[k] ? at[k] : most[k];
        }
    }
    const int64_t first[2] = { (int64_t)RefFloor(least[0] - 0.0625), (int64_t)RefFloor(least[1] - 0.0625) };
    const int64_t last[2] = { (int64_t)RefFloor(most[0] + 0.0625), (int64_t)RefFloor(most[1] + 0.0625) };
    if (last[0] - first[0] >= 16 || last[1] - first[1] >= 16) {
        return;
    }
    for (uint32_t k = 0; k < 3u; ++k) {
        low[k] = 255.0;
        high[k] = 0.0;
    }
    // An ASTC texel, which a machine may keep in a format of its own (WIMSY_ASTC_MARGIN).
    const double margin = t->screen == WIMSY_SCREEN_LOAD ? (double)WIMSY_ASTC_MARGIN : 0.0;
    for (int64_t ty = first[1]; ty <= last[1]; ++ty) {
        for (int64_t tx = first[0]; tx <= last[0]; ++tx) {
            ScreenTexel(scene, t, tx, ty, texel);
            for (uint32_t k = 0; k < 3u; ++k) {
                const double value = (double)texel[k];
                low[k] = value - margin < low[k] ? (value - margin < 0.0 ? 0.0 : value - margin) : low[k];
                high[k] = value + margin > high[k] ? (value + margin > 255.0 ? 255.0 : value + margin)
                                                   : high[k];
            }
        }
    }
}

/// The colour triangle @p t has at (@p x, @p y), nought to 255 a channel: its range, since a
/// point too far outside a model's triangle to weigh its corners may get any shade of its colour,
/// and a texture's level of detail is a machine's to pick within bounds.
static void Shade(const Scene *scene, const Triangle *t, double x, double y, double low[3],
                  double high[3]) {
    if (t->material == WIMSY_MATERIAL_FLOOR || t->material == WIMSY_MATERIAL_LANE) {
        ShadeTexture(scene, t, x, y, low, high);
        return;
    }
    if (t->material == WIMSY_MATERIAL_SCREEN) {
        ShadeScreen(scene, t, x, y, low, high);
        return;
    }
    double dark = 1.0, lit = 1.0;
    if (scene->machine.lit && t->material == WIMSY_MATERIAL_MODEL) {
        const double shade = (double)scene->light.shade[0];
        const double more = (double)scene->light.shade[1];
        double weight[3];
        double sum = 0.0;
        for (uint32_t i = 0; i < 3u; ++i) {
            weight[i] = (t->a[i] * x + t->b[i] * y + t->c[i]) * t->over_w[i];
            sum += weight[i];
        }
        double normal[3] = { 0.0, 0.0, 0.0 };
        for (uint32_t i = 0; i < 3u; ++i) {
            for (uint32_t k = 0; k < 3u; ++k) {
                normal[k] += weight[i] * t->normal[i][k];
            }
        }
        const double length =
            sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        dark = shade;
        lit = shade + more;
        if (sum > 0.0 && length > 1e-9 * sum) {
            const double facing = (normal[0] * (double)scene->light.light[0] +
                                   normal[1] * (double)scene->light.light[1] +
                                   normal[2] * (double)scene->light.light[2]) /
                                  length;
            dark = lit = shade + more * (facing > 0.0 ? facing : 0.0);
        }
    }
    for (uint32_t k = 0; k < 3u; ++k) {
        const double least = t->colour[k] * dark * 255.0;
        const double most = t->colour[k] * lit * 255.0;
        low[k] = least < 0.0 ? 0.0 : least > 255.0 ? 255.0 : least;
        high[k] = most < 0.0 ? 0.0 : most > 255.0 ? 255.0 : most;
    }
}

/// Widens a sample's range to take in @p least to @p most, in codes.
static void WidenCodes(Sample *sample, const uint8_t least[3], const uint8_t most[3]) {
    for (uint32_t k = 0; k < 3u; ++k) {
        if (!sample->any || least[k] < sample->low[k]) {
            sample->low[k] = least[k];
        }
        if (!sample->any || most[k] > sample->high[k]) {
            sample->high[k] = most[k];
        }
    }
    sample->any = true;
}

/// Widens a sample's range to take in @p low to @p high, the codes below and above them.
static void Widen(Sample *sample, const double low[3], const double high[3]) {
    uint8_t least[3], most[3];
    for (uint32_t k = 0; k < 3u; ++k) {
        least[k] = RefFloorCode(low[k]);
        most[k] = RefCeilCode(high[k]);
    }
    WidenCodes(sample, least, most);
}

/// The pixels of the tile at (@p x0, @p y0) a triangle's rectangle reaches.
typedef struct {
    uint32_t left, right, top, bottom;
} Span;

static bool SpanOf(const Triangle *t, double x0, double y0, Span *out) {
    const double left = RefFloor(t->left - x0), top = RefFloor(t->top - y0);
    const double right = RefFloor(t->right - x0), bottom = RefFloor(t->bottom - y0);
    if (right < 0.0 || bottom < 0.0 || left >= (double)TILE || top >= (double)TILE) {
        return false;
    }
    out->left = left < 0.0 ? 0u : (uint32_t)left;
    out->top = top < 0.0 ? 0u : (uint32_t)top;
    out->right = right >= (double)TILE ? TILE - 1u : (uint32_t)right;
    out->bottom = bottom >= (double)TILE ? TILE - 1u : (uint32_t)bottom;
    return true;
}

/// Whether no sample of the pixel at (@p x, @p y), nor any place the margin moves one to, can be
/// inside @p t.
static bool PixelOutside(const Triangle *t, double x, double y) {
    return t->a[0] * (x + 0.5) + t->b[0] * (y + 0.5) + t->c[0] + t->pixel_reach[0] < 0.0 ||
           t->a[1] * (x + 0.5) + t->b[1] * (y + 0.5) + t->c[1] + t->pixel_reach[1] < 0.0 ||
           t->a[2] * (x + 0.5) + t->b[2] * (y + 0.5) + t->c[2] + t->pixel_reach[2] < 0.0;
}

/// For every triangle of every instance that reaches the tile, @p each.
/// The rectangle of the target three corners span, or the whole target when the near distance
/// cuts between them, or none (left past right) when all three are behind it.
static void SpanOfCorners(const Corner corner[3], double *left, double *right, double *top,
                          double *bottom) {
    const uint32_t behind = (Behind(&corner[0]) ? 1u : 0u) + (Behind(&corner[1]) ? 1u : 0u) +
                            (Behind(&corner[2]) ? 1u : 0u);
    if (behind == 3u) {
        *left = *top = 1.0;
        *right = *bottom = 0.0;
    } else if (behind != 0u) {
        *left = *top = 0.0;
        *right = (double)WIMSY_WIDTH;
        *bottom = (double)WIMSY_HEIGHT;
    } else {
        *left = Least(corner[0].x, corner[1].x, corner[2].x);
        *right = Most(corner[0].x, corner[1].x, corner[2].x);
        *top = Least(corner[0].y, corner[1].y, corner[2].y);
        *bottom = Most(corner[0].y, corner[1].y, corner[2].y);
    }
}

/// Where the world's place @p position lands on the target through @p view, into @p corner.
static void Project(const float view[16], const float position[3], Corner *corner) {
    double clip[4];
    for (uint32_t row = 0; row < 4u; ++row) {
        clip[row] = (double)view[12u + row];
        for (uint32_t k = 0; k < 3u; ++k) {
            clip[row] += (double)view[k * 4u + row] * (double)position[k];
        }
    }
    memset(corner, 0, sizeof(*corner));
    memcpy(corner->clip, clip, sizeof(clip));
    Divide(corner);
}

/// The three corners of blade @p index as the scene's frame sees them.
static void BladeCorners(const Scene *scene, uint32_t index, Corner corner[3]) {
    for (uint32_t k = 0; k < 3u; ++k) {
        float at[3];
        WimsyBladeCorner(&scene_blades[index], scene->wind, k, at);
        Project(scene->view, at, &corner[k]);
    }
}

typedef void (*EachTriangle)(const Scene *scene, const Triangle *t, uint32_t x0, uint32_t y0);

/// The corner @p part of the way from @p a to @p b in clip space, where everything a vertex
/// carries runs straight.
static void Between(const Corner *a, const Corner *b, double part, Corner *out) {
    for (uint32_t k = 0; k < 4u; ++k) {
        out->clip[k] = a->clip[k] + (b->clip[k] - a->clip[k]) * part;
    }
    for (uint32_t k = 0; k < 3u; ++k) {
        out->normal[k] = a->normal[k] + (b->normal[k] - a->normal[k]) * part;
    }
    out->u = a->u + (b->u - a->u) * part;
    out->v = a->v + (b->v - a->v) * part;
    Divide(out);
}

/// One triangle of the scene to a pass over the tile at (@p x0, @p y0): whole, or what the near
/// distance leaves of it, one triangle or two, or nothing. @p draw is a world draw's, for a
/// screen's texture, or NULL.
static void Emit(const Scene *scene, const Corner *const v[3], const double colour[3],
                 WimsyMaterial material, uint32_t surface, const WimsyWorldDraw *draw, uint32_t x0,
                 uint32_t y0, EachTriangle each) {
    Triangle *const triangle = &workers[scene->worker].triangle;
    // A triangle the near distance does not cut is its own three corners, which its piece reads
    // where they are rather than from copies.
    if (!Behind(v[0]) && !Behind(v[1]) && !Behind(v[2])) {
        if (SetUp(scene, v, colour, material, (double)x0, (double)y0, triangle)) {
            triangle->surface = surface;
            triangle->screen = draw != NULL ? draw->screen : WIMSY_SCREEN_COMPUTE;
            triangle->index = draw != NULL ? draw->index : 0u;
            triangle->mip = draw != NULL ? draw->mip : 0u;
            each(scene, triangle, x0, y0);
        }
        return;
    }
    Corner kept[4];
    uint32_t count = 0;
    for (uint32_t k = 0; k < 3u; ++k) {
        const Corner *const a = v[k];
        const Corner *const b = v[(k + 1u) % 3u];
        if (!Behind(a)) {
            kept[count++] = *a;
        }
        if (Behind(a) != Behind(b)) {
            Between(a, b, a->clip[2] / (a->clip[2] - b->clip[2]), &kept[count++]);
        }
    }
    for (uint32_t i = 1; i + 1u < count; ++i) {
        const Corner *const piece[3] = { &kept[0], &kept[i], &kept[i + 1u] };
        if (!SetUp(scene, piece, colour, material, (double)x0, (double)y0, triangle)) {
            continue;
        }
        triangle->surface = surface;
        triangle->screen = draw != NULL ? draw->screen : WIMSY_SCREEN_COMPUTE;
        triangle->index = draw != NULL ? draw->index : 0u;
        triangle->mip = draw != NULL ? draw->mip : 0u;
        each(scene, triangle, x0, y0);
    }
}

static void OverTile(Scene *scene, uint32_t x0, uint32_t y0, EachTriangle each) {
    Worker *const worker = &workers[scene->worker];
    const Corner *const corners = worker->corners;
    for (uint32_t i = 0; i < scene->instances; ++i) {
        if (scene->span[i][1] + 1.0 < (double)x0 || scene->span[i][0] - 1.0 > (double)(x0 + TILE) ||
            scene->span[i][3] + 1.0 < (double)y0 || scene->span[i][2] - 1.0 > (double)(y0 + TILE)) {
            continue;
        }
        if (scene->held != i) {
            HoldInstance(scene, i);
        }
        const float *const tint = scene_instance[i].tint;
        const uint8_t (*const drawing)[3] = WIMSY_MESH_PALETTE[WimsyInstanceVariant(scene->level, i)];
        for (uint32_t t = 0; t + 2u < WIMSY_MESH_INDICES; t += 3u) {
            const Corner *const v[3] = { &corners[WIMSY_MESH_INDEX[t]],
                                         &corners[WIMSY_MESH_INDEX[t + 1u]],
                                         &corners[WIMSY_MESH_INDEX[t + 2u]] };
            const uint8_t *const palette = drawing[WIMSY_MESH_VERTEX[WIMSY_MESH_INDEX[t]].colour];
            // The byte as the vertex buffer's normalised attribute gives it, times the tint.
            const double colour[3] = { (double)((float)palette[0] / 255.0f) * (double)tint[0],
                                       (double)((float)palette[1] / 255.0f) * (double)tint[1],
                                       (double)((float)palette[2] / 255.0f) * (double)tint[2] };
            Emit(scene, v, colour, WIMSY_MATERIAL_MODEL, i, NULL, x0, y0, each);
        }
    }
    for (uint32_t d = 0; d < scene->draws; ++d) {
        const WimsyWorldDraw *const draw = &world_draws[d];
        if (d < 30u && (scene->machine.left_out >> d & 1u) != 0u) {
            continue;
        }
        for (uint32_t t = draw->first; t + 2u < draw->first + draw->count; t += 3u) {
            const Corner *const v[3] = { &world_corners[t], &world_corners[t + 1u],
                                         &world_corners[t + 2u] };
            const double colour[3] = { (double)world_vertices[t].r, (double)world_vertices[t].g,
                                       (double)world_vertices[t].b };
            Emit(scene, v, colour, draw->material, SURFACE_WORLD, draw, x0, y0, each);
        }
    }
    // The grass, as its instanced draw leaves it: a triangle a blade, its instance's colour.
    if ((scene->machine.left_out & WIMSY_LEAVES_OUT_GRASS) != 0u) {
        return;
    }
    const uint32_t across = x0 / TILE, down = y0 / TILE;
    if (worker->blade_row_scene != scene->made || worker->blade_row_down != down) {
        worker->blade_row_count = 0;
        for (uint32_t b = 0; b < scene->blades; ++b) {
            if (down >= blade_tiles[b][1] && down <= blade_tiles[b][3]) {
                worker->blade_row[worker->blade_row_count++] = b;
            }
        }
        worker->blade_row_scene = scene->made;
        worker->blade_row_down = down;
    }
    for (uint32_t on = 0; on < worker->blade_row_count; ++on) {
        const uint32_t b = worker->blade_row[on];
        const uint8_t *const tiles = blade_tiles[b];
        if (across < tiles[0] || across > tiles[2]) {
            continue;
        }
        Corner corner[3];
        BladeCorners(scene, b, corner);
        const Corner *const v[3] = { &corner[0], &corner[1], &corner[2] };
        const uint8_t *const bytes = scene_blades[b].colour;
        const double colour[3] = { (double)((float)bytes[0] / 255.0f),
                                   (double)((float)bytes[1] / 255.0f),
                                   (double)((float)bytes[2] / 255.0f) };
        Emit(scene, v, colour, WIMSY_MATERIAL_FLAT, SURFACE_BLADE + b, NULL, x0, y0, each);
    }
}

/// Ends the surface a sample has in hand: one with a fragment at every place covers the sample,
/// and nothing farther than its farthest of the five shows through.
static void SurfaceDone(Sample *sample) {
    float farthest = 0.0f;
    for (uint32_t place = 0; place < PLACES; ++place) {
        farthest = sample->nearest[place] > farthest ? sample->nearest[place] : farthest;
        sample->nearest[place] = FLT_MAX;
    }
    if (farthest < sample->cover) {
        sample->cover = farthest;
    }
    sample->surface = SURFACE_NONE;
}

/// The first pass: the nearest fragment at each place of each sample, from the triangles that
/// face the eye.
static void PassNearest(const Scene *scene, const Triangle *t, uint32_t x0, uint32_t y0) {
    Span span;
    if (!t->front || !SpanOf(t, (double)x0, (double)y0, &span)) {
        return;
    }
    Sample *const samples = workers[scene->worker].samples;
    // The pixel's place as doubles, counted rather than converted from its integer at each pixel,
    // which the PPU does through memory: the same whole numbers.
    for (uint32_t py = span.top; py <= span.bottom; ++py) {
        const double fy = (double)(y0 + py);
        double fx = (double)(x0 + span.left);
        for (uint32_t px = span.left; px <= span.right; ++px, fx += 1.0) {
            if (PixelOutside(t, fx, fy)) {
                continue;
            }
            for (uint32_t s = 0; s < scene->sample_count; ++s) {
                double sx, sy;
                SamplePlace(scene, x0 + px, y0 + py, s, &sx, &sy);
                Sample *const sample = &samples[(py * TILE + px) * SAMPLES_MAX + s];
                if (sample->surface != t->surface) {
                    SurfaceDone(sample);
                    sample->surface = t->surface;
                }
                for (uint32_t place = 0; place < PLACES; ++place) {
                    const double x = fx + sx + PLACE[place][0] * WIMSY_EDGE_MARGIN;
                    const double y = fy + sy + PLACE[place][1] * WIMSY_EDGE_MARGIN;
                    if (t->a[0] * x + t->b[0] * y + t->c[0] < 0.0 ||
                        t->a[1] * x + t->b[1] * y + t->c[1] < 0.0 ||
                        t->a[2] * x + t->b[2] * y + t->c[2] < 0.0) {
                        continue;
                    }
                    const float depth = (float)(t->depth_x * x + t->depth_y * y + t->depth_0);
                    if (depth < sample->nearest[place]) {
                        sample->nearest[place] = depth;
                    }
                    if (depth < sample->least) {
                        sample->least = depth;
                    }
                }
            }
        }
    }
}

/// The second pass: every triangle that comes within the margin of a sample and is not surely
/// behind what covers it adds its colour there to the sample's range.
static void PassRange(const Scene *scene, const Triangle *t, uint32_t x0, uint32_t y0) {
    Span span;
    if (!t->maybe || !SpanOf(t, (double)x0, (double)y0, &span)) {
        return;
    }
    Sample *const samples = workers[scene->worker].samples;
    // The pixel's place as doubles, counted rather than converted from its integer at each pixel,
    // which the PPU does through memory: the same whole numbers.
    for (uint32_t py = span.top; py <= span.bottom; ++py) {
        const double fy = (double)(y0 + py);
        double fx = (double)(x0 + span.left);
        for (uint32_t px = span.left; px <= span.right; ++px, fx += 1.0) {
            if (PixelOutside(t, fx, fy)) {
                continue;
            }
            bool centre_shaded = false;
            double centre_low[3], centre_high[3];
            for (uint32_t s = 0; s < scene->sample_count; ++s) {
                double sx, sy;
                SamplePlace(scene, x0 + px, y0 + py, s, &sx, &sy);
                const double x = fx + sx;
                const double y = fy + sy;
                if (x < t->left || x > t->right || y < t->top || y > t->bottom ||
                    t->a[0] * x + t->b[0] * y + t->c[0] + t->reach[0] < 0.0 ||
                    t->a[1] * x + t->b[1] * y + t->c[1] + t->reach[1] < 0.0 ||
                    t->a[2] * x + t->b[2] * y + t->c[2] + t->reach[2] < 0.0) {
                    continue;
                }
                Sample *const sample = &samples[(py * TILE + px) * SAMPLES_MAX + s];
                const double depth = t->depth_x * x + t->depth_y * y + t->depth_0;
                if (scene->machine.depth && sample->cover < FLT_MAX &&
                    depth - t->depth_reach > (double)sample->cover + WIMSY_DEPTH_MARGIN) {
                    continue;
                }
                // A machine shades a pixel once, at its centre or wherever in the pixel it
                // likes when it multisamples: the range runs from one to the other.
                if (!centre_shaded) {
                    Shade(scene, t, fx + 0.5, fy + 0.5, centre_low,
                          centre_high);
                    centre_shaded = true;
                }
                double low[3], high[3];
                Shade(scene, t, x, y, low, high);
                for (uint32_t k = 0; k < 3u; ++k) {
                    low[k] = low[k] < centre_low[k] ? low[k] : centre_low[k];
                    high[k] = high[k] > centre_high[k] ? high[k] : centre_high[k];
                }
                Widen(sample, low, high);
            }
        }
    }
}

/// The ideal machine's pass: each sample takes the nearest fragment's colour at the pixel's
/// centre, or the last one's when the machine has no depth test.
static void PassDraw(const Scene *scene, const Triangle *t, uint32_t x0, uint32_t y0) {
    Span span;
    if (!t->drawn || !SpanOf(t, (double)x0, (double)y0, &span)) {
        return;
    }
    Drawn *const drawn = workers[scene->worker].drawn;
    // The pixel's place as doubles, counted rather than converted from its integer at each pixel,
    // which the PPU does through memory: the same whole numbers.
    for (uint32_t py = span.top; py <= span.bottom; ++py) {
        const double fy = (double)(y0 + py);
        double fx = (double)(x0 + span.left);
        for (uint32_t px = span.left; px <= span.right; ++px, fx += 1.0) {
            if (PixelOutside(t, fx, fy)) {
                continue;
            }
            bool shaded = false;
            uint8_t colour[3] = { 0, 0, 0 };
            for (uint32_t s = 0; s < scene->sample_count; ++s) {
                double sx, sy;
                SamplePlace(scene, x0 + px, y0 + py, s, &sx, &sy);
                const double x = fx + sx;
                const double y = fy + sy;
                if (t->a[0] * x + t->b[0] * y + t->c[0] < 0.0 ||
                    t->a[1] * x + t->b[1] * y + t->c[1] < 0.0 ||
                    t->a[2] * x + t->b[2] * y + t->c[2] < 0.0) {
                    continue;
                }
                Drawn *const at = &drawn[(py * TILE + px) * SAMPLES_MAX + s];
                float depth = (float)(t->depth_x * x + t->depth_y * y + t->depth_0);
                if (scene->machine.depth_bits != 0u) {
                    // A buffer of that many bits keeps the step under the depth.
                    const double steps = (double)((1u << scene->machine.depth_bits) - 1u);
                    depth = (float)(RefFloor((double)depth * steps) / steps);
                }
                if (scene->machine.depth && depth >= at->depth) {
                    continue;
                }
                if (!shaded) {
                    double low[3], high[3];
                    Shade(scene, t, fx + 0.5, fy + 0.5, low, high);
                    for (uint32_t k = 0; k < 3u; ++k) {
                        colour[k] = (uint8_t)RefFloor((low[k] + high[k]) * 0.5 + 0.5);
                    }
                    shaded = true;
                }
                at->depth = depth;
                memcpy(at->colour, colour, 3u);
            }
        }
    }
}

/// Sets @p scene to frame @p frame of @p frames at @p level as @p machine draws it.
static void SceneOf(Scene *scene, uint32_t level, uint32_t frame, uint32_t frames,
                    const WimsyMachine *machine) {
    memset(scene, 0, sizeof(*scene));
    scene->level = level;
    scene->machine = *machine;
    scene->sample_count = machine->samples == 4u ? 4u : 1u;
    scene->sample_shift = scene->sample_count == 4u ? 2u : 0u;
    scene->held = UINT32_MAX;
    scene->nudge = (double)machine->nudge / 128.0;
    SamplePlaces(scene);
    // Written here, before the frame's work is shared out: a texel lookup on one thread must not
    // find them half written by another.
    if (!plaque_lines_made) {
        MakePlaqueLines();
    }
    const uint32_t shown = frame >= machine->frames_late ? frame - machine->frames_late : 0u;
    scene->shown = shown;
    if (level == 0u) {
        if (!sprite_made) {
            WimsySpriteTexels(sprite_texels);
            sprite_made = true;
        }
        GameWorldStart(&sprite_world);
        for (uint32_t k = 0; k < shown; ++k) {
            GameWorldStep(&sprite_world);
        }
        WimsySpritesOf(&sprite_world, frame_sprites);
        return;
    }
    scene->instances = WimsyInstancesOf(level, shown, frames, scene_instance);
    for (uint32_t i = 0; i < scene->instances; ++i) {
        HoldInstance(scene, i);
        scene->span[i][0] = scene->left;
        scene->span[i][1] = scene->right;
        scene->span[i][2] = scene->top;
        scene->span[i][3] = scene->bottom;
    }
    WimsyLightOf(level, &scene->light);
    scene->draws = WimsyWorldOf(level, world_vertices, &scene->world_count, world_draws);
    WimsyViewOf(level, shown, frames, scene->view);
    for (uint32_t i = 0; i < scene->world_count; ++i) {
        // The floats the vertex buffer holds, through the matrix the uniform buffer holds.
        const WimsyWorldVertex *const vertex = &world_vertices[i];
        const float position[3] = { vertex->x, vertex->y, vertex->z };
        Corner *const corner = &world_corners[i];
        Project(scene->view, position, corner);
        corner->u = (double)vertex->u;
        corner->v = (double)vertex->v;
    }
    scene->puffs = machine->smoke
                       ? WimsyPuffsOf(WimsyPuffCount(WimsySmokeOf(level)), shown, scene_puffs)
                       : 0u;
    float scale[2];
    WimsyPuffScale(scale);
    for (uint32_t i = 0; i < scene->puffs; ++i) {
        const WimsyPuff *const puff = &scene_puffs[i];
        const float middle[3] = { puff->x, puff->y, puff->z };
        Project(scene->view, middle, &puff_middle[i]);
        // Its four corners share the middle's depth, so the near or the far distance takes the
        // whole puff or none of it.
        const bool seen = puff_middle[i].over_w > 0.0 && puff_middle[i].z > 0.0 &&
                          puff_middle[i].z < 1.0;
        puff_reach[i][0] = seen ? (double)(puff->size * scale[0]) * puff_middle[i].over_w * 0.5 *
                                      (double)WIMSY_WIDTH
                                : 0.0;
        puff_reach[i][1] = seen ? (double)(puff->size * scale[1]) * puff_middle[i].over_w * 0.5 *
                                      (double)WIMSY_HEIGHT
                                : 0.0;
    }
    scene->blades = WimsyBladesOf(0u, WimsyBladeCount(WimsyGrassOf(level)), scene_blades);
    scene->made = ++scenes_made;
    scene->wind = WimsyWindOf(machine->wind ? shown : 0u);
    for (uint32_t b = 0; b < scene->blades; ++b) {
        // The tiles a blade's corners span, a pixel to spare each way; first past last for a
        // blade off the target.
        Corner corner[3];
        BladeCorners(scene, b, corner);
        double left, right, top, bottom;
        SpanOfCorners(corner, &left, &right, &top, &bottom);
        const bool none = left > right;
        left -= 1.0;
        right += 1.0;
        top -= 1.0;
        bottom += 1.0;
        uint8_t *const tiles = blade_tiles[b];
        if (none || right < 0.0 || left >= (double)WIMSY_WIDTH || bottom < 0.0 ||
            top >= (double)WIMSY_HEIGHT) {
            tiles[0] = tiles[1] = 1u;
            tiles[2] = tiles[3] = 0u;
            continue;
        }
        tiles[0] = (uint8_t)((left < 0.0 ? 0.0 : left) / (double)TILE);
        tiles[1] = (uint8_t)((top < 0.0 ? 0.0 : top) / (double)TILE);
        tiles[2] = (uint8_t)((right >= (double)WIMSY_WIDTH ? (double)(WIMSY_WIDTH - 1u) : right) /
                             (double)TILE);
        tiles[3] = (uint8_t)((bottom >= (double)WIMSY_HEIGHT ? (double)(WIMSY_HEIGHT - 1u) : bottom) /
                             (double)TILE);
    }
}

/// The range each pixel of the tile at (@p x0, @p y0) may hold, into tile_low and tile_high.
/// How much of what is behind it a puff hides at (@p x, @p y) of the target, of 1 at its
/// middle: the fall the fragment program works out from where the pixel is in the square.
static double PuffFall(uint32_t index, double x, double y) {
    const double u = (x - puff_middle[index].x) / puff_reach[index][0];
    const double v = (y - puff_middle[index].y) / puff_reach[index][1];
    const double fall = 1.0 - u * u - v * v;
    return fall > 0.0 ? fall : 0.0;
}

/// The smoke over the tile at (@p x0, @p y0), puff by puff in the order they are drawn, each
/// blended over what the samples hold. A machine's frame: its one colour a sample, where the
/// sample is inside the square and the puff nearer than what was drawn. The judge's: the range
/// a sample may hold after it, from how thick the puff may be anywhere in the pixel (a machine
/// shades a pixel once, at its middle or wherever in it), from whether it is surely nearer or
/// surely farther than what shows there, and a code either way for the blend's rounding.
static void SmokeOver(const Scene *scene, uint32_t x0, uint32_t y0) {
    Sample *const samples = workers[scene->worker].samples;
    Drawn *const drawn = workers[scene->worker].drawn;
    for (uint32_t i = 0; i < scene->puffs; ++i) {
        const double reach_x = puff_reach[i][0], reach_y = puff_reach[i][1];
        const double middle_x = puff_middle[i].x, middle_y = puff_middle[i].y;
        const uint8_t *const bytes = scene_puffs[i].colour;
        if (reach_x <= 0.0 || bytes[3] == 0u || middle_x + reach_x + 1.0 < (double)x0 ||
            middle_x - reach_x - 1.0 > (double)(x0 + TILE) ||
            middle_y + reach_y + 1.0 < (double)y0 ||
            middle_y - reach_y - 1.0 > (double)(y0 + TILE)) {
            continue;
        }
        const double depth = puff_middle[i].z;
        const double thick = (double)((float)bytes[3] / 255.0f);
        const double colour[3] = { (double)bytes[0], (double)bytes[1], (double)bytes[2] };
        for (uint32_t py = 0; py < TILE; ++py) {
            const double top = (double)(y0 + py);
            if (top + 1.0 < middle_y - reach_y - 1.0 || top > middle_y + reach_y + 1.0) {
                continue;
            }
            double left = (double)x0 - 1.0;
            for (uint32_t px = 0; px < TILE; ++px) {
                left += 1.0;
                if (left + 1.0 < middle_x - reach_x - 1.0 || left > middle_x + reach_x + 1.0) {
                    continue;
                }
                if (!scene->judging) {
                    const double alpha = thick * PuffFall(i, left + 0.5, top + 0.5);
                    for (uint32_t s = 0; s < scene->sample_count; ++s) {
                        double sx, sy;
                        SamplePlace(scene, x0 + px, y0 + py, s, &sx, &sy);
                        Drawn *const at = &drawn[(py * TILE + px) * SAMPLES_MAX + s];
                        if (fabs(left + sx - middle_x) > reach_x ||
                            fabs(top + sy - middle_y) > reach_y ||
                            (scene->machine.smoke_depth && depth >= (double)at->depth)) {
                            continue;
                        }
                        for (uint32_t k = 0; k < 3u; ++k) {
                            const double mixed =
                                colour[k] * alpha + (double)at->colour[k] * (1.0 - alpha);
                            at->colour[k] = (uint8_t)(mixed + 0.5);
                        }
                    }
                    continue;
                }
                // The thinnest and the thickest the puff is anywhere in the pixel: at the
                // corner farthest from its middle and at the place nearest it.
                const double near_x = middle_x < left ? left : middle_x > left + 1.0 ? left + 1.0 : middle_x;
                const double near_y = middle_y < top ? top : middle_y > top + 1.0 ? top + 1.0 : middle_y;
                const double far_x = middle_x < left + 0.5 ? left + 1.0 : left;
                const double far_y = middle_y < top + 0.5 ? top + 1.0 : top;
                // A 512th either way for what a machine's own arithmetic makes of the place.
                const double thickest = thick * PuffFall(i, near_x, near_y);
                const double thinnest = thick * PuffFall(i, far_x, far_y) - 1.0 / 512.0;
                if (thickest <= 0.0) {
                    continue;
                }
                const double most = thickest + 1.0 / 512.0 > 1.0 ? 1.0 : thickest + 1.0 / 512.0;
                const double least = thinnest < 0.0 ? 0.0 : thinnest;
                for (uint32_t s = 0; s < scene->sample_count; ++s) {
                    double sx, sy;
                    SamplePlace(scene, x0 + px, y0 + py, s, &sx, &sy);
                    Sample *const sample = &samples[(py * TILE + px) * SAMPLES_MAX + s];
                    // Inside the square at every place the sample may be, or at some, or at none.
                    uint32_t inside = 0;
                    const float nearest = sample->least;
                    for (uint32_t place = 0; place < PLACES; ++place) {
                        const double x = left + sx + PLACE[place][0] * WIMSY_EDGE_MARGIN;
                        const double y = top + sy + PLACE[place][1] * WIMSY_EDGE_MARGIN;
                        inside += fabs(x - middle_x) <= reach_x && fabs(y - middle_y) <= reach_y ? 1u : 0u;
                    }
                    // Surely behind what covers the sample: nothing of it shows.
                    if (inside == 0u ||
                        (sample->cover != FLT_MAX && depth > (double)sample->cover + WIMSY_DEPTH_MARGIN)) {
                        continue;
                    }
                    const bool surely = inside == PLACES && depth < (double)nearest - WIMSY_DEPTH_MARGIN;
                    for (uint32_t k = 0; k < 3u; ++k) {
                        // A blend is even in what is behind and in how thick: its least and
                        // most are at the ends of both.
                        const double ends[4] = {
                            colour[k] * least + (double)sample->low[k] * (1.0 - least),
                            colour[k] * least + (double)sample->high[k] * (1.0 - least),
                            colour[k] * most + (double)sample->low[k] * (1.0 - most),
                            colour[k] * most + (double)sample->high[k] * (1.0 - most),
                        };
                        double low = ends[0], high = ends[0];
                        for (uint32_t e = 1; e < 4u; ++e) {
                            low = ends[e] < low ? ends[e] : low;
                            high = ends[e] > high ? ends[e] : high;
                        }
                        low = RefFloor(low) - 1.0;
                        high = RefCeil(high) + 1.0;
                        if (!surely) {
                            low = (double)sample->low[k] < low ? (double)sample->low[k] : low;
                            high = (double)sample->high[k] > high ? (double)sample->high[k] : high;
                        }
                        sample->low[k] = (uint8_t)(low < 0.0 ? 0.0 : low);
                        sample->high[k] = (uint8_t)(high > 255.0 ? 255.0 : high);
                    }
                }
            }
        }
    }
}

static void TileRanges(Scene *scene, uint32_t x0, uint32_t y0) {
    Worker *const worker = &workers[scene->worker];
    Sample *const samples = worker->samples;
    uint8_t (*const tile_low)[4] = worker->tile_low;
    uint8_t (*const tile_high)[4] = worker->tile_high;
    if (scene->level == 0u) {
        SpritesInto(frame_sprites, WIMSY_SPRITES, sprite_texels, (int32_t)x0, (int32_t)y0, TILE,
                    TILE, &tile_low[0][0], TILE);
        memcpy(tile_high, tile_low, sizeof(worker->tile_high));
        return;
    }
    // The samples a pixel has: past sample_count, nothing reads one.
    for (uint32_t p = 0; p < TILE * TILE; ++p) {
        for (uint32_t s = 0; s < scene->sample_count; ++s) {
            Sample *const sample = &samples[p * SAMPLES_MAX + s];
            for (uint32_t place = 0; place < PLACES; ++place) {
                sample->nearest[place] = FLT_MAX;
            }
            sample->surface = SURFACE_NONE;
            sample->cover = FLT_MAX;
            sample->least = FLT_MAX;
            sample->any = false;
        }
    }
    OverTile(scene, x0, y0, PassNearest);
    for (uint32_t p = 0; p < TILE * TILE; ++p) {
        for (uint32_t s = 0; s < scene->sample_count; ++s) {
            Sample *const sample = &samples[p * SAMPLES_MAX + s];
            // One no triangle reached holds no fragment: its surface's end changes nothing
            if (sample->surface != SURFACE_NONE) {
                SurfaceDone(sample);
            }
            if (sample->cover == FLT_MAX) {
                // The clear colour's codes are whole: their floor and ceiling are themselves.
                WidenCodes(sample, WIMSY_CLEAR, WIMSY_CLEAR);
            }
        }
    }
    OverTile(scene, x0, y0, PassRange);
    SmokeOver(scene, x0, y0);
    for (uint32_t p = 0; p < TILE * TILE; ++p) {
        for (uint32_t k = 0; k < 3u; ++k) {
            uint32_t low = 0, high = 0;
            for (uint32_t s = 0; s < scene->sample_count; ++s) {
                low += samples[p * SAMPLES_MAX + s].low[k];
                high += samples[p * SAMPLES_MAX + s].high[k];
            }
            // The mean, down for the low end and up for the high one: a shift, sample_count being
            // one or four. ucas proves x / 4 and x >> 2 equal for every x: u32 by SAT, and
            // (x + 3) / 4 and (x + 3) >> 2 for every x: u32 in 0..1020 (four bytes) exhaustively.
            low >>= scene->sample_shift;
            high = (high + scene->sample_count - 1u) >> scene->sample_shift;
            tile_low[p][k] = (uint8_t)(low > WIMSY_CHANNEL_MARGIN ? low - WIMSY_CHANNEL_MARGIN : 0u);
            tile_high[p][k] =
                (uint8_t)(high + WIMSY_CHANNEL_MARGIN < 255u ? high + WIMSY_CHANNEL_MARGIN : 255u);
        }
        tile_low[p][3] = tile_high[p][3] = WIMSY_CLEAR[3];
    }
}

/// The scene as each part of a frame's work reads it (cores.h): @p scenes[0], made, copied for
/// every other part, each with its own worker, which holds no model yet. Returns the parts.
static uint32_t ShareScene(Scene scenes[CORES_MAX]) {
    const uint32_t parts = CoresCount();
    for (uint32_t part = 1; part < parts; ++part) {
        memcpy(&scenes[part], &scenes[0], sizeof(scenes[part]));
        scenes[part].worker = part;
        scenes[part].held = UINT32_MAX;
    }
    return parts;
}

/// A frame to draw, its rows of tiles dealt out to the parts of the work in turn: row r is part
/// r % parts', so no two parts write a pixel's row and each part's share is about as heavy.
typedef struct {
    Scene *scenes;
    uint32_t parts;
    uint32_t shift;
    uint8_t *pixels;
} RenderJob;

static void RenderPart(uint32_t part, void *context) {
    const RenderJob *const job = (const RenderJob *)context;
    Scene *const scene = &job->scenes[part];
    Worker *const worker = &workers[part];
    Drawn *const drawn = worker->drawn;
    uint8_t (*const tile_low)[4] = worker->tile_low;
    const uint32_t shift = job->shift;
    uint8_t *const pixels = job->pixels;
    for (uint32_t y0 = part * TILE; y0 < WIMSY_HEIGHT; y0 += job->parts * TILE) {
        for (uint32_t x0 = 0; x0 < WIMSY_WIDTH; x0 += TILE) {
            if (scene->level == 0u) {
                SpritesInto(frame_sprites, WIMSY_SPRITES, sprite_texels, (int32_t)x0, (int32_t)y0,
                            TILE, TILE, &tile_low[0][0], TILE);
            } else {
                for (uint32_t p = 0; p < TILE * TILE; ++p) {
                    for (uint32_t s = 0; s < scene->sample_count; ++s) {
                        Drawn *const at = &drawn[p * SAMPLES_MAX + s];
                        at->depth = FLT_MAX;
                        at->colour[0] = WIMSY_CLEAR[0];
                        at->colour[1] = WIMSY_CLEAR[1];
                        at->colour[2] = WIMSY_CLEAR[2];
                    }
                }
                OverTile(scene, x0, y0, PassDraw);
                SmokeOver(scene, x0, y0);
                for (uint32_t p = 0; p < TILE * TILE; ++p) {
                    for (uint32_t k = 0; k < 3u; ++k) {
                        uint32_t sum = 0;
                        for (uint32_t s = 0; s < scene->sample_count; ++s) {
                            sum += drawn[p * SAMPLES_MAX + s].colour[k];
                        }
                        // ucas: (x + 2) / 4 and (x + 2) >> 2 equal for every x: u32 in 0..1020.
                        tile_low[p][k] =
                            (uint8_t)((sum + scene->sample_count / 2u) >> scene->sample_shift);
                    }
                    tile_low[p][3] = WIMSY_CLEAR[3];
                }
            }
            for (uint32_t y = 0; y < TILE && y0 + y < WIMSY_HEIGHT; ++y) {
                for (uint32_t x = 0; x < TILE; ++x) {
                    if (x0 + x + shift < WIMSY_WIDTH) {
                        memcpy(pixels + ((size_t)(y0 + y) * WIMSY_WIDTH + x0 + x + shift) * 4u,
                               tile_low[y * TILE + x], 4u);
                    }
                }
            }
        }
    }
}

void WimsyRender(uint32_t level, uint32_t frame, uint32_t frames, const WimsyMachine *machine,
                 uint8_t *pixels) {
    static Scene scenes[CORES_MAX];
    SceneOf(&scenes[0], level, frame, frames, machine);
    // The picture lands `shift` pixels to the right: what is drawn at x shows at x + shift.
    const uint32_t shift = machine->shift < WIMSY_WIDTH ? machine->shift : WIMSY_WIDTH;
    for (uint32_t y = 0; y < WIMSY_HEIGHT; ++y) {
        for (uint32_t x = 0; x < shift; ++x) {
            memcpy(pixels + ((size_t)y * WIMSY_WIDTH + x) * 4u, WIMSY_CLEAR, 4u);
        }
    }
    RenderJob job = { scenes, ShareScene(scenes), shift, pixels };
    (void)CoresRun(job.parts, RenderPart, &job);
}

/// A frame to judge, its rows of tiles dealt out as a frame to draw's are, and what each part of
/// the work found in its rows.
typedef struct {
    Scene *scenes;
    uint32_t parts;
    const uint8_t *got;
    uint8_t *expected;
    uint8_t *verdicts;
    WimsyVerdict found[CORES_MAX];
} JudgeJob;

static void JudgePart(uint32_t part, void *context) {
    JudgeJob *const job = (JudgeJob *)context;
    Scene *const scene = &job->scenes[part];
    const Worker *const worker = &workers[part];
    WimsyVerdict *const out = &job->found[part];
    memset(out, 0, sizeof(*out));
    out->exact = true;
    for (uint32_t y0 = part * TILE; y0 < WIMSY_HEIGHT; y0 += job->parts * TILE) {
        for (uint32_t x0 = 0; x0 < WIMSY_WIDTH; x0 += TILE) {
            TileRanges(scene, x0, y0);
            for (uint32_t y = 0; y < TILE && y0 + y < WIMSY_HEIGHT; ++y) {
                for (uint32_t x = 0; x < TILE; ++x) {
                    const size_t at = (size_t)(y0 + y) * WIMSY_WIDTH + x0 + x;
                    const uint8_t *const pixel = job->got + at * 4u;
                    const uint8_t *const low = worker->tile_low[y * TILE + x];
                    const uint8_t *const high = worker->tile_high[y * TILE + x];
                    uint32_t outside = 0, widest = 0;
                    uint8_t nearest[4];
                    for (uint32_t k = 0; k < 4u; ++k) {
                        const uint32_t under = pixel[k] < low[k] ? (uint32_t)(low[k] - pixel[k]) : 0u;
                        const uint32_t over = pixel[k] > high[k] ? (uint32_t)(pixel[k] - high[k]) : 0u;
                        outside = under + over > outside ? under + over : outside;
                        widest = (uint32_t)(high[k] - low[k]) > widest ? (uint32_t)(high[k] - low[k])
                                                                       : widest;
                        nearest[k] = pixel[k] < low[k] ? low[k] : pixel[k] > high[k] ? high[k] : pixel[k];
                    }
                    out->exact = out->exact && widest == 0u;
                    uint8_t verdict = WIMSY_PIXEL_HELD;
                    if (outside > 0u) {
                        verdict = WIMSY_PIXEL_WRONG;
                        if (out->wrong++ == 0u) {
                            out->wrong_x = x0 + x;
                            out->wrong_y = y0 + y;
                            memcpy(out->wrong_got, pixel, 4u);
                            memcpy(out->wrong_low, low, 4u);
                            memcpy(out->wrong_high, high, 4u);
                        }
                        out->farthest = outside > out->farthest ? outside : out->farthest;
                    } else if (widest > WIMSY_HELD_WIDTH) {
                        verdict = WIMSY_PIXEL_EDGE;
                        ++out->edge;
                    } else {
                        ++out->held;
                    }
                    if (job->expected != NULL) {
                        memcpy(job->expected + at * 4u, nearest, 4u);
                    }
                    if (job->verdicts != NULL) {
                        job->verdicts[at] = verdict;
                    }
                }
            }
        }
    }
}

void WimsyJudge(uint32_t level, uint32_t frame, uint32_t frames, const uint8_t *got,
                uint8_t *expected, uint8_t *verdicts, WimsyVerdict *out) {
    static Scene scenes[CORES_MAX];
    static JudgeJob job;
    const WimsyMachine right = WimsyMachineRight(level);
    SceneOf(&scenes[0], level, frame, frames, &right);
    scenes[0].judging = true;
    job.scenes = scenes;
    job.parts = ShareScene(scenes);
    job.got = got;
    job.expected = expected;
    job.verdicts = verdicts;
    (void)CoresRun(job.parts, JudgePart, &job);
    // The parts' findings as one thread's going down the frame: the counts added, and the first
    // wrong pixel the one in the highest row of tiles, which only one part has.
    *out = job.found[0];
    for (uint32_t part = 1; part < job.parts; ++part) {
        const WimsyVerdict *const found = &job.found[part];
        const bool first = found->wrong != 0u &&
                           (out->wrong == 0u || found->wrong_y / TILE < out->wrong_y / TILE);
        const WimsyVerdict before = *out;
        if (first) {
            *out = *found;
        }
        out->exact = before.exact && found->exact;
        out->wrong = before.wrong + found->wrong;
        out->edge = before.edge + found->edge;
        out->held = before.held + found->held;
        out->farthest = before.farthest > found->farthest ? before.farthest : found->farthest;
    }
}

bool WimsyVerdictPasses(const WimsyVerdict *verdict) {
    return verdict->wrong == 0u;
}

size_t WimsyDescribeVerdict(char *out, size_t out_size, const WimsyVerdict *verdict) {
    if (out == NULL || out_size == 0u) {
        return 0;
    }
    int wrote;
    if (verdict->wrong == 0u && verdict->exact) {
        wrote = snprintf(out, out_size, "every one of %u pixels is the reference's",
                         (unsigned)verdict->held);
    } else if (verdict->wrong == 0u) {
        wrote = snprintf(out, out_size,
                         "%u pixels held to a colour, %u to a wider range, on an edge or "
                         "between levels of detail",
                         (unsigned)verdict->held, (unsigned)verdict->edge);
    } else {
        wrote = snprintf(out, out_size,
                         "%u of %u pixels outside their range, by %u at most; the one at "
                         "(%u,%u) is %02x %02x %02x %02x, held to %02x %02x %02x %02x up to "
                         "%02x %02x %02x %02x",
                         (unsigned)verdict->wrong,
                         (unsigned)(verdict->held + verdict->edge + verdict->wrong),
                         (unsigned)verdict->farthest, (unsigned)verdict->wrong_x,
                         (unsigned)verdict->wrong_y, verdict->wrong_got[0], verdict->wrong_got[1],
                         verdict->wrong_got[2], verdict->wrong_got[3], verdict->wrong_low[0],
                         verdict->wrong_low[1], verdict->wrong_low[2], verdict->wrong_low[3],
                         verdict->wrong_high[0], verdict->wrong_high[1], verdict->wrong_high[2],
                         verdict->wrong_high[3]);
    }
    return wrote < 0 ? 0u : (size_t)wrote < out_size ? (size_t)wrote : out_size - 1u;
}
