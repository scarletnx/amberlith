// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The DS's background suite, ndsbg (docs/families/Graphics.md#ndsbg): engine A's text, affine and
/// extended backgrounds, one at a time, captured and judged dot for dot by source/ndsbgref.c. It
/// takes VRAM banks B and D, and E for the extended palettes, leaving them the processor's, and
/// puts engine A and its background palette back as they were.
void RunNdsBackgrounds(void);
