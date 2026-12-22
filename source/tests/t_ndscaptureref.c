// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ndscaptureref.h"
#include "../report.h"
#include "tests.h"

// The DS capture suite's judges against captures worked out by hand from GBATEK's "DS Video Capture
// and Main Memory Display Mode": the bank a right capture unit leaves passes, and what one with a
// rule wrong would leave is refused, each with the start of its sentence. The banks are filled here
// by loops of their own, not by the judge's.

static const char *const SUITE = "reference";

uint16_t g_nds_bank[NDSCAPTURE_BANK_DOTS];

static bool StartsWith(const char *text, const char *start) {
    return strncmp(text, start, strlen(start)) == 0;
}

static void Fill(void) {
    for (uint32_t i = 0; i < NDSCAPTURE_BANK_DOTS; ++i) {
        g_nds_bank[i] = NDSCAPTURE_FILL;
    }
}

/// Source A's upper-left @p width by @p height dots from halfword @p start, @p stride a line.
static void CopyA(uint32_t width, uint32_t height, uint32_t start, uint32_t stride) {
    Fill();
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            g_nds_bank[(start + y * stride + x) % NDSCAPTURE_BANK_DOTS] = NdsCaptureDotA(x, y);
        }
    }
}

static void CheckControl(void) {
    // Bits by GBATEK's table: EVA 5, EVB 11, bank D, write offset 3, size 256x192, source A the 3D
    // screen, read offset 2, blended, enabled
    const NdsCaptureSetup all = { .size = 3u, .source = NDSCAPTURE_BLEND, .write_offset = 3u,
                                  .read_offset = 2u, .eva = 5u, .evb = 11u, .a_is_3d = true };
    const NdsCaptureSetup least = { .size = 0u, .source = NDSCAPTURE_A };
    const NdsCaptureSetup b = { .size = 1u, .source = NDSCAPTURE_B };
    const uint32_t got = NdsCaptureControl(&all, 3u);
    const bool bits = got == 0xC93F0B05u && NdsCaptureControl(&least, 0u) == 0x80000000u &&
                      NdsCaptureControl(&b, 1u) == 0xA0110000u;
    const bool sizes = NdsCaptureWidth(0u) == 128u && NdsCaptureHeight(0u) == 128u &&
                       NdsCaptureWidth(1u) == 256u && NdsCaptureHeight(1u) == 64u &&
                       NdsCaptureWidth(2u) == 256u && NdsCaptureHeight(2u) == 128u &&
                       NdsCaptureWidth(3u) == 256u && NdsCaptureHeight(3u) == 192u;
    CHECK_TRUE(SUITE, "ndscapture: the control register's bits and the four sizes are GBATEK's",
               CHECK_NONE, bits && sizes, "bits %d (0x%08lx), sizes %d", bits, (unsigned long)got,
               sizes);
}

static void CheckBlend(void) {
    // White over black, both with alpha: 31 * 8 / 16 = 15.5
    const bool half = NdsCaptureBlend(0xFFFFu, 0x8000u, 8u, 8u, 0u) == 0xBDEFu &&
                      NdsCaptureBlend(0xFFFFu, 0x8000u, 8u, 8u, 8u) == 0xC210u;
    // Red 20, green 8, blue 4 by 5 with red 4, green 24, blue 12 by 11: 144, 304 and 152 sixteenths
    const uint16_t a = 0x8000u | (4u << 10) | (8u << 5) | 20u;
    const uint16_t b = 0x8000u | (12u << 10) | (24u << 5) | 4u;
    const bool mixed =
        NdsCaptureBlend(a, b, 5u, 11u, 0u) == (0x8000u | (9u << 10) | (19u << 5) | 9u) &&
        NdsCaptureBlend(a, b, 5u, 11u, 8u) == (0x8000u | (10u << 10) | (19u << 5) | 9u);
    // A dot without alpha gives nothing, and the result's alpha needs a dot that has both
    const uint16_t clear = b & 0x7FFFu;
    const bool alpha = NdsCaptureBlend(a, clear, 16u, 0u, 0u) == a &&
                       NdsCaptureBlend(a, clear, 0u, 16u, 0u) == 0u &&
                       NdsCaptureBlend(a, b, 0u, 16u, 0u) == b &&
                       NdsCaptureBlend(a, b, 0u, 0u, 0u) == 0u &&
                       NdsCaptureBlend(a, clear, 8u, 8u, 0u) ==
                           (0x8000u | (2u << 10) | (4u << 5) | 10u);
    CHECK_TRUE(SUITE,
               "ndscapture: a blend is the sum by sixteenths of the dots that have alpha",
               CHECK_NONE, half && mixed && alpha, "half %d, 5 and 11 %d, alpha %d", half, mixed,
               alpha);
}

