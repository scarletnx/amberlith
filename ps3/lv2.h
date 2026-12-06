// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// The lv2 suite (kernel family): lv2's mutex, condition variable, semaphore and event queue
/// between the PPU's two hardware threads (ps3/lv2.c). The PS3 alone runs it; deterministic skips
/// it.
void RunPs3Lv2(void);
