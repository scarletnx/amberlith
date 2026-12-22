// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// Engine A's sprites, judged dot for dot on a capture (docs/families/Graphics.md#ndssprites).
/// Uses VRAM bank B as sprite memory and bank D for the capture; no extended palettes.
void RunNdsSprites(void);
