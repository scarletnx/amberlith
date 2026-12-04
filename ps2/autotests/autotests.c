// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "autotests.h"

#include <kernel.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifdma.h>
#include <sifrpc.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "autotestsref.h"
#include "report.h"

// The largest output the console printed for one of the suite's programs is 93677 bytes
// (cpu/ee_simd/muldiv); the suite's own schedf buffer is 64 KiB (common-ee.cpp)
#define AT_CAPTURE (128u * 1024u)
#define AT_SCHEDF (64u * 1024u)
// common-ee.cpp's TEST_THREAD_PRIORITY and TEST_THREAD_STACK_SIZE: the kernel tests read the
// priorities around 0x40, from 0x20 below to 0x20 above
#define AT_PRIORITY 0x40
#define AT_STACK 0x8000u
// at_iop.c's block: its head (the magic "ATIO", the bytes printed, whether more were printed than it
// keeps, the start's return value), then the output, AT_IOP_CAPTURE bytes at most. Before the
// program runs the head alone comes, "ATIS": the module's start began
#define AT_IOP_MAGIC 0x4F495441u
#define AT_IOP_STARTED 0x53495441u
#define AT_IOP_HEAD 16u
#define AT_IOP_CAPTURE (16u * 1024u)
// The EE's addresses as the IOP's DMA takes them: physical
#define AT_PHYSICAL 0x1FFFFFFFu
// The IOP's servers a load from a buffer asks, as ps2sdk's SifExecModuleBuffer does (iopheap.c,
// loadfile.c): the heap's, function 1 an allocation and 2 its release, and LOADFILE's
#define AT_IOP_HEAP 0x80000003u
#define AT_IOP_HEAP_ALLOC 1
#define AT_IOP_HEAP_FREE 2
#define AT_IOP_LOADFILE 0x80000006u
// Every wait for the IOP counts vertical blanks and the EE's cycles (294.912 MHz, its COP0 Count),
// as the iop step's do (ps2/iop.c), and ends at the first limit reached: two seconds for a bind, an
// allocation or the module's copy, ten for a module's load and its program's run, whose longest
// on the console's side is a few lines' printing
#define AT_IOP_VBLANKS 60u
#define AT_IOP_CYCLES 294912000u
#define AT_IOP_WAIT 2u
#define AT_IOP_RUN 10u
// The loads kept apart: one that never answered keeps its client, its call's buffer and its
// block, which the IOP may still write, until its answer comes. ps2sdk has 32 RPC packets in all,
// and a call without its answer holds one
#define AT_IOP_LOADS 4u

static const char *const SUITE = "ps2autotests";

static struct {
    char capture[AT_CAPTURE];
    size_t length;
    bool overflow;
    char schedf[AT_SCHEDF];
    size_t scheduled;
    void (*program)(void);
    s32 done;
    alignas(16) unsigned char stack[AT_STACK];
    char detail[512];
    // AtDerive's lines, and the console's output with them in place
    struct {
        char prefix[64];
        char value[32];
    } derived[4];
    size_t derived_count;
    char console[AT_CAPTURE];
    // Whether the BIOS's LOADFILE takes a module from a buffer yet (ps2sdk's sbv_patch_enable_lmb,
    // with what it gave), and the vertical blanks counted while the IOP's programs run
    bool iop_ready;
    int iop_patch;
    volatile uint32_t iop_vblanks;
    // An IOP program's load: its clients of the heap's server and of LOADFILE, the buffers of their
    // calls, the module's address on the IOP while it is not released, where the program's block
    // lands, and the program and step it holds the load for while a call of it has no answer
    struct {
        SifRpcClientData_t heap;
        SifRpcClientData_t loadfile;
        bool bound;
        uint32_t module;
        char held[64];
        char step[16];
        alignas(64) uint32_t word[16];
        alignas(64) struct _lf_module_buffer_load_arg call;
        alignas(64) unsigned char block[AT_IOP_HEAD + AT_IOP_CAPTURE];
    } iop[AT_IOP_LOADS];
} g_autotests;

