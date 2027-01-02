// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../litmusref.h"
#include "../report.h"
#include "tests.h"

// The memory-ordering litmus judges against histograms worked out by hand from herd7's
// aarch64.cat / C11 happens-before rules: every allowed outcome passes and every forbidden
// outcome, bad read or accounting mismatch is refused.

static const char *const SUITE = "reference";

static void CheckLitmusSpecs(void) {
    const bool names = strcmp(LitmusTestName(LITMUS_SB), "sb") == 0 &&
                       strcmp(LitmusTestName(LITMUS_MP), "mp") == 0 &&
                       strcmp(LitmusTestName(LITMUS_MP_REL_ACQ), "mp_rel_acq") == 0 &&
                       strcmp(LitmusTestName(LITMUS_MP_HALF), "mp_half") == 0 &&
                       strcmp(LitmusTestName(LITMUS_WRC), "wrc") == 0 &&
                       strcmp(LitmusTestName(LITMUS_SPIN), "spin") == 0 &&
                       strcmp(LitmusTestName(LITMUS_TEST_COUNT), "unknown") == 0;
    const bool readers = LitmusReaders(LITMUS_SB) == 2u && LitmusReaders(LITMUS_MP) == 2u &&
                         LitmusReaders(LITMUS_MP_REL_ACQ) == 2u &&
                         LitmusReaders(LITMUS_MP_HALF) == 2u && LitmusReaders(LITMUS_WRC) == 3u &&
                         LitmusReaders(LITMUS_SPIN) == 1u &&
                         LitmusReaders(LITMUS_TEST_COUNT) == 0u;
    const bool masks = LitmusForbiddenMask(LITMUS_SB) == (1u << 0u) &&
                       LitmusForbiddenMask(LITMUS_MP) == (1u << 1u) &&
                       LitmusForbiddenMask(LITMUS_MP_REL_ACQ) == (1u << 1u) &&
                       LitmusForbiddenMask(LITMUS_MP_HALF) == (1u << 1u) &&
                       LitmusForbiddenMask(LITMUS_WRC) == (1u << 3u) &&
                       LitmusForbiddenMask(LITMUS_SPIN) == (1u << 0u) &&
                       LitmusForbiddenMask(LITMUS_TEST_COUNT) == 0u;
    CHECK_TRUE(SUITE, "litmus: specs name the six tests, their reader counts and forbidden masks",
               CHECK_NONE, names && readers && masks, "names %d, readers %d, masks %d", names,
               readers, masks);
}

static void CheckLitmusTallyAndJudge(void) {
    char said[192];

    // Store buffering: allowed outcomes 0x1, 0x2, 0x3 pass; forbidden 0x0 fails.
    LitmusResult sb = { .test = LITMUS_SB };
    const uint32_t v01[2] = { 1u, 0u };
    const uint32_t v10[2] = { 0u, 1u };
    const uint32_t v11[2] = { 1u, 1u };
    const uint32_t v00[2] = { 0u, 0u };
    const bool sb_tally = LitmusTally(&sb, v01, 2u) && LitmusTally(&sb, v10, 2u) &&
                          LitmusTally(&sb, v11, 2u);
    const bool sb_pass = sb_tally && LitmusJudge(&sb, said, sizeof(said)) &&
                         strstr(said, "sb: 0 forbidden in 3 attempts") == said;
    LitmusTally(&sb, v00, 2u);
    const bool sb_fail = !LitmusJudge(&sb, said, sizeof(said)) &&
                         strstr(said, "sb observed forbidden outcome 0x0 1 time(s)") == said;

    // Message passing (all three variants): 0x0, 0x2, 0x3 pass; forbidden 0x1 fails.
    LitmusResult mp = { .test = LITMUS_MP_HALF };
    LitmusTally(&mp, v00, 2u);
    LitmusTally(&mp, v10, 2u);
    LitmusTally(&mp, v11, 2u);
    const bool mp_pass = LitmusJudge(&mp, said, sizeof(said)) &&
                         strstr(said, "mp_half: 0 forbidden in 3 attempts") == said;
    LitmusTally(&mp, v01, 2u);
    const bool mp_fail = !LitmusJudge(&mp, said, sizeof(said)) &&
                         strstr(said, "mp_half observed forbidden outcome 0x1 1 time(s)") == said;

    // Weak read coherence (3 threads): 0b011 (0x3) is forbidden; 0b111 (0x7) is allowed.
    LitmusResult wrc = { .test = LITMUS_WRC };
    const uint32_t w_ok[3] = { 1u, 1u, 1u };
    const uint32_t w_bad[3] = { 1u, 1u, 0u };
    LitmusTally(&wrc, w_ok, 3u);
    const bool wrc_pass = LitmusJudge(&wrc, said, sizeof(said)) &&
                          strstr(said, "wrc: 0 forbidden in 1 attempts") == said;
    LitmusTally(&wrc, w_bad, 3u);
    const bool wrc_fail = !LitmusJudge(&wrc, said, sizeof(said)) &&
                          strstr(said, "wrc observed forbidden outcome 0x3 1 time(s)") == said;

    // Spin visibility: 1 passes; 0 fails.
    LitmusResult spin = { .test = LITMUS_SPIN };
    const uint32_t s1[1] = { 1u };
    const uint32_t s0[1] = { 0u };
    LitmusTally(&spin, s1, 1u);
    const bool spin_pass = LitmusJudge(&spin, said, sizeof(said)) &&
                           strstr(said, "spin: 0 forbidden in 1 attempts") == said;
    LitmusTally(&spin, s0, 1u);
    const bool spin_fail = !LitmusJudge(&spin, said, sizeof(said)) &&
                           strstr(said, "spin observed forbidden outcome 0x0 1 time(s)") == said;

    CHECK_TRUE(SUITE,
               "litmus: judge accepts allowed histograms and refuses each test's forbidden outcome",
               CHECK_NONE,
               sb_pass && sb_fail && mp_pass && mp_fail && wrc_pass && wrc_fail && spin_pass &&
                   spin_fail,
               "sb(%d,%d) mp(%d,%d) wrc(%d,%d) spin(%d,%d); last \"%s\"", sb_pass, sb_fail,
               mp_pass, mp_fail, wrc_pass, wrc_fail, spin_pass, spin_fail, said);
}

