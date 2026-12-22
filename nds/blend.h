// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The DS's blending and window suite, ndsblend, the DS frontend's own
/// (docs/families/Graphics.md#ndsblend): which layer of engine A wins a dot and how it is mixed,
/// captured and judged by source/ndsblendref.c. It takes VRAM banks B (backgrounds), F (the sprite)
/// and D (the capture), leaving them the processor's, and puts the palette, OAM and engine A back
/// as they were.
void RunNdsBlend(void);