static void Append(char *buffer, size_t size, size_t *length, const char *format, va_list args) {
    const size_t left = size - *length;
    const int wrote = vsnprintf(buffer + *length, left, format, args);
    if (wrote < 0 || (size_t)wrote >= left) {
        g_autotests.overflow = true;
        *length = size - 1u;
        return;
    }
    *length += (size_t)wrote;
}

void AtPrintf(const char *format, ...) {
    va_list args;
    va_start(args, format);
    Append(g_autotests.capture, sizeof(g_autotests.capture), &g_autotests.length, format, args);
    va_end(args);
}

void AtSchedf(const char *format, ...) {
    va_list args;
    va_start(args, format);
    Append(g_autotests.schedf, sizeof(g_autotests.schedf), &g_autotests.scheduled, format, args);
    va_end(args);
}

void AtFlushSchedf(void) {
    AtPrintf("%s", g_autotests.schedf);
    g_autotests.schedf[0] = '\0';
    g_autotests.scheduled = 0u;
}

void AtDerive(const char *prefix, const char *value) {
    if (g_autotests.derived_count < sizeof(g_autotests.derived) / sizeof(g_autotests.derived[0])) {
        snprintf(g_autotests.derived[g_autotests.derived_count].prefix,
                 sizeof(g_autotests.derived[0].prefix), "%s", prefix);
        snprintf(g_autotests.derived[g_autotests.derived_count].value,
                 sizeof(g_autotests.derived[0].value), "%s", value);
    }
    ++g_autotests.derived_count;
}

// The console's output with each derived line's value in place of the one the suite's build
// printed, or nullptr with the reason in g_autotests.detail
static const char *Console(const char *console) {
    if (g_autotests.derived_count == 0u) {
        return console;
    }
    const size_t most = sizeof(g_autotests.derived) / sizeof(g_autotests.derived[0]);
    if (g_autotests.derived_count > most) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the program derived %u lines, more than the %u kept", (unsigned)g_autotests.derived_count,
                 (unsigned)most);
        return nullptr;
    }
    size_t at = 0u;
    char *const out = g_autotests.console;
    const size_t size = sizeof(g_autotests.console);
    for (const char *line = console; *line != '\0';) {
        const char *end = strchr(line, '\n');
        const size_t length = end ? (size_t)(end - line) + 1u : strlen(line);
        size_t keep = length;
        const char *value = nullptr;
        for (size_t i = 0u; i < g_autotests.derived_count; ++i) {
            const size_t n = strlen(g_autotests.derived[i].prefix);
            if (strncmp(line, g_autotests.derived[i].prefix, n) == 0) {
                keep = n;
                value = g_autotests.derived[i].value;
            }
        }
        const int wrote = snprintf(out + at, size - at, "%.*s%s%s", (int)keep, line, value ? value : "",
                                   value && end ? "\n" : "");
        if (wrote < 0 || (size_t)wrote >= size - at) {
            snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                     "the console's output with its derived lines is past %u bytes", (unsigned)size);
            return nullptr;
        }
        at += (size_t)wrote;
        line += length;
    }
    for (size_t i = 0u; i < g_autotests.derived_count; ++i) {
        if (strstr(console, g_autotests.derived[i].prefix) == nullptr) {
            snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                     "the console printed no line starting \"%s\", which the program derives",
                     g_autotests.derived[i].prefix);
            return nullptr;
        }
    }
    return out;
}

int AtThreadPriority(int thread) {
    ee_thread_status_t status = { 0 };
    return ReferThreadStatus(thread, &status) >= 0 ? status.current_priority : -1;
}

// The suite's testThreadProc: the program, then the semaphore its main waits on
static void Thread(void *unused) {
    g_autotests.program();
    SignalSema(g_autotests.done);
}

