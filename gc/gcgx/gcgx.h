// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The GameCube's graphics processor as libogc's GX drives it (docs/families/Graphics.md, "gcgx"):
// triangles drawn into the embedded frame buffer (EFB) and read back by the CPU, the texture
// environment's (TEV) stages, every texture format, and the EFB's copies to textures and to the
// external frame buffer (XFB).

/// The suite: its cases, in order
void RunGcGx(void);
