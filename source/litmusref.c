// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdio.h>

#include "litmusref.h"

typedef struct {
    const char *name;
    unsigned readers;
    uint32_t forbidden_mask;
} LitmusSpec;

static const LitmusSpec SPECS[LITMUS_TEST_COUNT] = {
    // Store buffering: P0: x=1; fence; r0=y | P1: y=1; fence; r1=x.
    // Outcome bits = r0 | (r1 << 1). Forbidden: 0b00 (r0=0, r1=0).
    [LITMUS_SB] = { "sb", 2u, 1u << 0u },
    // Message passing with full fences: P0: x=1; fence; y=1 | P1: r0=y; fence; r1=x.
    // Outcome bits = r0 | (r1 << 1). Forbidden: 0b01 (r0=1, r1=0).
    [LITMUS_MP] = { "mp", 2u, 1u << 1u },
    // Message passing with release stores and acquire loads.
    // Outcome bits = r0 | (r1 << 1). Forbidden: 0b01 (r0=1, r1=0).
    [LITMUS_MP_REL_ACQ] = { "mp_rel_acq", 2u, 1u << 1u },
    // Message passing with split release/acquire fences (DMB ISHST / DMB ISHLD).
    // Outcome bits = r0 | (r1 << 1). Forbidden: 0b01 (r0=1, r1=0).
    [LITMUS_MP_HALF] = { "mp_half", 2u, 1u << 1u },
    // Weak read coherence (3 threads): P0: x=1 | P1: r0=x; fence; y=1 | P2: r1=y; fence; r2=x.
    // Outcome bits = r0 | (r1 << 1) | (r2 << 2). Forbidden: 0b011 (r0=1, r1=1, r2=0).
    [LITMUS_WRC] = { "wrc", 3u, 1u << 3u },
    // Spin visibility: P0 writes x=1; P1 spins until x!=0 and records 1.
    // Outcome bits = r0. Forbidden: 0b0 (r0=0).
    [LITMUS_SPIN] = { "spin", 1u, 1u << 0u },
};

const char *LitmusTestName(LitmusTest test) {
    if ((unsigned)test >= (unsigned)LITMUS_TEST_COUNT) {
        return "unknown";
    }
    return SPECS[test].name;
}

unsigned LitmusReaders(LitmusTest test) {
    if ((unsigned)test >= (unsigned)LITMUS_TEST_COUNT) {
        return 0u;
    }
    return SPECS[test].readers;
}

uint32_t LitmusForbiddenMask(LitmusTest test) {
    if ((unsigned)test >= (unsigned)LITMUS_TEST_COUNT) {
        return 0u;
    }
    return SPECS[test].forbidden_mask;
}

bool LitmusTally(LitmusResult *result, const uint32_t *values, unsigned count) {
    if (result == NULL || values == NULL) {
        return false;
    }
    const unsigned readers = LitmusReaders(result->test);
    result->attempts += 1u;
    if (readers == 0u || count != readers) {
        result->bad_values += 1u;
        return false;
    }
    uint32_t bits = 0u;
    for (unsigned i = 0u; i < readers; ++i) {
        if (values[i] > 1u) {
            result->bad_values += 1u;
            return false;
        }
        bits |= (values[i] & 1u) << i;
    }
    result->histogram[bits] += 1u;
    return true;
}

bool LitmusJudge(const LitmusResult *result, char *out, size_t out_size) {
    if (result == NULL) {
        snprintf(out, out_size, "litmus result is null");
        return false;
    }
    if ((unsigned)result->test >= (unsigned)LITMUS_TEST_COUNT) {
        snprintf(out, out_size, "unknown litmus test id %u", (unsigned)result->test);
        return false;
    }
    const LitmusSpec spec = SPECS[result->test];
    const unsigned outcomes = 1u << spec.readers;
    if (result->attempts == 0u) {
        snprintf(out, out_size, "%s recorded 0 attempts", spec.name);
        return false;
    }
    if (result->bad_values != 0u) {
        snprintf(out, out_size, "%s saw %u bad read(s) outside {0, 1} in %u attempts", spec.name,
                 (unsigned)result->bad_values, (unsigned)result->attempts);
        return false;
    }
    for (unsigned b = outcomes; b < LITMUS_MAX_OUTCOMES; ++b) {
        if (result->histogram[b] != 0u) {
            snprintf(out, out_size, "%s has %u count(s) in out-of-range outcome 0x%x", spec.name,
                     (unsigned)result->histogram[b], (unsigned)b);
            return false;
        }
    }
    uint64_t total = result->bad_values;
    for (unsigned b = 0u; b < outcomes; ++b) {
        total += result->histogram[b];
    }
    if (total != (uint64_t)result->attempts) {
        snprintf(out, out_size, "%s outcome sum %llu does not equal %u attempts", spec.name,
                 (unsigned long long)total, (unsigned)result->attempts);
        return false;
    }
    for (unsigned b = 0u; b < outcomes; ++b) {
        if ((spec.forbidden_mask & (1u << b)) != 0u && result->histogram[b] != 0u) {
            snprintf(out, out_size, "%s observed forbidden outcome 0x%x %u time(s) in %u attempts",
                     spec.name, (unsigned)b, (unsigned)result->histogram[b], (unsigned)result->attempts);
            return false;
        }
    }
    int at = snprintf(out, out_size, "%s: 0 forbidden in %u attempts (", spec.name,
                      (unsigned)result->attempts);
    bool first = true;
    for (unsigned b = 0u; b < outcomes && at > 0 && (size_t)at < out_size; ++b) {
        if (result->histogram[b] == 0u) {
            continue;
        }
        at += snprintf(out + at, out_size - (size_t)at, "%s0x%x:%u", first ? "" : ", ", (unsigned)b,
                       (unsigned)result->histogram[b]);
        first = false;
    }
    if (at > 0 && (size_t)at < out_size) {
        snprintf(out + at, out_size - (size_t)at, ")");
    }
    return true;
}
