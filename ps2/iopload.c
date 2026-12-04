// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// iopload.h: the three calls SifExecModuleBuffer makes, each without waiting
// and polled (the IOP heap's server for the memory, the SIF's DMA for the copy,
// LOADFILE's load from a buffer), and SifLoadModule's one. A second EE thread
// would not do: the call it blocked in could still not be cancelled, and it
// would hold ps2sdk's shared LOADFILE client.

#include "iopload.h"

#include <kernel.h>
#include <sifdma.h>
#include <stdio.h>
#include <string.h>

// The IOP's servers a load asks, as ps2sdk does (iopheap.c, loadfile.c): the
// heap's, function 1 an allocation and 2 its release, and LOADFILE's
#define IOP_HEAP 0x80000003u
#define IOP_HEAP_ALLOC 1
#define IOP_HEAP_FREE 2
#define IOP_LOADFILE 0x80000006u
// A second in vertical blanks (NTSC) and in the EE's cycles, its COP0 Count
#define IOP_VBLANKS 60u
#define IOP_CYCLES 294912000u

static struct {
    volatile uint32_t vblanks;
    int handler;
} g_iopload = { .handler = -1 };

static int CountVblank(int cause) {
    ++g_iopload.vblanks;
    ExitHandler();
    return 0;
}

static uint32_t Cycles(void) {
    uint32_t count;
    __asm__ volatile("mfc0 %0, $9" : "=r"(count));
    return count;
}

void IopWaitsBegin(void) {
    g_iopload.vblanks = 0u;
    g_iopload.handler = AddIntcHandler(INTC_VBLANK_S, CountVblank, -1);
    EnableIntc(INTC_VBLANK_S);
}

void IopWaitsEnd(void) {
    DisableIntc(INTC_VBLANK_S);
    if (g_iopload.handler >= 0) {
        RemoveIntcHandler(INTC_VBLANK_S, g_iopload.handler);
        g_iopload.handler = -1;
    }
}

IopWait IopWaitFrom(uint32_t seconds) {
    return (IopWait){ g_iopload.vblanks, Cycles(), seconds };
}

bool IopWaitOver(const IopWait *wait) {
    return g_iopload.vblanks - wait->vblanks >= wait->seconds * IOP_VBLANKS ||
           Cycles() - wait->cycles >= wait->seconds * IOP_CYCLES;
}

uint32_t IopWaited(const IopWait *wait) {
    return g_iopload.vblanks - wait->vblanks;
}

bool IopLoadBusy(IopLoad *load) {
    return SifCheckStatRpc(&load->heap) != 0 || SifCheckStatRpc(&load->loadfile) != 0;
}

// Whether the call or bind under way on @p client ended within @p seconds
static bool Answered(SifRpcClientData_t *client, uint32_t seconds) {
    const IopWait wait = IopWaitFrom(seconds);
    while (SifCheckStatRpc(client) != 0) {
        if (IopWaitOver(&wait)) {
            return false;
        }
    }
    return true;
}

static void Hung(IopLoadOutcome *outcome, const char *step, uint32_t seconds, const char *what) {
    outcome->end = IOP_LOAD_HUNG;
    outcome->step = step;
    outcome->limit = seconds;
    snprintf(outcome->why, sizeof(outcome->why), "%s", what);
}

// One call of the heap's server, its word sent and its answer's word in the
// same place: false when its wait reached the limit, *called below 0 when
// ps2sdk refused it
static bool Heap(IopLoad *load, int function, uint32_t word, int *called) {
    load->word[0] = word;
    *called = SifCallRpc(&load->heap, function, SIF_RPC_M_NOWAIT, load->word, 4, load->word, 4,
                         nullptr, nullptr);
    return *called < 0 || Answered(&load->heap, IOP_LOAD_WAIT);
}

// The binds of a load's clients, once; false with the outcome's reason when
// they did not end
static bool Bind(IopLoad *load, bool heap, IopLoadOutcome *outcome) {
    if (load->bound) {
        return true;
    }
    if (SifBindRpc(&load->heap, (int)IOP_HEAP, SIF_RPC_M_NOWAIT) >= 0 &&
        !Answered(&load->heap, IOP_LOAD_WAIT)) {
        Hung(outcome, "bind", IOP_LOAD_WAIT, "the bind to the IOP heap's server did not end");
        return false;
    }
    if (SifBindRpc(&load->loadfile, (int)IOP_LOADFILE, SIF_RPC_M_NOWAIT) >= 0 &&
        !Answered(&load->loadfile, IOP_LOAD_WAIT)) {
        Hung(outcome, "bind", IOP_LOAD_WAIT, "the bind to LOADFILE's server did not end");
        return false;
    }
    const bool no_heap = heap && load->heap.server == nullptr;
    if (no_heap || load->loadfile.server == nullptr) {
        outcome->end = IOP_LOAD_FAILED;
        snprintf(outcome->why, sizeof(outcome->why), "the IOP has no %s to bind to (0x%08x)",
                 no_heap ? "heap server" : "LOADFILE", no_heap ? IOP_HEAP : IOP_LOADFILE);
        return false;
    }
    load->bound = true;
    return true;
}

