// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The ppu suite (cpu family): the PPU's two hardware threads on one word, lwarx/stwcx. and
/// ldarx/stdcx. under contention, a reservation the other thread's store takes, and a writer's data
/// before its flag (ps3/ppu.c). The PS3 alone runs it; deterministic skips it.
void RunPs3Ppu(void);
