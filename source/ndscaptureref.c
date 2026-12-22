// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdio.h>

#include "ndscaptureref.h"

#define DOT_ALPHA 0x8000u
#define BANK_MASK (NDSCAPTURE_BANK_DOTS - 1u)

uint32_t NdsCaptureWidth(uint32_t size) {
    return size == 0u ? 128u : NDSCAPTURE_WIDTH;
}

uint32_t NdsCaptureHeight(uint32_t size) {
    static const uint32_t HEIGHTS[] = { 128u, 64u, 128u, 192u };
    return HEIGHTS[size & 3u];
}

uint32_t NdsCaptureControl(const NdsCaptureSetup *setup, uint32_t bank) {
    return setup->eva | (setup->evb << 8) | (bank << 16) | (setup->write_offset << 18) |
           (setup->size << 20) | ((setup->a_is_3d ? 1u : 0u) << 24) |
           (setup->read_offset << 26) | ((uint32_t)setup->source << 29) | (1u << 31);
}

// An odd factor gives each of the 65536 indices a value of its own, so a dot from the wrong place
// shows
uint16_t NdsCaptureDotA(uint32_t x, uint32_t y) {
    const uint32_t index = y * NDSCAPTURE_WIDTH + x;
    return (uint16_t)(((index * 0x6255u + 0x3619u) & 0x7FFFu) | DOT_ALPHA);
}

uint16_t NdsCaptureDotB(uint32_t index) {
    return (uint16_t)(index * 0x2F6Bu + 0x51D3u);
}

uint16_t NdsCaptureBlend(uint16_t a, uint16_t b, uint32_t eva, uint32_t evb, uint32_t rounding) {
    const uint32_t a_factor = (a & DOT_ALPHA) != 0u ? eva : 0u;
    const uint32_t b_factor = (b & DOT_ALPHA) != 0u ? evb : 0u;
    uint32_t dot = a_factor > 0u || b_factor > 0u ? DOT_ALPHA : 0u;
    for (uint32_t shift = 0; shift < 15u; shift += 5u) {
        const uint32_t sum = ((a >> shift) & 31u) * a_factor + ((b >> shift) & 31u) * b_factor;
        dot |= (((sum + rounding) / 16u) & 31u) << shift;
    }
    return (uint16_t)dot;
}

/// The dot @p setup captures at @p x, @p y.
static uint16_t Captured(const NdsCaptureSetup *setup, uint32_t x, uint32_t y, uint32_t rounding) {
    const uint16_t a = NdsCaptureDotA(x, y);
    if (setup->source == NDSCAPTURE_A) {
        return a;
    }
    const uint32_t from = setup->vram_display ? 0u : setup->read_offset * NDSCAPTURE_OFFSET_DOTS;
    const uint16_t b = NdsCaptureDotB((from + y * NDSCAPTURE_WIDTH + x) & BANK_MASK);
    return setup->source == NDSCAPTURE_B
               ? b
               : NdsCaptureBlend(a, b, setup->eva, setup->evb, rounding);
}

/// The halfwords of the bank that are not what @p rounding gives, and the first of them.
static uint32_t CountWrong(const volatile uint16_t *bank, const NdsCaptureSetup *setup,
                           uint32_t rounding, uint32_t *first) {
    const uint32_t width = NdsCaptureWidth(setup->size);
    const uint32_t dots = width * NdsCaptureHeight(setup->size);
    const uint32_t start = setup->write_offset * NDSCAPTURE_OFFSET_DOTS;
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < NDSCAPTURE_BANK_DOTS; ++i) {
        const uint16_t expected =
            i < dots ? Captured(setup, i % width, i / width, rounding) : (uint16_t)NDSCAPTURE_FILL;
        if (bank[(start + i) & BANK_MASK] != expected && wrong++ == 0u) {
            *first = i;
        }
    }
    return wrong;
}

bool NdsCaptureJudgeDots(const volatile uint16_t *bank, const NdsCaptureSetup *setup, char *out,
                         size_t out_size) {
    const uint32_t width = NdsCaptureWidth(setup->size);
    const uint32_t height = NdsCaptureHeight(setup->size);
    const uint32_t start = setup->write_offset * NDSCAPTURE_OFFSET_DOTS;
    uint32_t first = 0;
    const uint32_t wrong = CountWrong(bank, setup, 0u, &first);
    if (wrong == 0u) {
        snprintf(out, out_size, "%lux%lu dots, each as captured, and nothing else written",
                 (unsigned long)width, (unsigned long)height);
        return true;
    }
    uint32_t first_rounded = 0;
    if (setup->source == NDSCAPTURE_BLEND && CountWrong(bank, setup, 8u, &first_rounded) == 0u) {
        snprintf(out, out_size,
                 "%lux%lu dots, each as captured, rounded to nearest, and nothing else written",
                 (unsigned long)width, (unsigned long)height);
        return true;
    }
    const uint32_t at = (start + first) & BANK_MASK;
    if (first >= width * height) {
        snprintf(out, out_size,
                 "%lu halfwords wrong, the first past the capture's %lux%lu dots: 0x%04x at byte "
                 "0x%05lx",
                 (unsigned long)wrong, (unsigned long)width, (unsigned long)height, bank[at],
                 (unsigned long)(at * 2u));
        return false;
    }
    const uint32_t x = first % width;
    const uint32_t y = first / width;
    snprintf(out, out_size,
             "%lu halfwords wrong, the first dot %lu,%lu at byte 0x%05lx: 0x%04x, 0x%04x expected%s",
             (unsigned long)wrong, (unsigned long)x, (unsigned long)y, (unsigned long)(at * 2u),
             bank[at], Captured(setup, x, y, 0u),
             bank[at] == NDSCAPTURE_FILL ? " (never written)" : "");
    return false;
}

