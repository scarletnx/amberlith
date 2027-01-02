// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The DS's geometry suite (docs/families/Graphics.md#ndsgeom): each scene is a list of the geometry
// engine's commands, sent to an engine put back to identity matrices, empty stacks and no polygon,
// and what its registers hold once it is idle is judged against source/ndsgeomref.c's model. The
// registers are GBATEK's.

#include "geometry.h"

#include <nds.h>
#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "ndsgeomref.h"
#include "ndsgxfiforef.h"
#include "report.h"
#include "shot.h"

#define GEOM_REG16(address) (*(volatile uint16_t *)(uintptr_t)(address))
#define GEOM_REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))

#define GEOM_DISP3DCNT GEOM_REG16(0x04000060u)
#define GEOM_POWCNT1 GEOM_REG16(0x04000304u)
#define GEOM_FIFO GEOM_REG32(0x04000400u)
// Command @p id at its own address
#define GEOM_COMMAND(id) GEOM_REG32(0x04000400u + (id) * 4u)
#define GEOM_STATUS GEOM_REG32(0x04000600u)
#define GEOM_COUNTS GEOM_REG32(0x04000604u)
#define GEOM_POSITION(i) GEOM_REG32(0x04000620u + (i) * 4u)
#define GEOM_DIRECTION(i) GEOM_REG16(0x04000630u + (i) * 2u)
#define GEOM_CLIP(i) GEOM_REG32(0x04000640u + (i) * 4u)
#define GEOM_VECTOR(i) GEOM_REG32(0x04000680u + (i) * 4u)

// GXSTAT: a test, a stack command or any command under way; the FIFO under half; the error flag;
// the FIFO's interrupt, the only bits a write sets
#define GEOM_STATUS_BUSY ((1u << 0) | (1u << 14) | (1u << 27))
#define GEOM_STATUS_UNDER_HALF (1u << 25)
#define GEOM_STATUS_ERROR (1u << 15)
#define GEOM_STATUS_INTERRUPT (3u << 30)

#define COMMAND_MODE 0x10u
#define COMMAND_PUSH 0x11u
#define COMMAND_POP 0x12u
#define COMMAND_IDENTITY 0x15u
#define COMMAND_POLYGON_ATTR 0x29u
#define COMMAND_VIEWPORT 0x60u
#define MODE_POSITION 1u

// Rendering and geometry engine
#define POWER_3D ((1u << 2) | (1u << 3))
// DISP3DCNT's two flags that writing 1 clears
#define DISP3D_FLAGS (3u << 12)
#define GEOM_SCREEN ((255u << 16) | (191u << 24))
// The reads in a row that find no busy bit before the engine counts as idle
#define IDLE_READS 8u

static const char *const SUITE = "ndsgeom";

static struct {
    uint16_t power;
    uint16_t disp3d;
    // The engine never went idle: nothing more is sent, as a full FIFO stops the processor
    bool stuck;
} g_geometry;

/// Waits until the engine is idle; false when it never is, and from then on.
static bool Idle(void) {
    uint32_t idle = 0;
    for (uint32_t i = 0; !g_geometry.stuck && i < NDSSHOT_READS_MAX; ++i) {
        idle = (GEOM_STATUS & GEOM_STATUS_BUSY) == 0u ? idle + 1u : 0u;
        if (idle == IDLE_READS) {
            return true;
        }
    }
    g_geometry.stuck = true;
    return false;
}

/// Waits until the FIFO is less than half full, with room for any group of commands.
static bool Room(void) {
    for (uint32_t i = 0; !g_geometry.stuck && i < NDSSHOT_READS_MAX; ++i) {
        if ((GEOM_STATUS & GEOM_STATUS_UNDER_HALF) != 0u) {
            return true;
        }
    }
    g_geometry.stuck = true;
    return false;
}

/// Clears the error flag, and the projection stack's pointer with it.
static bool Acknowledge(void) {
    if (!Idle()) {
        return false;
    }
    GEOM_STATUS = (GEOM_STATUS & GEOM_STATUS_INTERRUPT) | GEOM_STATUS_ERROR;
    return true;
}

/// Hands the polygons over and waits for the V-Blank that takes them.
static bool Swap(void) {
    GEOM_COMMAND(NDSGEOM_SWAP) = 0;
    if (!NdsShotWaitVblank()) {
        g_geometry.stuck = true;
    }
    return Idle();
}

