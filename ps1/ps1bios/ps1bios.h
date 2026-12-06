// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// The PS1 BIOS's own services a program reads without a call of the C library: the Kanji font of
// its ROM (docs/families/Kernel.md, "ps1bios"). Each case asks the BIOS once and judges its answer
// against psx-spx's "BIOS Character Sets".

/// B(51h) Krom2RawAdd: the ROM address of Shift-JIS @p code's 16x15 glyph, or 0xFFFFFFFF (bios.S)
uint32_t PbKrom2RawAdd(uint32_t code);
/// B(53h) Krom2Offset: the index of @p code's glyph in its charset (bios.S)
uint32_t PbKrom2Offset(uint32_t code);

/// The suite: its cases, in order, on the BIOS the program booted on
void RunPs1Bios(void);