bool NdsCaptureJudgeRear(const volatile uint16_t *bank, uint16_t colour, bool alpha, char *out,
                         size_t out_size) {
    const uint32_t mask = alpha ? 0xFFFFu : DOT_ALPHA;
    const uint32_t expected = alpha ? colour | DOT_ALPHA : 0u;
    for (uint32_t i = 0; i < NDSCAPTURE_WIDTH * NDSCAPTURE_HEIGHT; ++i) {
        const uint16_t dot = bank[i];
        if ((dot & mask) != expected || dot == NDSCAPTURE_FILL) {
            snprintf(out, out_size, "dot %lu,%lu is 0x%04x%s, expected %s0x%04lx",
                     (unsigned long)(i % NDSCAPTURE_WIDTH), (unsigned long)(i / NDSCAPTURE_WIDTH),
                     dot, dot == NDSCAPTURE_FILL ? " (never written)" : "",
                     alpha ? "" : "bit 15 as in ", (unsigned long)expected);
            return false;
        }
    }
    if (alpha) {
        snprintf(out, out_size, "every dot 0x%04lx", (unsigned long)expected);
    } else {
        snprintf(out, out_size, "bit 15 clear on every dot, the first 0x%04x", bank[0]);
    }
    return true;
}

bool NdsCaptureJudgePicture(const volatile uint16_t *bank, NdsCaptureExpected expected,
                            const void *context, char *out, size_t out_size) {
    uint32_t wrong = 0;
    uint32_t first = 0;
    for (uint32_t i = 0; i < NDSCAPTURE_WIDTH * NDSCAPTURE_HEIGHT; ++i) {
        const uint32_t right = expected(context, i % NDSCAPTURE_WIDTH, i / NDSCAPTURE_WIDTH);
        if (bank[i] != (right | DOT_ALPHA) && wrong++ == 0u) {
            first = i;
        }
    }
    if (wrong == 0u) {
        snprintf(out, out_size, "every dot as expected");
        return true;
    }
    const uint32_t x = first % NDSCAPTURE_WIDTH;
    const uint32_t y = first / NDSCAPTURE_WIDTH;
    snprintf(out, out_size, "%lu dots wrong, the first %lu,%lu: 0x%04x, 0x%04lx expected%s",
             (unsigned long)wrong, (unsigned long)x, (unsigned long)y, bank[first],
             (unsigned long)(expected(context, x, y) | DOT_ALPHA),
             bank[first] == NDSCAPTURE_FILL ? " (never written)" : "");
    return false;
}

bool NdsCaptureJudgePolygon(const volatile uint16_t *bank, const NdsCaptureRect *rect,
                            uint16_t inside, uint16_t outside, char *out, size_t out_size) {
    uint32_t in = 0;
    uint32_t around = 0;
    for (uint32_t y = 0; y < NDSCAPTURE_HEIGHT; ++y) {
        for (uint32_t x = 0; x < NDSCAPTURE_WIDTH; ++x) {
            const bool within = x >= rect->left + NDSCAPTURE_EDGE &&
                                x + NDSCAPTURE_EDGE < rect->right &&
                                y >= rect->top + NDSCAPTURE_EDGE &&
                                y + NDSCAPTURE_EDGE < rect->bottom;
            const bool clear = x + NDSCAPTURE_EDGE < rect->left ||
                               x >= rect->right + NDSCAPTURE_EDGE ||
                               y + NDSCAPTURE_EDGE < rect->top ||
                               y >= rect->bottom + NDSCAPTURE_EDGE;
            if (!within && !clear) {
                continue;
            }
            const uint16_t dot = bank[y * NDSCAPTURE_WIDTH + x];
            const uint16_t expected = within ? inside : outside;
            if (dot != expected) {
                snprintf(out, out_size, "dot %lu,%lu, %s the polygon, is 0x%04x, 0x%04x expected",
                         (unsigned long)x, (unsigned long)y, within ? "inside" : "outside", dot,
                         expected);
                return false;
            }
            in += within ? 1u : 0u;
            around += within ? 0u : 1u;
        }
    }
    snprintf(out, out_size, "%lu dots inside 0x%04x, %lu outside 0x%04x", (unsigned long)in,
             inside, (unsigned long)around, outside);
    return in > 0u && around > 0u;
}

bool NdsCaptureJudgeBusy(const NdsCaptureBusy *busy, char *out, size_t out_size) {
    if (!busy->read_set) {
        snprintf(out, out_size, "set on line %lu, the enable bit read clear at once",
                 (unsigned long)busy->set_line);
        return false;
    }
    if (!busy->cleared) {
        snprintf(out, out_size, "set on line %lu, the enable bit never cleared",
                 (unsigned long)busy->set_line);
        return false;
    }
    const bool passed = busy->wraps == 1u && busy->clear_line == NDSCAPTURE_DONE_LINE;
    snprintf(out, out_size, "set on line %lu, clear on line %lu after %lu starts of a frame%s",
             (unsigned long)busy->set_line, (unsigned long)busy->clear_line,
             (unsigned long)busy->wraps, passed ? "" : "; line 192 after 1 expected");
    return passed;
}