/// Takes both stacks' pointers back to 0. GXSTAT has five of the position stack's six bits, so once
/// they are 0 a push says whether the sixth was set: it lands in an entry that is not valid.
static bool EmptyStacks(void) {
    if (!Acknowledge()) {
        return false;
    }
    GEOM_COMMAND(COMMAND_MODE) = MODE_POSITION;
    const uint32_t level = (GEOM_STATUS >> 8) & 31u;
    if (level != 0u) {
        GEOM_COMMAND(COMMAND_POP) = level;
    }
    if (!Acknowledge()) {
        return false;
    }
    GEOM_COMMAND(COMMAND_PUSH) = 0;
    if (!Idle()) {
        return false;
    }
    if ((GEOM_STATUS & GEOM_STATUS_ERROR) != 0u) {
        // From 33 to 1, by way of 2
        GEOM_COMMAND(COMMAND_POP) = 31u;
        GEOM_COMMAND(COMMAND_POP) = 1u;
    }
    GEOM_COMMAND(COMMAND_POP) = 1u;
    return Acknowledge();
}

/// An engine as every scene starts from: empty stacks, identity matrices, mode 2, no polygon.
static bool Reset(void) {
    if (!EmptyStacks()) {
        return false;
    }
    static const uint8_t MODES[] = { 3u, 0u, 2u };
    for (uint32_t i = 0; i < sizeof(MODES); ++i) {
        GEOM_COMMAND(COMMAND_MODE) = MODES[i];
        GEOM_COMMAND(COMMAND_IDENTITY) = 0;
    }
    GEOM_COMMAND(COMMAND_POLYGON_ATTR) = 0;
    GEOM_COMMAND(COMMAND_VIEWPORT) = GEOM_SCREEN;
    return Swap();
}

/// Sends one command by its own address.
static bool SendCommand(const NdsGeomCommand *command) {
    if (command->id == NDSGEOM_ACKNOWLEDGE) {
        return Acknowledge();
    }
    if (command->id == NDSGEOM_SWAP) {
        return Swap();
    }
    if (command->params == 0u) {
        GEOM_COMMAND(command->id) = 0;
    }
    for (uint32_t i = 0; i < command->params; ++i) {
        GEOM_COMMAND(command->id) = command->param[i];
    }
    return true;
}

/// Sends the scene's list by its path, waiting for room in the FIFO when @p waits.
static bool Send(const NdsGeomScene *scene, bool waits) {
    NdsGeomWalk walk = { .list = scene->list };
    if (scene->path == NDSGEOM_ADDRESSES) {
        NdsGeomCommand command;
        while (NdsGeomNext(&walk, &command)) {
            if ((waits && !Room()) || !SendCommand(&command)) {
                return false;
            }
        }
        return true;
    }
    uint32_t words[NDSGEOM_GROUP_WORDS];
    for (;;) {
        const uint32_t count = NdsGeomGroup(&walk, scene->path == NDSGEOM_PACKED, words);
        if (count == 0u) {
            return true;
        }
        if (waits && !Room()) {
            return false;
        }
        for (uint32_t i = 0; i < count; ++i) {
            GEOM_FIFO = words[i];
        }
    }
}

/// Sends the list behind a swap at the start of a frame, so all of it waits for V-Blank, and reads
/// GXSTAT there. The list fits in the FIFO, so no write of it stops the processor.
static bool SendHalted(const NdsGeomScene *scene, uint32_t *halted) {
    // No interrupt between the swap and the read, so they are in one frame
    const uint32_t ime = REG_IME;
    REG_IME = 0;
    const bool came = NdsShotWaitLine(1u);
    if (came) {
        GEOM_COMMAND(NDSGEOM_SWAP) = 0;
        (void)Send(scene, false);
        *halted = GEOM_STATUS;
    }
    REG_IME = ime;
    return came && NdsShotWaitVblank();
}

static void Read(NdsGeomSeen *seen) {
    for (uint32_t i = 0; i < 16u; ++i) {
        seen->clip[i] = (int32_t)GEOM_CLIP(i);
    }
    for (uint32_t i = 0; i < 9u; ++i) {
        seen->vector[i] = (int32_t)GEOM_VECTOR(i);
    }
    for (uint32_t i = 0; i < 4u; ++i) {
        seen->position[i] = (int32_t)GEOM_POSITION(i);
    }
    for (uint32_t i = 0; i < 3u; ++i) {
        seen->direction[i] = GEOM_DIRECTION(i);
    }
    seen->counts = GEOM_COUNTS;
    seen->status = GEOM_STATUS;
}

