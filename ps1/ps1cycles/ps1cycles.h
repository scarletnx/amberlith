// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// The R3000A's cost of an instruction as a program measures it with a root counter at the CPU clock
// (docs/families/Cpu.md, "ps1cycles"): from the instruction cache, and from RAM uncached, against
// psx-spx's "CPU Specifications", "Memory Map" (i-Cache) and "DMA Channels" (a CPU DRAM access).

/// The loop the suite times (loop.S): @p passes passes of 63 instructions, at least 1
void Ps1CyclesLoop(uint32_t passes);

/// EnterCriticalSection and ExitCriticalSection (loop.S)
void Ps1CyclesQuiet(void);
void Ps1CyclesLoud(void);

/// The suite: its cases, in order
void RunPs1Cycles(void);