static void CheckPlaces(void) {
    char said[192];
    const NdsCaptureSetup small = { .size = 0u, .source = NDSCAPTURE_A };
    CopyA(128u, 128u, 0u, 128u);
    const bool right = NdsCaptureJudgeDots(g_nds_bank, &small, said, sizeof(said)) &&
                       strcmp(said, "128x128 dots, each as captured, and nothing else written") ==
                           0;
    // A machine that leaves a screen's width between the lines of a 128-dot capture
    CopyA(128u, 128u, 0u, 256u);
    const bool stride = !NdsCaptureJudgeDots(g_nds_bank, &small, said, sizeof(said)) &&
                        strstr(said, "the first dot 0,1 at byte 0x00100: 0x2a95") != NULL &&
                        strstr(said, "(never written)") != NULL;
    // One that captures a line too many
    const NdsCaptureSetup flat = { .size = 1u, .source = NDSCAPTURE_A };
    CopyA(256u, 65u, 0u, 256u);
    const bool longer = !NdsCaptureJudgeDots(g_nds_bank, &flat, said, sizeof(said)) &&
                        StartsWith(said, "256 halfwords wrong, the first past the capture's 256x64 "
                                         "dots");
    // The last offset with the largest size: the last 32 KiB of the bank, then its first 64
    const NdsCaptureSetup wraps = { .size = 3u, .source = NDSCAPTURE_A, .write_offset = 3u };
    CopyA(256u, 192u, 49152u, 256u);
    const bool wrapped = NdsCaptureJudgeDots(g_nds_bank, &wraps, said, sizeof(said)) &&
                         g_nds_bank[0] == NdsCaptureDotA(0u, 64u) &&
                         g_nds_bank[32768u] == NDSCAPTURE_FILL;
    // One that stops at the bank's end
    for (uint32_t i = 0; i < 32768u; ++i) {
        g_nds_bank[i] = NDSCAPTURE_FILL;
    }
    const bool stopped = !NdsCaptureJudgeDots(g_nds_bank, &wraps, said, sizeof(said)) &&
                         StartsWith(said, "32768 halfwords wrong, the first dot 0,64 at byte "
                                          "0x00000");
    // One that ignores the offset, and one that shifts the picture by a dot
    CopyA(256u, 192u, 0u, 256u);
    const bool ignored = !NdsCaptureJudgeDots(g_nds_bank, &wraps, said, sizeof(said));
    const NdsCaptureSetup whole = { .size = 3u, .source = NDSCAPTURE_A };
    const bool in_place = NdsCaptureJudgeDots(g_nds_bank, &whole, said, sizeof(said));
    memmove(&g_nds_bank[1], &g_nds_bank[0], (256u * 192u - 1u) * sizeof(g_nds_bank[0]));
    const bool shifted = !NdsCaptureJudgeDots(g_nds_bank, &whole, said, sizeof(said));
    // One that drops the alpha, on the last dot alone
    CopyA(256u, 192u, 0u, 256u);
    g_nds_bank[256u * 192u - 1u] &= 0x7FFFu;
    const bool no_alpha = !NdsCaptureJudgeDots(g_nds_bank, &whole, said, sizeof(said)) &&
                          StartsWith(said, "1 halfwords wrong, the first dot 255,191");
    CHECK_TRUE(SUITE,
               "ndscapture: the bank judge takes a capture where its size and offset put it and "
               "refuses seven that are not",
               CHECK_NONE,
               right && stride && longer && wrapped && stopped && ignored && in_place && shifted &&
                   no_alpha,
               "right %d, wide lines %d, a line more %d, wrapped %d, no wrap %d, no offset %d, in "
               "place %d, shifted %d, no alpha %d",
               right, stride, longer, wrapped, stopped, ignored, in_place, shifted, no_alpha);
}

