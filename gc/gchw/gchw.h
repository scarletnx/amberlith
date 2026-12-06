// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The GameCube's interfaces as its SDK, libogc, drives them (docs/families/Kernel.md, "gchw"): the
// video interface's display interrupt once a field and its line in the processor interface's cause
// register, the SRAM's checksums on the expansion interface's IPL device, a standard controller's
// type on the serial interface, and a round trip through ARAM by its DMA.

/// The suite: its cases, in order
void RunGcHw(void);
