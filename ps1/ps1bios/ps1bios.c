// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps1bios.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "report.h"

static const char *const SUITE = "ps1bios";

// psx-spx's "BIOS Character Sets": charset 2, the Shift-JIS codes 8140h to 84BEh, from BFC66000h;
// charset 3, 889Fh to 9872h, from BFC69D68h; charset 4, the 8x15 ASCII, from BFC7F8DEh. A glyph of
// the first two is 16x15 pixels, two bytes a row: 1Eh bytes. Krom2RawAdd answers -1 for an error.
constexpr uint32_t PB_CHARSET2 = 0xBFC66000u;
constexpr uint32_t PB_CHARSET3 = 0xBFC69D68u;
constexpr uint32_t PB_CHARSET4 = 0xBFC7F8DEu;
constexpr uint32_t PB_GLYPH = 0x1Eu;
constexpr uint32_t PB_NONE = 0xFFFFFFFFu;
// The 16x15 charsets' part of the ROM, BFC64000h on: a glyph is read only from there
constexpr uint32_t PB_FONT_START = 0xBFC64000u;
constexpr uint32_t PB_FONT_END = 0xBFC80000u;

// The glyph at ROM address @p at into @p glyph -> true, or false when @p at is no glyph of the
// 16x15 charsets (-1 among them), which is then not read
static bool ReadGlyph(uint32_t at, uint8_t glyph[static PB_GLYPH]) {
    if (at < PB_FONT_START || at > PB_FONT_END - PB_GLYPH) {
        return false;
    }
    const volatile uint8_t *const rom = (const volatile uint8_t *)(uintptr_t)at;
    for (uint32_t i = 0u; i < PB_GLYPH; ++i) {
        glyph[i] = rom[i];
    }
    return true;
}

// The pixels @p glyph has set
static uint32_t Pixels(const uint8_t glyph[static PB_GLYPH]) {
    uint32_t set = 0u;
    for (uint32_t i = 0u; i < PB_GLYPH; ++i) {
        for (uint32_t bit = 0u; bit < 8u; ++bit) {
            set += (glyph[i] >> bit) & 1u;
        }
    }
    return set;
}

// A case that asks Krom2RawAdd for @p code's glyph and expects the address @p expected
static void AddressIs(const char *name, uint32_t code, uint32_t expected) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    const uint32_t at = PbKrom2RawAdd(code);
    CHECK_TRUE(SUITE, name, CHECK_EXACT, at == expected, "Krom2RawAdd(%04lXh) gave %08lXh, not %08lXh",
               (unsigned long)code, (unsigned long)at, (unsigned long)expected);
}

static void LastOfCharset3(void) {
    static const char *const NAME =
        "Krom2RawAdd gives charset 3's last code, 9872h, the glyph that ends where charset 4 starts, BFC7F8DEh";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const uint32_t at = PbKrom2RawAdd(0x9872u);
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, at != PB_NONE && at + PB_GLYPH == PB_CHARSET4,
               "Krom2RawAdd(9872h) gave %08lXh, not %08lXh", (unsigned long)at,
               (unsigned long)(PB_CHARSET4 - PB_GLYPH));
}

static void OffsetOfCharset3(void) {
    static const char *const NAME = "Krom2Offset gives charset 3's first code, 889Fh, glyph 0 of its charset";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const uint32_t index = PbKrom2Offset(0x889Fu);
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, index == 0u, "Krom2Offset(889Fh) gave %08lXh, not 0",
               (unsigned long)index);
}

static void LowHalf(void) {
    static const char *const NAME =
        "Krom2RawAdd reads its code's low 16 bits: FFFF8260h, 8260h sign-extended, gives 8260h's glyph";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const uint32_t wide = PbKrom2RawAdd(0xFFFF8260u);
    const uint32_t at = PbKrom2RawAdd(0x8260u);
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, at != PB_NONE && wide == at,
               "Krom2RawAdd(FFFF8260h) gave %08lXh, and Krom2RawAdd(8260h) %08lXh", (unsigned long)wide,
               (unsigned long)at);
}

// A case on the glyph of @p code: its pixels set, none when @p blank, else some
static void GlyphInk(const char *name, uint32_t code, bool blank) {
    if (!ReportStart(SUITE, name)) {
        return;
    }
    const uint32_t at = PbKrom2RawAdd(code);
    uint8_t glyph[PB_GLYPH] = {0};
    if (!ReadGlyph(at, glyph)) {
        char detail[96];
        snprintf(detail, sizeof(detail), "Krom2RawAdd(%04lXh) gave %08lXh, no glyph of the ROM's charsets",
                 (unsigned long)code, (unsigned long)at);
        ReportCase(SUITE, name, CHECK_EXACT, false, detail);
        return;
    }
    const uint32_t set = Pixels(glyph);
    CHECK_TRUE(SUITE, name, CHECK_EXACT, blank ? set == 0u : set > 0u, "the glyph at %08lXh has %lu pixels set",
               (unsigned long)at, (unsigned long)set);
}

static void TwoLetters(void) {
    static const char *const NAME = "the glyphs of 8260h and 8261h, the full-width Latin A and B, differ";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const uint32_t at_a = PbKrom2RawAdd(0x8260u);
    const uint32_t at_b = PbKrom2RawAdd(0x8261u);
    uint8_t a[PB_GLYPH] = {0};
    uint8_t b[PB_GLYPH] = {0};
    const bool read = ReadGlyph(at_a, a) && ReadGlyph(at_b, b);
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, read && memcmp(a, b, PB_GLYPH) != 0,
               read ? "the glyphs at %08lXh and %08lXh are the same bytes"
                    : "Krom2RawAdd gave %08lXh and %08lXh, not two glyphs of the ROM's charsets",
               (unsigned long)at_a, (unsigned long)at_b);
}

void RunPs1Bios(void) {
    AddressIs("Krom2RawAdd gives charset 2's first code, 8140h, the ROM's charset 2 at BFC66000h", 0x8140u,
              PB_CHARSET2);
    AddressIs("Krom2RawAdd gives charset 3's first code, 889Fh, the ROM's charset 3 at BFC69D68h", 0x889Fu,
              PB_CHARSET3);
    LastOfCharset3();
    OffsetOfCharset3();
    LowHalf();
    AddressIs("Krom2RawAdd gives -1 for 0041h, a code of no charset", 0x0041u, PB_NONE);
    GlyphInk("the glyph of 8140h, the ideographic space, has no pixel set", 0x8140u, true);
    GlyphInk("the glyph of 8260h, the full-width Latin A, has pixels set", 0x8260u, false);
    TwoLetters();
}
