// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The 3D geometry engine, judged through its registers alone (docs/families/Graphics.md#ndsgeom):
/// matrices, stacks, tests, polygon and vertex counts and the command FIFO. Uses no VRAM and shows
/// nothing.
void RunNdsGeometry(void);
