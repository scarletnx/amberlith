// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Judges for the memory-ordering litmus cases (C11 atomics / AArch64 herd7 model): each test
/// tallies observed read outcomes across concurrent threads and holds the histogram to the
/// forbidden outcome mask derived from the memory model. Pure C11 with no thread or OS calls, so
/// the reference suite pins every verdict on the host.

typedef enum {
    LITMUS_SB = 0,
    LITMUS_MP,
    LITMUS_MP_REL_ACQ,
    LITMUS_MP_HALF,
    LITMUS_WRC,
    LITMUS_SPIN,
    LITMUS_TEST_COUNT
} LitmusTest;

/// Up to three 1-bit readers give at most 2^3 = 8 distinct outcomes.
#define LITMUS_MAX_OUTCOMES 8u

typedef struct {
    LitmusTest test;
    uint32_t attempts;
    uint32_t histogram[LITMUS_MAX_OUTCOMES];
    uint32_t bad_values;
} LitmusResult;

/// Short ASCII name of @p test ("sb", "mp", "mp_rel_acq", "mp_half", "wrc", "spin"), or "unknown".
const char *LitmusTestName(LitmusTest test);

/// Number of 1-bit reader observations for @p test (1, 2 or 3; 0 if out of range).
unsigned LitmusReaders(LitmusTest test);

/// Bitmask of forbidden outcome indices for @p test: bit `b` set means outcome `b` is forbidden by
/// the memory model (herd7 `Never` / C11 happens-before).
uint32_t LitmusForbiddenMask(LitmusTest test);

/// Records one attempt's @p count reader values into @p result. Values outside {0, 1} increment
/// `bad_values` instead of `histogram` and return false; valid binary values fold into
/// `histogram[bits]` and return true. Always increments `attempts` by 1.
bool LitmusTally(LitmusResult *result, const uint32_t *values, unsigned count);

/// Judges a completed litmus run: passes when @p result names a known test with `attempts > 0`,
/// `bad_values == 0`, no counts in out-of-range outcome slots, the sum of all outcome counts and
/// `bad_values` equals `attempts`, and every forbidden outcome has count 0. Writes a sentence
/// describing the verdict into @p out.
bool LitmusJudge(const LitmusResult *result, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
