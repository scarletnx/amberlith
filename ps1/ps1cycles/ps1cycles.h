// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// The R3000A's cost of an instruction as a program measures it with a root counter at the CPU clock
// (docs/families/Cpu.md, "ps1cycles"): from the instruction cache, and from RAM uncached, against
// psx-spx's "CPU Specifications", "Memory Map" (i-Cache) and "DMA Channels" (a CPU DRAM access); then
// a load's from the scratchpad, RAM, the BIOS ROM and an I/O port, and four stores into the write queue.

/// The loop the suite times (loop.S): @p passes passes of 63 instructions, at least 1
void Ps1CyclesLoop(uint32_t passes);

/// The loops of loads and of stores (loop.S): @p passes passes of 63 instructions, 30 of them loads of the word at
/// @p address each with an add of its register, or 4 of them stores to the 4 words from @p address on
void Ps1CyclesLoads(uint32_t passes, uint32_t address);
void Ps1CyclesStores(uint32_t passes, uint32_t address);
/// The loop of a run of stores (loop.S): @p passes passes of 63 instructions, 16 of them stores in a row to the 16
/// words from @p address on
void Ps1CyclesStoreRun(uint32_t passes, uint32_t address);

/// The loop of loads each with 6 NOPs that do not need its value before an add that does (loop.S): @p passes
/// passes of 63 instructions, 6 such groups at @p address
void Ps1CyclesLoadOverlap(uint32_t passes, uint32_t address);

/// The multiply and divide loops (loop.S): @p passes passes of 63 instructions, 30 of them the operation on @p rs
/// and @p rt each followed by an MFLO
void Ps1CyclesMultu(uint32_t passes, uint32_t rs, uint32_t rt);
void Ps1CyclesMult(uint32_t passes, uint32_t rs, uint32_t rt);
void Ps1CyclesDivu(uint32_t passes, uint32_t rs, uint32_t rt);
void Ps1CyclesDiv(uint32_t passes, uint32_t rs, uint32_t rt);

/// The GTE command loops (loop.S): COP2 on, then @p passes passes of 63 instructions, 30 of them the command each
/// followed by an MFC2
void Ps1CyclesGteRtps(uint32_t passes);
void Ps1CyclesGteRtpt(uint32_t passes);
void Ps1CyclesGteNclip(uint32_t passes);
void Ps1CyclesGteAvsz3(uint32_t passes);
void Ps1CyclesGteMvmva(uint32_t passes);
void Ps1CyclesGteSqr(uint32_t passes);
void Ps1CyclesGteNcds(uint32_t passes);
void Ps1CyclesGteNcct(uint32_t passes);

/// An OTC burst of @p words words ending at @p madr, with @p passes passes of 63 instructions from the cache after its
/// start, then a read of root counter 2, after a first round of one word and one pass that fills the cache (loop.S):
/// -> the cycles from the timed round's start to its read
uint32_t Ps1CyclesDmaOverlap(uint32_t passes, uint32_t madr, uint32_t words);

/// EnterCriticalSection and ExitCriticalSection (loop.S)
void Ps1CyclesQuiet(void);
void Ps1CyclesLoud(void);

/// The suite: its cases, in order
void RunPs1Cycles(void);