static void CheckLitmusRejectsMalformed(void) {
    char said[192];

    // Bad read outside {0, 1}.
    LitmusResult bad = { .test = LITMUS_MP };
    const uint32_t junk[2] = { 2u, 0u };
    const bool tally_bad = !LitmusTally(&bad, junk, 2u) && bad.bad_values == 1u &&
                           bad.attempts == 1u;
    const bool judge_bad = !LitmusJudge(&bad, said, sizeof(said)) &&
                           strstr(said, "mp saw 1 bad read(s)") == said;

    // Zero attempts.
    LitmusResult empty = { .test = LITMUS_SB };
    const bool judge_empty = !LitmusJudge(&empty, said, sizeof(said)) &&
                             strstr(said, "sb recorded 0 attempts") == said;

    // Sum mismatch.
    LitmusResult mismatch = { .test = LITMUS_MP_REL_ACQ, .attempts = 5u };
    mismatch.histogram[0] = 3u;
    const bool judge_mismatch = !LitmusJudge(&mismatch, said, sizeof(said)) &&
                                strstr(said, "mp_rel_acq outcome sum 3 does not equal 5 attempts") ==
                                    said;

    // Out-of-range outcome slot populated.
    LitmusResult range = { .test = LITMUS_SB, .attempts = 2u };
    range.histogram[3] = 1u;
    range.histogram[5] = 1u;
    const bool judge_range = !LitmusJudge(&range, said, sizeof(said)) &&
                             strstr(said, "sb has 1 count(s) in out-of-range outcome 0x5") == said;

    // Unknown test id.
    LitmusResult unknown = { .test = LITMUS_TEST_COUNT, .attempts = 1u };
    const bool judge_unknown = !LitmusJudge(&unknown, said, sizeof(said)) &&
                               strstr(said, "unknown litmus test id") == said;

    CHECK_TRUE(SUITE,
               "litmus: judge refuses bad reads, zero attempts, count mismatches and out-of-range "
               "outcomes",
               CHECK_NONE,
               tally_bad && judge_bad && judge_empty && judge_mismatch && judge_range &&
                   judge_unknown,
               "bad(%d,%d) empty %d mismatch %d range %d unknown %d; last \"%s\"", tally_bad,
               judge_bad, judge_empty, judge_mismatch, judge_range, judge_unknown, said);
}

void RunReferenceLitmus(void) {
    CheckLitmusSpecs();
    CheckLitmusTallyAndJudge();
    CheckLitmusRejectsMalformed();
}
