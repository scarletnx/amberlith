// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// The cores a run's work is spread over (docs/ModeFile.md, `deterministic`).
///
/// A program on these machines runs on several cores at once, so a case's work does too: by
/// default every case runs on every core its frontend names, and its line is held to the same
/// answer as on one, so threads that give another answer fail it. The mode word `deterministic`
/// asks for one thread of one core, for a run that must repeat exactly: the work is then done on
/// the run's own thread, part after part, and a case whose question is a second thread or another
/// processor skips itself as asked. No libnx here, so the host build checks the split.

/// The most parts a piece of work is spread over: what keeps a part's state has this many.
#define CORES_MAX 4u

/// What a run spreads its work over: @p machine, the threads the frontend's machine runs at once
/// for its program, a core's hardware threads counted each, nought or one for a frontend that
/// spreads nothing; and @p deterministic, the mode word, which makes it one whatever the machine.
/// Past CORES_MAX the count is CORES_MAX. Before any call a run has one thread.
void CoresAsk(uint32_t machine, bool deterministic);

/// How many parts a case spreads its work over, from 1 to CORES_MAX.
uint32_t CoresCount(void);

/// Whether the run was asked for one thread of one core: a case that needs a second one skips.
bool CoresDeterministic(void);

/// What a part of the work is: @p part from 0, and what the caller handed over.
typedef void (*CoresWork)(uint32_t part, void *context);

/// Does @p work for each part from 0 to @p parts - 1, at most CORES_MAX: part 0 on the caller's
/// thread and each other on a thread of its own, started before part 0 and ended when this
/// returns. A part whose thread does not start is done on the caller's thread after part 0, and
/// the report says once a run what pthread_create answered. Returns how many parts had a thread of
/// their own, parts - 1 when all did.
uint32_t CoresRun(uint32_t parts, CoresWork work, void *context);

#ifdef __cplusplus
}
#endif