static bool Scene(const NdsGeomScene *scene, char *said, size_t said_size) {
    NdsGeomSeen seen = {0};
    const bool halted = (scene->judges & NDSGEOM_HALTED) != 0u;
    if (!Reset() || !(halted ? SendHalted(scene, &seen.halted) : Send(scene, true)) || !Idle()) {
        snprintf(said, said_size,
                 "the geometry engine stayed busy, or a line never came: GXSTAT 0x%08lx",
                 (unsigned long)GEOM_STATUS);
        return false;
    }
    Read(&seen);
    return NdsGeomJudge(scene, &seen, said, said_size);
}

/// The case whose scenes start at @p first and end before @p end.
static void Case(uint32_t first, uint32_t end) {
    const char *const name = NDSGEOM_SCENES[first].name;
    if (!ReportStart(SUITE, name)) {
        return;
    }
    if (g_geometry.stuck) {
        ReportSkip(SUITE, name, REPORT_REASON_DEPENDS,
                   "the geometry engine never went idle in a case before this one");
        return;
    }
    char said[192] = "no scene ran";
    char detail[224];
    bool passed = true;
    uint32_t at = first;
    for (; passed && at < end; ++at) {
        passed = Scene(&NDSGEOM_SCENES[at], said, sizeof(said));
    }
    snprintf(detail, sizeof(detail), "list %lu of %lu: %s", (unsigned long)(at - first),
             (unsigned long)(end - first), said);
    CHECK_TRUE(SUITE, name, CHECK_EXACT, passed, "%s", detail);
}

static void FifoStatusAndDisplaySwap(void) {
    static const char *const NAME =
        "GXSTAT IRQ mode bits 30-31 and empty/under-half flags read back on an idle FIFO, and POWCNT1 bit 15 toggles";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    if (g_geometry.stuck || !Idle()) {
        ReportSkip(SUITE, NAME, REPORT_REASON_DEPENDS,
                   "the geometry engine never went idle before the FIFO status probe");
        return;
    }
    const uint32_t saved_irq = GEOM_STATUS & GEOM_STATUS_INTERRUPT;
    const uint16_t saved_pow = GEOM_POWCNT1;
    NdsGxFifoObserved obs = { 0 };

    GEOM_STATUS = 0u << NDS_GXSTAT_IRQ_SHIFT;
    obs.gxstat_irq_never = GEOM_STATUS;
    GEOM_STATUS = 1u << NDS_GXSTAT_IRQ_SHIFT;
    obs.gxstat_irq_under_half = GEOM_STATUS;
    GEOM_STATUS = 2u << NDS_GXSTAT_IRQ_SHIFT;
    obs.gxstat_irq_empty = GEOM_STATUS;
    GEOM_STATUS = saved_irq;

    GEOM_POWCNT1 = (uint16_t)(saved_pow | NDS_POWCNT1_DISPLAY_SWAP);
    obs.powcnt1_a_top = GEOM_POWCNT1;
    GEOM_POWCNT1 = (uint16_t)(saved_pow & (uint16_t)~NDS_POWCNT1_DISPLAY_SWAP);
    obs.powcnt1_a_bottom = GEOM_POWCNT1;
    GEOM_POWCNT1 = saved_pow;

    char said[160];
    const bool ok = NdsJudgeGxFifoStatus(&obs, said, sizeof(said));
    CHECK_TRUE(SUITE, NAME, CHECK_EXACT, ok, "%s", said);
}

void RunNdsGeometry(void) {
    g_geometry.stuck = false;
    g_geometry.power = GEOM_POWCNT1;
    g_geometry.disp3d = GEOM_DISP3DCNT;
    GEOM_POWCNT1 = (uint16_t)(g_geometry.power | POWER_3D);
    // GBATEK asks for one swap once the engines have power
    (void)Swap();
    for (uint32_t first = 0; first < NDSGEOM_SCENE_COUNT;) {
        uint32_t end = first + 1u;
        while (end < NDSGEOM_SCENE_COUNT && NDSGEOM_SCENES[end].name == nullptr) {
            ++end;
        }
        Case(first, end);
        first = end;
    }
    FifoStatusAndDisplaySwap();
    // The matrices and stacks as at a start, and no polygon in either buffer; what they were before
    // cannot be read
    if (Reset()) {
        (void)Swap();
    }
    // The flags 2048 triangles in one place may have raised, if they were clear before
    const uint32_t raised = GEOM_DISP3DCNT & ~(uint32_t)g_geometry.disp3d & DISP3D_FLAGS;
    GEOM_DISP3DCNT = (uint16_t)((g_geometry.disp3d & ~DISP3D_FLAGS) | raised);
    GEOM_POWCNT1 = g_geometry.power;
}
