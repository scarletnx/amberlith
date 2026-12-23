// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The DS's 3D rendering suite, nds3d (docs/families/Graphics.md#nds3d): what the rendering engine
/// draws of a list of polygons, captured and judged by source/nds3dref.c. It takes VRAM banks A, B
/// and D, and E for the texture palettes, leaving them the processor's, puts DISP3DCNT and POWCNT1
/// back as they were, and leaves the geometry engine idle with an empty list on the screen.
void RunNds3d(void);