// Runs @p program as the suite's main does and hands back what it printed, or nullptr with the
// reason in g_autotests.detail
static const char *Caught(void (*program)(void)) {
    g_autotests.length = 0u;
    g_autotests.capture[0] = '\0';
    g_autotests.scheduled = 0u;
    g_autotests.schedf[0] = '\0';
    g_autotests.overflow = false;
    g_autotests.derived_count = 0u;
    g_autotests.program = program;
    ee_sema_t sema = { .init_count = 0, .max_count = 1, .option = 0 };
    g_autotests.done = CreateSema(&sema);
    if (g_autotests.done < 0) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the kernel made no semaphore for the program's end (%d)", (int)g_autotests.done);
        return nullptr;
    }
    ee_thread_t thread = {
        .func = (void *)Thread,
        .stack = g_autotests.stack,
        .stack_size = (int)sizeof(g_autotests.stack),
        .initial_priority = AT_PRIORITY,
    };
    const s32 id = CreateThread(&thread);
    if (id < 0) {
        DeleteSema(g_autotests.done);
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the kernel made no thread at priority 0x%x with a %u-byte stack (%d)", AT_PRIORITY,
                 AT_STACK, (int)id);
        return nullptr;
    }
    StartThread(id, nullptr);
    WaitSema(g_autotests.done);
    // The program's thread may not have returned yet, when this one's priority is higher
    TerminateThread(id);
    DeleteThread(id);
    DeleteSema(g_autotests.done);
    if (g_autotests.overflow) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the program printed more than the %u bytes kept of its output", AT_CAPTURE - 1u);
        return nullptr;
    }
    return g_autotests.capture;
}

static int CountVblank(int cause) {
    ++g_autotests.iop_vblanks;
    ExitHandler();
    return 0;
}

static uint32_t Cycles(void) {
    uint32_t count;
    __asm__ volatile("mfc0 %0, $9" : "=r"(count));
    return count;
}

// A wait for the IOP: when it began, and its limit in seconds
typedef struct {
    uint32_t vblanks;
    uint32_t cycles;
    uint32_t seconds;
} AtIopWait;

static AtIopWait WaitFrom(uint32_t seconds) {
    return (AtIopWait){ g_autotests.iop_vblanks, Cycles(), seconds };
}

static bool WaitOver(const AtIopWait *wait) {
    return g_autotests.iop_vblanks - wait->vblanks >= wait->seconds * AT_IOP_VBLANKS ||
           Cycles() - wait->cycles >= wait->seconds * AT_IOP_CYCLES;
}

// How a step of a load ended: the IOP answered, ps2sdk or the IOP refused it (a failure, with the
// value in the detail), or the wait's limit came first
typedef enum {
    AT_IOP_ANSWERED,
    AT_IOP_REFUSED,
    AT_IOP_SILENT,
} AtIopAnswer;

// Waits until the call or bind under way on @p client ends, @p seconds at most
static AtIopAnswer Answer(SifRpcClientData_t *client, uint32_t seconds) {
    const AtIopWait wait = WaitFrom(seconds);
    while (SifCheckStatRpc(client) != 0) {
        if (WaitOver(&wait)) {
            return AT_IOP_SILENT;
        }
    }
    return AT_IOP_ANSWERED;
}

// What CaughtIop hands back beside the text: the program's output, a failure, or a wait that
// reached its limit, each with its sentence in g_autotests.detail
typedef enum {
    AT_IOP_CAUGHT,
    AT_IOP_FAILED,
    AT_IOP_HUNG,
    AT_IOP_NOT_LOADED,
} AtIopEnd;