static void CheckSources(void) {
    char said[192];
    // Source B from 64 KiB in: 32768 halfwords, then the bank's first 16384
    const NdsCaptureSetup b = { .size = 3u, .source = NDSCAPTURE_B, .read_offset = 2u };
    Fill();
    for (uint32_t i = 0; i < 49152u; ++i) {
        g_nds_bank[i] = NdsCaptureDotB(i < 32768u ? 32768u + i : i - 32768u);
    }
    const bool offset = NdsCaptureJudgeDots(g_nds_bank, &b, said, sizeof(said));
    // The same bank while VRAM is shown is a machine that did not ignore the offset
    const NdsCaptureSetup shown = { .size = 3u, .source = NDSCAPTURE_B, .read_offset = 2u,
                                    .vram_display = true };
    const bool heeded = !NdsCaptureJudgeDots(g_nds_bank, &shown, said, sizeof(said));
    for (uint32_t i = 0; i < 49152u; ++i) {
        g_nds_bank[i] = NdsCaptureDotB(i);
    }
    const bool ignored = NdsCaptureJudgeDots(g_nds_bank, &shown, said, sizeof(said));
    // A machine that sets bit 15 on every dot of source B
    for (uint32_t i = 0; i < 49152u; ++i) {
        g_nds_bank[i] |= 0x8000u;
    }
    const bool opaque = !NdsCaptureJudgeDots(g_nds_bank, &shown, said, sizeof(said));
    // A blend that drops the remainders, one that rounds them, and one that does each on some dots
    const NdsCaptureSetup blend = { .size = 3u, .source = NDSCAPTURE_BLEND, .eva = 5u, .evb = 11u };
    bool rounds[2];
    for (uint32_t way = 0; way < 2u; ++way) {
        for (uint32_t i = 0; i < 49152u; ++i) {
            g_nds_bank[i] = NdsCaptureBlend(NdsCaptureDotA(i % 256u, i / 256u), NdsCaptureDotB(i), 5u,
                                        11u, way * 8u);
        }
        rounds[way] = NdsCaptureJudgeDots(g_nds_bank, &blend, said, sizeof(said)) &&
                      (strstr(said, "rounded to nearest") != NULL) == (way == 1u);
    }
    for (uint32_t i = 0; i < 24576u; ++i) {
        g_nds_bank[i] = NdsCaptureBlend(NdsCaptureDotA(i % 256u, i / 256u), NdsCaptureDotB(i), 5u, 11u,
                                    0u);
    }
    const bool both = !NdsCaptureJudgeDots(g_nds_bank, &blend, said, sizeof(said));
    // One that blends source B's dots without alpha too
    for (uint32_t i = 0; i < 49152u; ++i) {
        g_nds_bank[i] = NdsCaptureBlend(NdsCaptureDotA(i % 256u, i / 256u),
                                    (uint16_t)(NdsCaptureDotB(i) | 0x8000u), 5u, 11u, 0u);
    }
    const bool no_alpha = !NdsCaptureJudgeDots(g_nds_bank, &blend, said, sizeof(said));
    CHECK_TRUE(SUITE,
               "ndscapture: the bank judge takes source B by its offset and a blend rounded one "
               "way, and refuses four wrong ones",
               CHECK_NONE,
               offset && heeded && ignored && opaque && rounds[0] && rounds[1] && both && no_alpha,
               "offset %d, heeded while shown %d, ignored %d, all opaque %d, dropped %d, rounded "
               "%d, both ways %d, blended without alpha %d",
               offset, heeded, ignored, opaque, rounds[0], rounds[1], both, no_alpha);
}

/// A picture the reference makes up: red across, green down, a blue square of 8 dots.
static uint16_t Made(const void *context, uint32_t x, uint32_t y) {
    const uint32_t side = *(const uint32_t *)context;
    const uint32_t blue = x < side && y < side ? 31u : 0u;
    return (uint16_t)((blue << 10) | ((y % 32u) << 5) | (x % 32u));
}

static void CheckPicture(void) {
    char said[192];
    const uint32_t side = 8u;
    Fill();
    for (uint32_t y = 0; y < 192u; ++y) {
        for (uint32_t x = 0; x < 256u; ++x) {
            g_nds_bank[y * 256u + x] = (uint16_t)(0x8000u | (x < 8u && y < 8u ? 0x7C00u : 0u) |
                                              ((y & 31u) * 32u) | (x & 31u));
        }
    }
    const bool right = NdsCaptureJudgePicture(g_nds_bank, Made, &side, said, sizeof(said));
    // The square a dot larger than expected: its last column and line, 15 dots
    const uint32_t smaller = 7u;
    const bool larger = !NdsCaptureJudgePicture(g_nds_bank, Made, &smaller, said, sizeof(said)) &&
                        StartsWith(said, "15 dots wrong, the first 7,0: 0xfc07, 0x8007 expected");
    // The last dot without its alpha, then never written
    const uint16_t last = g_nds_bank[49151];
    g_nds_bank[49151] = last & 0x7FFFu;
    const bool no_alpha = !NdsCaptureJudgePicture(g_nds_bank, Made, &side, said, sizeof(said)) &&
                          StartsWith(said, "1 dots wrong, the first 255,191");
    g_nds_bank[49151] = NDSCAPTURE_FILL;
    const bool unwritten = !NdsCaptureJudgePicture(g_nds_bank, Made, &side, said, sizeof(said)) &&
                           strstr(said, "(never written)") != NULL;
    CHECK_TRUE(SUITE,
               "ndscapture: the picture judge takes every dot of a screen and refuses a square a "
               "dot larger, a lost alpha and a dot never written",
               CHECK_NONE, right && larger && no_alpha && unwritten,
               "right %d, larger %d, no alpha %d, unwritten %d", right, larger, no_alpha,
               unwritten);
}

