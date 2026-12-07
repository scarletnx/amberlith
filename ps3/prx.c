// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The PS3's prx suite (docs/families/Kernel.md, docs/PS3.md "What it runs"): a library of the
// firmware's own, loaded as a game loads it. cellSysmodule loads the resolution converter
// (cellResc) and says it is loaded; the library then answers the buffer mode of each output
// resolution and refuses one that names no output; cellSysmodule unloads it and says it is gone. On
// the console the code is the firmware's, /dev_flash/sys/external/libresc.sprx; an emulator that
// runs the firmware's libraries (xspe's mle) answers with the same code, one that has its own
// (HLE) with its own. The answers are the SDK's: CELL_SYSMODULE_LOADED is 0, an unloaded module
// CELL_SYSMODULE_ERROR_UNLOADED (0x80012003), cellResc's buffer modes 1, 2, 4 and 8 for 720x480,
// 720x576, 1280x720 and 1920x1080, and a resolution outside 1 to 5 CELL_RESC_ERROR_BAD_ARGUMENT
// (0x80210304).

#include <ppu-types.h>
#include <rsx/resc.h>
#include <stdbool.h>
#include <stdint.h>
#include <sysmodule/sysmodule.h>
#include <sysutil/video.h>

#include "check.h"
#include "prx.h"
#include "report.h"

static const char *const SUITE = "prx";

/// cellSysmodule's answers to IsLoaded, and cellResc's refusal of an argument
#define PRX_LOADED 0x00000000u
#define PRX_UNLOADED 0x80012003u
#define PRX_RESC_BAD_ARGUMENT 0x80210304u

/// Whether the resolution converter is loaded, for the cases after the first
static bool g_resc_loaded;

static void Load(void) {
    static const char *const NAME = "cellSysmodule loads the resolution converter, and says it is loaded";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const uint32_t load = (uint32_t)sysModuleLoad(SYSMODULE_RESC);
    const uint32_t loaded = (uint32_t)sysModuleIsLoaded(SYSMODULE_RESC);
    g_resc_loaded = load == 0u;
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, load == 0u && loaded == PRX_LOADED,
               "sysModuleLoad returned 0x%08x, then sysModuleIsLoaded 0x%08x (0 for both: loaded)",
               (unsigned)load, (unsigned)loaded);
}

static void BufferModes(void) {
    static const char *const NAME =
        "the resolution converter's buffer mode of each output resolution: 1080, 720, 480 and 576";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    if (!g_resc_loaded) {
        ReportSkip(SUITE, NAME, REPORT_REASON_DEPENDS, "cellSysmodule did not load the resolution converter");
        return;
    }
    static const uint32_t IDS[4] = { VIDEO_RESOLUTION_1080, VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_480,
                                     VIDEO_RESOLUTION_576 };
    static const uint32_t MODES[4] = { RESC_1920x1080, RESC_1280x720, RESC_720x480, RESC_720x576 };
    uint32_t result[4] = { 0 };
    uint32_t mode[4] = { 0 };
    bool same = true;
    for (uint32_t i = 0; i < 4u; ++i) {
        mode[i] = 0xFFFFFFFFu;
        result[i] = (uint32_t)rescVideoResolution2RescBufferMode(IDS[i], &mode[i]);
        same = same && result[i] == 0u && mode[i] == MODES[i];
    }
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, same,
               "1080 gave 0x%08x and mode %u, 720 0x%08x and %u, 480 0x%08x and %u, 576 0x%08x and %u; "
               "0 and modes 8, 4, 1 and 2 asked",
               (unsigned)result[0], (unsigned)mode[0], (unsigned)result[1], (unsigned)mode[1],
               (unsigned)result[2], (unsigned)mode[2], (unsigned)result[3], (unsigned)mode[3]);
}

static void BadResolution(void) {
    static const char *const NAME =
        "the resolution converter refuses resolutions 0 and 6, which name no output";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    if (!g_resc_loaded) {
        ReportSkip(SUITE, NAME, REPORT_REASON_DEPENDS, "cellSysmodule did not load the resolution converter");
        return;
    }
    uint32_t mode = 0xFFFFFFFFu;
    const uint32_t zero = (uint32_t)rescVideoResolution2RescBufferMode(0u, &mode);
    const uint32_t six = (uint32_t)rescVideoResolution2RescBufferMode(6u, &mode);
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, zero == PRX_RESC_BAD_ARGUMENT && six == PRX_RESC_BAD_ARGUMENT,
               "resolution 0 gave 0x%08x, 6 gave 0x%08x; CELL_RESC_ERROR_BAD_ARGUMENT, 0x%08x, asked for both",
               (unsigned)zero, (unsigned)six, PRX_RESC_BAD_ARGUMENT);
}

static void Unload(void) {
    static const char *const NAME = "cellSysmodule unloads the resolution converter, and says it is gone";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    if (!g_resc_loaded) {
        ReportSkip(SUITE, NAME, REPORT_REASON_DEPENDS, "cellSysmodule did not load the resolution converter");
        return;
    }
    const uint32_t unload = (uint32_t)sysModuleUnload(SYSMODULE_RESC);
    const uint32_t loaded = (uint32_t)sysModuleIsLoaded(SYSMODULE_RESC);
    g_resc_loaded = false;
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, unload == 0u && loaded == PRX_UNLOADED,
               "sysModuleUnload returned 0x%08x, then sysModuleIsLoaded 0x%08x "
               "(0, then CELL_SYSMODULE_ERROR_UNLOADED, 0x%08x)",
               (unsigned)unload, (unsigned)loaded, PRX_UNLOADED);
}

void RunPs3Prx(void) {
    g_resc_loaded = false;
    Load();
    BufferModes();
    BadResolution();
    Unload();
}