// The detail of a load that stopped answering in @p step, which the load keeps with the program's
// name for the programs after it
static AtIopEnd Hung(size_t load, const AtIopProgram *program, const char *step, uint32_t seconds,
                     const char *what) {
    snprintf(g_autotests.iop[load].held, sizeof(g_autotests.iop[load].held), "%s", program->name);
    snprintf(g_autotests.iop[load].step, sizeof(g_autotests.iop[load].step), "%s", step);
    const int wrote = snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                               "hung in the %s: %s within the wait's limit of %u vertical blanks, or %u "
                               "seconds of COP0 Count",
                               step, what, (unsigned)(seconds * AT_IOP_VBLANKS), (unsigned)seconds);
    // A console's LOADFILE runs one start at a time: behind a program that never returned, the
    // next one's never begins
    for (size_t i = 0u; i < AT_IOP_LOADS && wrote > 0 && (size_t)wrote < sizeof(g_autotests.detail); ++i) {
        if (i != load && SifCheckStatRpc(&g_autotests.iop[i].loadfile) != 0) {
            snprintf(g_autotests.detail + wrote, sizeof(g_autotests.detail) - (size_t)wrote,
                     "; %s, hung in the %s before it, has not come back either", g_autotests.iop[i].held,
                     g_autotests.iop[i].step);
            break;
        }
    }
    return AT_IOP_HUNG;
}

// One call of the heap's server on @p load, its word sent and its answer's word in the same place
static AtIopAnswer Heap(size_t load, int function, uint32_t word, int *called) {
    SifRpcClientData_t *const heap = &g_autotests.iop[load].heap;
    uint32_t *const buffer = g_autotests.iop[load].word;
    buffer[0] = word;
    *called = SifCallRpc(heap, function, SIF_RPC_M_NOWAIT, buffer, 4, buffer, 4, nullptr, nullptr);
    return *called < 0 ? AT_IOP_REFUSED : Answer(heap, AT_IOP_WAIT);
}

