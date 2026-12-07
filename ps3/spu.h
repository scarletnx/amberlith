// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The spu suite (cpu family): one group of six SPU threads beside the PPU, its DMA, inbound
/// mailbox, signal register, getllar/putllc against the PPU's lwarx/stwcx., and Wimsy's texels
/// worked out on the SPUs with the PPU's code; then the SPU's own instructions on rows of operands
/// (masks, gathers, sums, quadword shifts and rotates), its indirect branches and its halts, held
/// to source/spuref.c, and how a group's join says it ended (ps3/spu.c, ps3/spu/amberlith_spu.c,
/// ps3/spu/spu_ops.S). The PS3 alone runs it; deterministic skips it.
void RunPs3Spu(void);
