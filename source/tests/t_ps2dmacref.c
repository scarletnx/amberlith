// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../ps2dmacref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static bool StartsWith(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

void RunReferencePs2Dmac(void) {
    const Ps2DmacCpcondObserved good = {
        .d_ctrl_dmae = 1u,
        .cpcond_none = 1u,
        .cpcond_selected_clear = 0u,
        .cpcond_selected_done = 1u,
        .cpcond_both_one_clear = 0u,
        .chcr_str_held = 1u,
        .cpcond_held = 0u,
        .chcr_str_released = 0u,
        .cpcond_released = 1u,
    };
    char said[160];
    const bool ok = Ps2JudgeDmacCpcond(&good, said, sizeof(said));
    CHECK_TRUE(SUITE, "ps2dmac: CPCOND0 and D_ENABLEW judge accepts EE hardware states",
               CHECK_NONE, ok && StartsWith(said, "DMAC CPCOND0"),
               "good DMAC observation gave ok=%d (%s)", (int)ok, said);

    Ps2DmacCpcondObserved no_dmae = good;
    no_dmae.d_ctrl_dmae = 0u;
    const bool dmae_refused = !Ps2JudgeDmacCpcond(&no_dmae, said, sizeof(said)) &&
                              StartsWith(said, "D_CTRL.DMAE");

    Ps2DmacCpcondObserved bad_none = good;
    bad_none.cpcond_none = 0u;
    const bool none_refused = !Ps2JudgeDmacCpcond(&bad_none, said, sizeof(said)) &&
                              StartsWith(said, "CPCOND0 with no channel");

    Ps2DmacCpcondObserved bad_sel = good;
    bad_sel.cpcond_selected_clear = 1u;
    const bool sel_refused = !Ps2JudgeDmacCpcond(&bad_sel, said, sizeof(said)) &&
                             StartsWith(said, "CPCOND0 with VIF0 selected");

    Ps2DmacCpcondObserved bad_both = good;
    bad_both.cpcond_both_one_clear = 1u;
    const bool both_refused = !Ps2JudgeDmacCpcond(&bad_both, said, sizeof(said)) &&
                              StartsWith(said, "CPCOND0 with VIF0 and VIF1");

    Ps2DmacCpcondObserved bad_held = good;
    bad_held.chcr_str_held = 0u;
    const bool held_refused = !Ps2JudgeDmacCpcond(&bad_held, said, sizeof(said)) &&
                              StartsWith(said, "while held by D_ENABLEW.CPND");

    Ps2DmacCpcondObserved bad_rel = good;
    bad_rel.cpcond_released = 0u;
    const bool rel_refused = !Ps2JudgeDmacCpcond(&bad_rel, said, sizeof(said)) &&
                             StartsWith(said, "after D_ENABLEW.CPND cleared");

    CHECK_TRUE(SUITE, "ps2dmac: CPCOND0 judge refuses missing DMAE, wrong mask logic, or broken CPND hold",
               CHECK_NONE,
               dmae_refused && none_refused && sel_refused && both_refused && held_refused && rel_refused,
               "refusals dmae=%d none=%d sel=%d both=%d held=%d rel=%d",
               (int)dmae_refused, (int)none_refused, (int)sel_refused,
               (int)both_refused, (int)held_refused, (int)rel_refused);
}
