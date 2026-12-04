// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The IOP's side of the PS2's port of ps2autotests (docs/Autotests.md, "The
// port"): what the suite's common-iop.h gave its IOP programs. Each program is
// a module of its own, as the suite built it; its printf is caught into a
// buffer that at_iop.c hands the EE when the program's start returns, where the
// EE's AtRunIop judges it against the console's output.

#pragma once

#include <stdarg.h>
#include <sysclib.h>
#include <tamtypes.h>

/// The suite's printf, caught for the EE. No format attribute: the suite hands
/// its u32, a long on the IOP, to %x and %d, as the IOP's printf takes a 32-bit
/// long
void AtPrintf(const char *format, ...);

/// The suite's schedf: printed into a buffer of its own, which AtFlushSchedf
/// prints whole (common-iop.c's schedf and flushschedf)
void AtSchedf(const char *format, ...);
void AtFlushSchedf(void);

/// The suite's program: its _start, which at_iop.c's _start calls with the same
/// arguments
int AtIopMain(int argc, char *argv[]);

#define ARRAY_SIZE(a) (sizeof((a)) / (sizeof((a)[0])))
