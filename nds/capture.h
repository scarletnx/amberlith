// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The DS's display capture suite, ndscapture, the DS frontend's own
/// (docs/families/Graphics.md#ndscapture): what engine A shows, a VRAM bank, a blend of the two and
/// the 3D screen, captured into a VRAM bank and read back, judged by source/ndscaptureref.c. It
/// takes VRAM banks A, B and D, leaving them the processor's, and puts engine A back as it was.
void RunNdsCapture(void);