static void CheckScreen3d(void) {
    char said[192];
    static const NdsCaptureRect RECT = { .left = 64u, .top = 48u, .right = 160u, .bottom = 120u };
    for (uint32_t i = 0; i < 49152u; ++i) {
        g_nds_bank[i] = 0x9D47u;
    }
    const bool rear = NdsCaptureJudgeRear(g_nds_bank, 0x1D47u, true, said, sizeof(said)) &&
                      strcmp(said, "every dot 0x9d47") == 0 &&
                      !NdsCaptureJudgeRear(g_nds_bank, 0x1D47u, false, said, sizeof(said));
    // A machine that captures the 3D screen without its alpha
    g_nds_bank[300] = 0x1D47u;
    const bool dropped = !NdsCaptureJudgeRear(g_nds_bank, 0x1D47u, true, said, sizeof(said)) &&
                         StartsWith(said, "dot 44,1 is 0x1d47, expected 0x9d47");
    for (uint32_t i = 0; i < 49152u; ++i) {
        g_nds_bank[i] = 0u;
    }
    const bool clear = NdsCaptureJudgeRear(g_nds_bank, 0x1D47u, false, said, sizeof(said));
    g_nds_bank[49151] = NDSCAPTURE_FILL;
    const bool unwritten = !NdsCaptureJudgeRear(g_nds_bank, 0x1D47u, false, said, sizeof(said));
    // The polygon's own dots, and the same with its right and lower edges a dot further, which the
    // judge leaves open; then one three dots further, and one upside down
    bool drawn[4];
    static const NdsCaptureRect DRAWN[] = {
        { 64u, 48u, 160u, 120u }, { 64u, 48u, 161u, 121u }, { 64u, 48u, 163u, 120u },
        { 64u, 72u, 160u, 144u }
    };
    for (uint32_t k = 0; k < 4u; ++k) {
        for (uint32_t i = 0; i < 49152u; ++i) {
            const uint32_t x = i % 256u;
            const uint32_t y = i / 256u;
            const bool in = x >= DRAWN[k].left && x < DRAWN[k].right && y >= DRAWN[k].top &&
                            y < DRAWN[k].bottom;
            g_nds_bank[i] = in ? 0xE2B3u : 0x9D47u;
        }
        drawn[k] = NdsCaptureJudgePolygon(g_nds_bank, &RECT, 0xE2B3u, 0x9D47u, said, sizeof(said));
    }
    CHECK_TRUE(SUITE,
               "ndscapture: the 3D judges take the rear plane and a polygon within a dot of its "
               "edges, and refuse a lost alpha and a polygon out of place",
               CHECK_NONE,
               rear && dropped && clear && unwritten && drawn[0] && drawn[1] && !drawn[2] &&
                   !drawn[3],
               "rear %d, lost alpha %d, clear %d, unwritten %d, polygons %d %d %d %d", rear,
               dropped, clear, unwritten, drawn[0], drawn[1], drawn[2], drawn[3]);
}

static void CheckBusy(void) {
    char said[192];
    NdsCaptureBusy busy = { .set_line = 200u, .read_set = true, .cleared = true,
                            .clear_line = 192u, .wraps = 1u };
    const bool right = NdsCaptureJudgeBusy(&busy, said, sizeof(said)) &&
                       strcmp(said, "set on line 200, clear on line 192 after 1 starts of a "
                                    "frame") == 0;
    // A machine that clears it where a 64-line capture ends
    busy.clear_line = 64u;
    const bool early = !NdsCaptureJudgeBusy(&busy, said, sizeof(said));
    // One that clears it at the end of the frame it was set in, which captured nothing
    busy = (NdsCaptureBusy){ .set_line = 100u, .read_set = true, .cleared = true,
                             .clear_line = 192u, .wraps = 0u };
    const bool same_frame = !NdsCaptureJudgeBusy(&busy, said, sizeof(said));
    busy = (NdsCaptureBusy){ .set_line = 100u };
    const bool never_set = !NdsCaptureJudgeBusy(&busy, said, sizeof(said)) &&
                           StartsWith(said, "set on line 100, the enable bit read clear at once");
    busy.read_set = true;
    const bool stuck = !NdsCaptureJudgeBusy(&busy, said, sizeof(said)) &&
                       StartsWith(said, "set on line 100, the enable bit never cleared");
    CHECK_TRUE(SUITE,
               "ndscapture: the enable bit's judge takes line 192 of the next frame and refuses "
               "four other ends",
               CHECK_NONE, right && early && same_frame && never_set && stuck,
               "right %d, early %d, the same frame %d, never set %d, stuck %d", right, early,
               same_frame, never_set, stuck);
}

void RunReferenceNdsCapture(void) {
    CheckControl();
    CheckBlend();
    CheckPlaces();
    CheckSources();
    CheckPicture();
    CheckScreen3d();
    CheckBusy();
}