void IopLoadBuffer(IopLoad *load, const void *irx, uint32_t size, const char *args, int arg_len,
                   uint32_t seconds, IopLoadOutcome *outcome) {
    *outcome = (IopLoadOutcome){ .end = IOP_LOAD_FAILED };
    if (!Bind(load, true, outcome)) {
        return;
    }
    int called = 0;
    // The module of a load whose answer came after its wait's limit is still the
    // IOP's
    if (load->module != 0u) {
        if (!Heap(load, IOP_HEAP_FREE, load->module, &called)) {
            Hung(outcome, "release", IOP_LOAD_WAIT,
                 "the IOP heap's server did not answer the release of the module "
                 "before it");
            return;
        }
        load->module = 0u;
    }
    // The module to the IOP's memory, whole quadwords
    const uint32_t whole = (size + 15u) & ~15u;
    if (!Heap(load, IOP_HEAP_ALLOC, whole, &called)) {
        Hung(outcome, "allocation", IOP_LOAD_WAIT, "the IOP heap's server did not answer");
        return;
    }
    if (called < 0) {
        snprintf(outcome->why, sizeof(outcome->why),
                 "the call of the IOP heap's server for its %lu-byte module gave %d",
                 (unsigned long)whole, called);
        return;
    }
    InvalidDCache(load->word, (unsigned char *)load->word + sizeof(load->word) - 1u);
    const uint32_t module = load->word[0];
    if (module == 0u) {
        snprintf(outcome->why, sizeof(outcome->why),
                 "the IOP's heap has no %lu bytes for its module", (unsigned long)whole);
        return;
    }
    load->module = module;
    SifDmaTransfer_t transfer = {
        .src = (void *)irx,
        .dest = (void *)(uintptr_t)module,
        .size = (int)whole,
        .attr = 0,
    };
    SifWriteBackDCache((void *)irx, (int)whole);
    const int copy = (int)SifSetDma(&transfer, 1);
    if (copy == 0) {
        snprintf(outcome->why, sizeof(outcome->why),
                 "the SIF took no transfer of its %lu-byte module to the IOP",
                 (unsigned long)whole);
        return;
    }
    const IopWait copying = IopWaitFrom(IOP_LOAD_WAIT);
    while (SifDmaStat(copy) >= 0) {
        if (IopWaitOver(&copying)) {
            Hung(outcome, "copy", IOP_LOAD_WAIT,
                 "the SIF's transfer of the module to the IOP did not end");
            return;
        }
    }
    struct _lf_module_buffer_load_arg *const call = &load->buffer;
    *call = (struct _lf_module_buffer_load_arg){ 0 };
    call->p.ptr = (void *)(uintptr_t)module;
    call->q.arg_len = arg_len;
    if (arg_len > 0) {
        memcpy(call->args, args, (size_t)arg_len);
    }
    called = SifCallRpc(&load->loadfile, LF_F_MOD_BUF_LOAD, SIF_RPC_M_NOWAIT, call, sizeof(*call),
                        call, 8, nullptr, nullptr);
    if (called < 0) {
        snprintf(outcome->why, sizeof(outcome->why),
                 "the call of LOADFILE for its %lu-byte module gave %d", (unsigned long)size,
                 called);
        return;
    }
    if (!Answered(&load->loadfile, seconds)) {
        Hung(outcome, "load", seconds, "LOADFILE did not answer the load of the module");
        return;
    }
    InvalidDCache(call, (unsigned char *)call + sizeof(*call) - 1u);
    outcome->end = IOP_LOAD_DONE;
    outcome->id = call->p.result;
    outcome->result = call->q.modres;
    if (Heap(load, IOP_HEAP_FREE, module, &called)) {
        load->module = 0u;
    }
}

void IopLoadSay(const IopLoadOutcome *outcome, char *detail, size_t size) {
    if (outcome->end != IOP_LOAD_HUNG) {
        snprintf(detail, size, "%s", outcome->why);
        return;
    }
    snprintf(detail, size,
             "hung in the %s: %s within the wait's limit of %u vertical blanks, "
             "or %u seconds of COP0 Count",
             outcome->step, outcome->why, (unsigned)(outcome->limit * IOP_VBLANKS),
             (unsigned)outcome->limit);
}

void IopLoadPath(IopLoad *load, const char *path, uint32_t seconds, IopLoadOutcome *outcome) {
    *outcome = (IopLoadOutcome){ .end = IOP_LOAD_FAILED };
    if (!Bind(load, false, outcome)) {
        return;
    }
    struct _lf_module_load_arg *const call = &load->path;
    *call = (struct _lf_module_load_arg){ 0 };
    snprintf(call->path, sizeof(call->path), "%s", path);
    const int called = SifCallRpc(&load->loadfile, LF_F_MOD_LOAD, SIF_RPC_M_NOWAIT, call,
                                  sizeof(*call), call, 8, nullptr, nullptr);
    if (called < 0) {
        snprintf(outcome->why, sizeof(outcome->why), "the call of LOADFILE for %s gave %d", path,
                 called);
        return;
    }
    if (!Answered(&load->loadfile, seconds)) {
        Hung(outcome, "load", seconds, "LOADFILE did not answer the load of the module");
        return;
    }
    InvalidDCache(call, (unsigned char *)call + sizeof(*call) - 1u);
    outcome->end = IOP_LOAD_DONE;
    outcome->id = call->p.result;
    outcome->result = call->modres;
}
