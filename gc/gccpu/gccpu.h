// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The Gekko's own instructions (docs/families/Cpu.md, "gccpu"): the paired singles' quantized loads
// and stores through the GQRs, with their scales, their rounding and their clamps; the single loads
// and stores in paired-single mode; the paired arithmetic, moves, compares and estimates; and the
// 32-bit integer unit's carries, overflow and orders. Each answer is the 750CL manual's or the
// 32-bit Programming Environments manual's, worked out by hand.

/// The suite: its cases, in order
void RunGcCpu(void);
