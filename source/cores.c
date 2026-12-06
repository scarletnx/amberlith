// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_ONE_THREAD
#include <pthread.h>
#endif

#include "cores.h"
#include "report.h"

/// A part's thread: the stack the Wimsy reference's passes need several times over, and less than
/// the least a console gives a thread that asks for none.
#define CORES_STACK_BYTES (256u * 1024u)

typedef struct {
    CoresWork work;
    void *context;
    uint32_t part;
} CoresPart;

static struct {
    uint32_t count;
    bool deterministic;
    /// The run said already that a part's thread did not start.
    bool said;
} g_cores = { 1u, false, false };

void CoresAsk(uint32_t machine, bool deterministic) {
    g_cores.deterministic = deterministic;
    g_cores.count = deterministic || machine < 2u ? 1u : machine > CORES_MAX ? CORES_MAX : machine;
}

uint32_t CoresCount(void) {
    return g_cores.count;
}

bool CoresDeterministic(void) {
    return g_cores.deterministic;
}

#ifdef AMBERLITH_ONE_THREAD

// One thread runs the probe in a game (mod.mk), whose thread pointer is the game's: every part on it,
// in order, and no thread made, so the build imports no thread call.
uint32_t CoresRun(uint32_t parts, CoresWork work, void *context) {
    const uint32_t count = parts > CORES_MAX ? CORES_MAX : parts;
    for (uint32_t k = 0; k < count; ++k) {
        work(k, context);
    }
    return 0u;
}

#else

static void *PartThread(void *argument) {
    const CoresPart *const part = (const CoresPart *)argument;
    part->work(part->part, part->context);
    return NULL;
}

uint32_t CoresRun(uint32_t parts, CoresWork work, void *context) {
    const uint32_t count = parts > CORES_MAX ? CORES_MAX : parts;
    CoresPart part[CORES_MAX];
    pthread_t thread[CORES_MAX];
    bool started[CORES_MAX] = { false };
    uint32_t threads = 0;
    for (uint32_t k = 1; k < count; ++k) {
        part[k].work = work;
        part[k].context = context;
        part[k].part = k;
        pthread_attr_t attributes;
        int answer = pthread_attr_init(&attributes);
        if (answer == 0) {
            answer = pthread_attr_setstacksize(&attributes, CORES_STACK_BYTES);
            if (answer == 0) {
                answer = pthread_create(&thread[k], &attributes, PartThread, &part[k]);
            }
            (void)pthread_attr_destroy(&attributes);
        }
        started[k] = answer == 0;
        threads += started[k] ? 1u : 0u;
        if (answer != 0 && !g_cores.said) {
            g_cores.said = true;
            ReportNote("cores: part %u of %u got no thread of its own, starting one answered %d: "
                       "the run's own thread does that part after its own; said once a run",
                       (unsigned)k, (unsigned)count, answer);
        }
    }
    if (count > 0u) {
        work(0u, context);
    }
    for (uint32_t k = 1; k < count; ++k) {
        if (started[k]) {
            (void)pthread_join(thread[k], NULL);
        } else {
            work(k, context);
        }
    }
    return threads;
}

#endif