// Loads @p program's module from its buffer as ps2sdk's SifExecModuleBuffer does, each of its
// waits polled to a limit, and hands back what it printed, or nullptr with the reason in
// g_autotests.detail and what kind of reason in @p end
static const char *CaughtIop(const AtIopProgram *program, AtIopEnd *end) {
    if (!g_autotests.iop_ready) {
        SifInitRpc(0);
        g_autotests.iop_patch = sbv_patch_enable_lmb();
        g_autotests.iop_ready = true;
    }
    *end = AT_IOP_FAILED;
    // A load none of whose calls waits for an answer
    size_t load = 0u;
    while (load < AT_IOP_LOADS && (SifCheckStatRpc(&g_autotests.iop[load].heap) != 0 ||
                                   SifCheckStatRpc(&g_autotests.iop[load].loadfile) != 0)) {
        ++load;
    }
    if (load == AT_IOP_LOADS) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "not loaded: each of the %u loads this run keeps apart still waits for the IOP's answer, "
                 "the first for %s, hung in the %s",
                 AT_IOP_LOADS, g_autotests.iop[0].held, g_autotests.iop[0].step);
        *end = AT_IOP_NOT_LOADED;
        return nullptr;
    }
    SifRpcClientData_t *const heap = &g_autotests.iop[load].heap;
    SifRpcClientData_t *const loadfile = &g_autotests.iop[load].loadfile;
    uint32_t *const word = g_autotests.iop[load].word;
    int called = 0;
    if (!g_autotests.iop[load].bound) {
        if (SifBindRpc(heap, (int)AT_IOP_HEAP, SIF_RPC_M_NOWAIT) >= 0 &&
            Answer(heap, AT_IOP_WAIT) == AT_IOP_SILENT) {
            *end = Hung(load, program, "bind", AT_IOP_WAIT,
                        "the bind to the IOP heap's server did not end");
            return nullptr;
        }
        if (SifBindRpc(loadfile, (int)AT_IOP_LOADFILE, SIF_RPC_M_NOWAIT) >= 0 &&
            Answer(loadfile, AT_IOP_WAIT) == AT_IOP_SILENT) {
            *end = Hung(load, program, "bind", AT_IOP_WAIT, "the bind to LOADFILE's server did not end");
            return nullptr;
        }
        if (heap->server == nullptr || loadfile->server == nullptr) {
            const bool no_heap = heap->server == nullptr;
            snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                     "the IOP has no %s to bind to (0x%08x)",
                     no_heap ? "heap server" : "LOADFILE", no_heap ? AT_IOP_HEAP : AT_IOP_LOADFILE);
            return nullptr;
        }
        g_autotests.iop[load].bound = true;
    }
    // The module of a load whose answer came after its wait's limit is still the IOP's
    if (g_autotests.iop[load].module != 0u) {
        if (Heap(load, AT_IOP_HEAP_FREE, g_autotests.iop[load].module, &called) == AT_IOP_SILENT) {
            *end = Hung(load, program, "release", AT_IOP_WAIT,
                        "the IOP heap's server did not answer the release of the module before it");
            return nullptr;
        }
        g_autotests.iop[load].module = 0u;
    }
    unsigned char *const block = g_autotests.iop[load].block;
    memset(block, 0, sizeof(g_autotests.iop[load].block));
    SyncDCache(block, block + sizeof(g_autotests.iop[load].block) - 1u);
    // The module to the IOP's memory, whole quadwords
    const uint32_t size = (*program->size + 15u) & ~15u;
    switch (Heap(load, AT_IOP_HEAP_ALLOC, size, &called)) {
    case AT_IOP_SILENT:
        *end = Hung(load, program, "allocation", AT_IOP_WAIT, "the IOP heap's server did not answer");
        return nullptr;
    case AT_IOP_REFUSED:
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the call of the IOP heap's server for its %lu-byte module gave %d", (unsigned long)size,
                 called);
        return nullptr;
    case AT_IOP_ANSWERED:
        break;
    }
    InvalidDCache(word, (unsigned char *)word + sizeof(g_autotests.iop[load].word) - 1u);
    const uint32_t module = word[0];
    if (module == 0u) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the IOP's heap has no %lu bytes for its module", (unsigned long)size);
        return nullptr;
    }
    g_autotests.iop[load].module = module;
    SifDmaTransfer_t transfer = {
        .src = (void *)program->irx,
        .dest = (void *)(uintptr_t)module,
        .size = (int)size,
        .attr = 0,
    };
    SifWriteBackDCache((void *)program->irx, (int)size);
    const int copy = (int)SifSetDma(&transfer, 1);
    if (copy == 0) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the SIF took no transfer of its %lu-byte module to the IOP", (unsigned long)size);
        return nullptr;
    }
    const AtIopWait copying = WaitFrom(AT_IOP_WAIT);
    while (SifDmaStat(copy) >= 0) {
        if (WaitOver(&copying)) {
            *end = Hung(load, program, "copy", AT_IOP_WAIT,
                        "the SIF's transfer of the module to the IOP did not end");
            return nullptr;
        }
    }
    // LOADFILE's load of it, with where its output goes
    struct _lf_module_buffer_load_arg *const call = &g_autotests.iop[load].call;
    *call = (struct _lf_module_buffer_load_arg){ 0 };
    call->p.ptr = (void *)(uintptr_t)module;
    call->q.arg_len = 1 + snprintf(call->args, sizeof(call->args), "amberlith.out=%08x",
                                   (unsigned)((uintptr_t)block & AT_PHYSICAL));
    called = SifCallRpc(loadfile, LF_F_MOD_BUF_LOAD, SIF_RPC_M_NOWAIT, call, sizeof(*call), call, 8,
                        nullptr, nullptr);
    if (called < 0) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the call of LOADFILE for its %u-byte module gave %d", *program->size, called);
        return nullptr;
    }
    const AtIopAnswer loaded = Answer(loadfile, AT_IOP_RUN);
    InvalidDCache(block, block + sizeof(g_autotests.iop[load].block) - 1u);
    uint32_t head[4];
    memcpy(head, block, sizeof(head));
    if (loaded == AT_IOP_SILENT) {
        // Which of the block's heads came says how far the module got
        if (head[0] == AT_IOP_STARTED) {
            *end = Hung(load, program, "run", AT_IOP_RUN, "the module's start began and did not return");
        } else if (head[0] == AT_IOP_MAGIC) {
            *end = Hung(load, program, "answer", AT_IOP_RUN,
                        "the program's output came back and LOADFILE's answer did not");
        } else {
            *end = Hung(load, program, "load", AT_IOP_RUN,
                        "LOADFILE took the call and the module's start did not begin");
        }
        return nullptr;
    }
    InvalidDCache(call, (unsigned char *)call + sizeof(*call) - 1u);
    const int id = call->p.result;
    const int result = call->q.modres;
    if (Heap(load, AT_IOP_HEAP_FREE, module, &called) != AT_IOP_SILENT) {
        g_autotests.iop[load].module = 0u;
    }
    if (id < 0) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "LOADFILE's load of its %u-byte module from a buffer gave %d (sbv_patch_enable_lmb "
                 "gave %d)",
                 *program->size, id, g_autotests.iop_patch);
        return nullptr;
    }
    if (head[0] != AT_IOP_MAGIC) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the module (id %d) started and returned %d, but its output never came back: the "
                 "block at 0x%08x reads 0x%08lx where it starts 0x%08x",
                 id, result, (unsigned)((uintptr_t)block & AT_PHYSICAL), (unsigned long)head[0],
                 AT_IOP_MAGIC);
        return nullptr;
    }
    if (head[1] > AT_IOP_CAPTURE || head[2] != 0u) {
        snprintf(g_autotests.detail, sizeof(g_autotests.detail),
                 "the program printed more than the %u bytes its module keeps (%lu kept)",
                 AT_IOP_CAPTURE, (unsigned long)head[1]);
        return nullptr;
    }
    memcpy(g_autotests.capture, block + AT_IOP_HEAD, head[1]);
    g_autotests.capture[head[1]] = '\0';
    *end = AT_IOP_CAUGHT;
    return g_autotests.capture;
}

