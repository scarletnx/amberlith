// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Amberlith's test module for the PS2's IOP (docs/PS2.md): the EE's iop step loads it from a buffer
// with three arguments. Its _start keeps how it was called and starts a thread that serves the
// step's calls over an RPC server of its own (iop_protocol.h); each call runs here and hands its
// values back in the buffer it came in.

#include "irx_imports.h"
#include "iop_protocol.h"

IRX_ID("amberlith_iop", 1, 0);

static struct {
    AmberlithIopStarted started;
    SifRpcDataQueue_t queue;
    SifRpcServerData_t server;
    unsigned char buffer[AMBERLITH_IOP_BUFFER] __attribute__((aligned(64)));
} g_iop;

static void *Answer(int call, void *buffer, int length) {
    unsigned char *const bytes = buffer;
    switch (call) {
    case AMBERLITH_IOP_STARTED:
        memcpy(buffer, &g_iop.started, sizeof(g_iop.started));
        break;
    case AMBERLITH_IOP_REVERSE:
        for (int low = 0, high = length - 1; low < high; ++low, --high) {
            const unsigned char swap = bytes[low];
            bytes[low] = bytes[high];
            bytes[high] = swap;
        }
        break;
    default:
        break;
    }
    return buffer;
}

static void Serve(void *unused) {
    sceSifInitRpc(0);
    sceSifSetRpcQueue(&g_iop.queue, GetThreadId());
    sceSifRegisterRpc(&g_iop.server, AMBERLITH_IOP_SID, Answer, g_iop.buffer, NULL, NULL,
                      &g_iop.queue);
    sceSifRpcLoop(&g_iop.queue);
}

int _start(int argc, char *argv[]) {
    g_iop.started.argc = argc;
    unsigned int at = 0;
    for (int i = 0; i < argc; ++i) {
        for (const char *c = argv[i]; at + 1u < sizeof(g_iop.started.argv); ++c) {
            g_iop.started.argv[at++] = *c;
            if (*c == '\0') {
                break;
            }
        }
    }
    iop_thread_t thread = {
        .attr = TH_C, .option = 0, .thread = Serve, .stacksize = 0x800, .priority = 0x40,
    };
    const int id = CreateThread(&thread);
    if (id <= 0) {
        return MODULE_NO_RESIDENT_END;
    }
    g_iop.started.start_result = MODULE_RESIDENT_END;
    StartThread(id, NULL);
    return MODULE_RESIDENT_END;
}
