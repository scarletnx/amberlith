// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// What the PS2's EE side (ps2/iop.c) and its test module on the IOP (ps2/iop/amberlith_iop.c) say
// to each other over the module's RPC server: its id, the calls, and the answer every call fills.

#pragma once

// 'AMB1', an id no module of the console's own uses
#define AMBERLITH_IOP_SID 0x414D4231

// The arguments the EE starts the module with, each ending in a nought, as SifExecModuleBuffer
// passes them
#define AMBERLITH_IOP_ARGS "a\0bc\0def"
#define AMBERLITH_IOP_ARGS_LENGTH 9

// The largest buffer a call sends and the module sends back
#define AMBERLITH_IOP_BUFFER 65536

enum {
    // How the module's _start was called: its argc, and its arguments one after another
    AMBERLITH_IOP_STARTED = 1,
    // The bytes sent, back in the reverse order
    AMBERLITH_IOP_REVERSE = 2,
};

// The answer of AMBERLITH_IOP_STARTED
typedef struct {
    int argc;
    int start_result;
    // Each argument with its nought, one after another, as long as they fit
    char argv[120];
} AmberlithIopStarted;
