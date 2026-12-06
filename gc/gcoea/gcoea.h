// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The Gekko's operating environment (docs/families/Cpu.md, "gcoea"): the system call and program
// exceptions with their SRR0 and SRR1, the paired singles and dcbz_l illegal while HID2 turns them
// off, the cached and uncached mirrors of main memory, and the decrementer against the time base.
// The suite puts handlers of its own in libogc's exception table for its cases, with interrupts
// off, and puts libogc's back after each.

/// The suite: its cases, in order
void RunGcOea(void);
