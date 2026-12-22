// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

#include "ndscaptureref.h"

/// What the DS's video suites share: engine A's display captured into VRAM bank D, the one way a
/// program reads back what the DS shows (GBATEK, "DS Video Capture and Main Memory Display Mode").
/// The banks: A is source B's and the progress screen's, B is engine A's (background or sprites, as
/// the suite maps it), C is the text console's on engine B, D takes the capture.

/// The most reads a wait makes before it gives up, some seconds' worth: a bit that never clears
/// fails its case and does not end the run.
#define NDSSHOT_READS_MAX 4000000u

/// Keeps DISPCNT, the master brightness and POWCNT1 as they are, for NdsShotClose to put back; then
/// engine A's other display registers (0x04000008 to 0x04000057) and its brightness are 0.
void NdsShotOpen(void);
/// Puts engine A back and leaves banks A, B and D the processor's.
void NdsShotClose(void);

/// VRAM bank @p bank (0 to 3, A to D) where the processor sees it, and the bank mapped there.
volatile uint16_t *NdsShotBank(uint32_t bank);
void NdsShotMapToCpu(uint32_t bank);

/// Waits for @p line, or for the start of the next V-Blank, line 192; false when it never came.
bool NdsShotWaitLine(uint32_t line);
bool NdsShotWaitVblank(void);

/// Fills bank D with NDSCAPTURE_FILL.
void NdsShotFill(void);
/// Asks for the capture @p setup from the next line 0 and waits for its end; false when the enable
/// bit never cleared. Called in V-Blank, with what the frame shows set up.
bool NdsShotTake(const NdsCaptureSetup *setup);
/// The whole screen as engine A's graphics show it, the capture most suites judge: fills bank D,
/// waits for V-Blank, sets DISPCNT to @p dispcnt and takes a 256x192 capture. The bank, or null when
/// no capture ended.
const volatile uint16_t *NdsShotScreen(uint32_t dispcnt);
