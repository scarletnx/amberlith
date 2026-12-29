// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// Runs the PS3's `rsxfifo` suite (graphics family): how far ahead of the commands it carries out
/// the RSX has already read its command list. A list writes a label and then a row of numbers; the
/// PPU sees the label, writes other numbers over the ones in the list, and the numbers that land in
/// memory say which words the RSX had read before (docs/families/Graphics.md, "The RSX's FIFO").
void RunPs3RsxFifo(void);
