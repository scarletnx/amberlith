// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The spu suite (cpu family): one group of six SPU threads beside the PPU, its DMA, inbound
/// mailbox, signal register, getllar/putllc against the PPU's lwarx/stwcx., and Wimsy's texels
/// worked out on the SPUs with the PPU's code (ps3/spu.c, ps3/spu/amberlith_spu.c). The PS3 alone
/// runs it; deterministic skips it.
void RunPs3Spu(void);