void AtRunIop(const char *suite, const AtIopProgram *programs, size_t count) {
    g_autotests.iop_vblanks = 0u;
    const int handler = AddIntcHandler(INTC_VBLANK_S, CountVblank, -1);
    EnableIntc(INTC_VBLANK_S);
    for (size_t i = 0u; i < count; ++i) {
        const AtIopProgram *const program = &programs[i];
        if (!ReportStart(suite, program->name)) {
            continue;
        }
        AtIopEnd end = AT_IOP_FAILED;
        const char *const got = CaughtIop(program, &end);
        // A program that hung is a crash of its own, with the step it hung in; the one after it
        // runs. One that could not be loaded behind the hung ones waited for nothing
        if (end == AT_IOP_HUNG || end == AT_IOP_NOT_LOADED) {
            const bool hung = end == AT_IOP_HUNG;
            ReportSkip(suite, program->name, hung ? REPORT_REASON_CRASHED : REPORT_REASON_DEPENDS,
                       g_autotests.detail);
            continue;
        }
        const bool same = got && AutotestsSame(got, program->console, false, g_autotests.detail,
                                               sizeof(g_autotests.detail));
        ReportCaseFrom(suite, program->name, CHECK_EXACT, REPORT_FROM_CONSOLE, same,
                       same ? nullptr : g_autotests.detail);
    }
    DisableIntc(INTC_VBLANK_S);
    if (handler >= 0) {
        RemoveIntcHandler(INTC_VBLANK_S, handler);
    }
}

void AtRun(const AtProgram *programs, size_t count) {
    for (size_t i = 0u; i < count; ++i) {
        const AtProgram *const program = &programs[i];
        if (!ReportStart(SUITE, program->name)) {
            continue;
        }
        const char *const got = Caught(program->main);
        const char *const console = got ? Console(program->console) : nullptr;
        const bool same = console && AutotestsSame(got, console, program->floats, g_autotests.detail,
                                                   sizeof(g_autotests.detail));
        if (!same && console && g_autotests.derived_count > 0u) {
            const size_t used = strlen(g_autotests.detail);
            snprintf(g_autotests.detail + used, sizeof(g_autotests.detail) - used,
                     " (\"%s%s\" derived from this build: the console's value is its build's layout)",
                     g_autotests.derived[0].prefix, g_autotests.derived[0].value);
        }
        ReportCaseFrom(SUITE, program->name, CHECK_EXACT, REPORT_FROM_CONSOLE, same,
                       same ? nullptr : g_autotests.detail);
    }
}
