// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A module loaded on the PS2's IOP from the EE as ps2sdk's SifExecModuleBuffer
// and SifLoadModule load one (iopheap.c, loadfile.c), every wait polled to a
// limit: a load the IOP never answers ends, names the step it hung in, and the
// next one runs. The iop step (ps2/iop.c) and ps2autotests' IOP programs
// (ps2/autotests/autotests.c) load through it.

#pragma once

#include <loadfile.h>
#include <sifrpc.h>
#include <stddef.h>
#include <stdint.h>

/// The limit of a bind, an allocation, a release and a module's copy, in
/// seconds, and of LOADFILE's load with the module's start, which on the
/// console's side is a few lines' printing
#define IOP_LOAD_WAIT 2u
#define IOP_LOAD_RUN 10u

/// A load's own clients and the buffers of its calls. A load whose call never
/// came back keeps them, and its module's memory on the IOP, until the answer
/// comes, so a late answer disturbs no other load: IopLoadBusy says so.
typedef struct {
    SifRpcClientData_t heap;
    SifRpcClientData_t loadfile;
    bool bound;
    /// The module's address on the IOP while it is not released
    uint32_t module;
    alignas(64) uint32_t word[16];
    alignas(64) struct _lf_module_buffer_load_arg buffer;
    alignas(64) struct _lf_module_load_arg path;
} IopLoad;

/// How a load ended: LOADFILE answered (its id and the start's result are
/// given, a negative id LOADFILE's error), ps2sdk or the IOP refused a step, or
/// a step's wait reached its limit
typedef enum {
    IOP_LOAD_DONE,
    IOP_LOAD_FAILED,
    IOP_LOAD_HUNG,
} IopLoadEnd;

typedef struct {
    IopLoadEnd end;
    /// LOADFILE's answer when done: the module's id, or its error, and its
    /// start's result
    int id;
    int result;
    /// Where a hang was: "bind", "release", "allocation", "copy" or "load", and
    /// that step's limit in seconds
    const char *step;
    uint32_t limit;
    /// What a failure or a hang was, with its values
    char why[200];
} IopLoadOutcome;

/// A wait for the IOP: when it began, in vertical blanks and the EE's COP0
/// Count, and its limit
typedef struct {
    uint32_t vblanks;
    uint32_t cycles;
    uint32_t seconds;
} IopWait;

/// Counts vertical blanks for the waits, until IopWaitsEnd. Each wait also ends
/// on the EE's cycles (294.912 MHz), where no vertical blank arrives.
void IopWaitsBegin(void);
void IopWaitsEnd(void);
IopWait IopWaitFrom(uint32_t seconds);
bool IopWaitOver(const IopWait *wait);
/// The vertical blanks gone by since @p wait began
uint32_t IopWaited(const IopWait *wait);

/// Whether a call of @p load still waits for the IOP's answer
bool IopLoadBusy(IopLoad *load);

/// The @p size bytes of a module at @p irx copied to the IOP and loaded and
/// started there by LOADFILE with @p args (@p arg_len bytes, each argument with
/// its nought), as SifExecModuleBuffer does; LOADFILE's load and the module's
/// start wait @p seconds at most.
void IopLoadBuffer(IopLoad *load, const void *irx, uint32_t size, const char *args, int arg_len,
                   uint32_t seconds, IopLoadOutcome *outcome);

/// The module at @p path loaded and started by LOADFILE, with no arguments, as
/// SifLoadModule does; the load waits @p seconds at most.
void IopLoadPath(IopLoad *load, const char *path, uint32_t seconds, IopLoadOutcome *outcome);

/// A failed or hung load's sentence in @p detail: what failed, or the step it
/// hung in with its limit in vertical blanks and in seconds of COP0 Count
void IopLoadSay(const IopLoadOutcome *outcome, char *detail, size_t size);
