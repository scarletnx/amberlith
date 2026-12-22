// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Engine A's display captured and read back, for the DS's video suites (shot.h).

#include "shot.h"

#define SHOT_REG16(address) (*(volatile uint16_t *)(uintptr_t)(address))
#define SHOT_REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))

#define SHOT_DISPCNT SHOT_REG32(0x04000000u)
#define SHOT_VCOUNT SHOT_REG16(0x04000006u)
#define SHOT_CONTROL SHOT_REG32(0x04000064u)
#define SHOT_BRIGHT SHOT_REG16(0x0400006Cu)
#define SHOT_POWCNT1 SHOT_REG16(0x04000304u)
#define SHOT_VRAMCNT(bank) (*(volatile uint8_t *)(uintptr_t)(0x04000240u + (bank)))
#define SHOT_BUSY (1u << 31)
#define SHOT_VRAM_LCDC 0x80u

#define SHOT_BANK 3u

static struct {
    uint32_t dispcnt;
    uint16_t bright;
    uint16_t power;
} g_shot;

void NdsShotOpen(void) {
    g_shot.dispcnt = SHOT_DISPCNT;
    g_shot.bright = SHOT_BRIGHT;
    g_shot.power = SHOT_POWCNT1;
    // BG0CNT to BLDY; the mosaic, the windows and the affine backgrounds between them
    for (uint32_t address = 0x04000008u; address < 0x04000058u; address += 2u) {
        SHOT_REG16(address) = 0;
    }
    SHOT_BRIGHT = 0;
}

void NdsShotClose(void) {
    SHOT_CONTROL = 0;
    SHOT_POWCNT1 = g_shot.power;
    SHOT_BRIGHT = g_shot.bright;
    SHOT_DISPCNT = g_shot.dispcnt;
    NdsShotMapToCpu(0u);
    NdsShotMapToCpu(1u);
    NdsShotMapToCpu(SHOT_BANK);
}

volatile uint16_t *NdsShotBank(uint32_t bank) {
    return (volatile uint16_t *)(uintptr_t)(0x06800000u + bank * 0x20000u);
}

void NdsShotMapToCpu(uint32_t bank) {
    SHOT_VRAMCNT(bank) = SHOT_VRAM_LCDC;
}

bool NdsShotWaitLine(uint32_t line) {
    for (uint32_t i = 0; i < NDSSHOT_READS_MAX; ++i) {
        if (SHOT_VCOUNT == line) {
            return true;
        }
    }
    return false;
}

bool NdsShotWaitVblank(void) {
    return NdsShotWaitLine(NDSCAPTURE_HEIGHT - 1u) && NdsShotWaitLine(NDSCAPTURE_HEIGHT);
}

void NdsShotFill(void) {
    NdsShotMapToCpu(SHOT_BANK);
    volatile uint16_t *const captured = NdsShotBank(SHOT_BANK);
    for (uint32_t i = 0; i < NDSCAPTURE_BANK_DOTS; ++i) {
        captured[i] = NDSCAPTURE_FILL;
    }
}

bool NdsShotTake(const NdsCaptureSetup *setup) {
    SHOT_CONTROL = NdsCaptureControl(setup, SHOT_BANK);
    for (uint32_t i = 0; i < NDSSHOT_READS_MAX; ++i) {
        if ((SHOT_CONTROL & SHOT_BUSY) == 0u) {
            return true;
        }
    }
    SHOT_CONTROL = 0;
    return false;
}

const volatile uint16_t *NdsShotScreen(uint32_t dispcnt) {
    static const NdsCaptureSetup WHOLE = { .size = 3u, .source = NDSCAPTURE_A };
    NdsShotFill();
    if (!NdsShotWaitVblank()) {
        return nullptr;
    }
    SHOT_DISPCNT = dispcnt;
    return NdsShotTake(&WHOLE) ? NdsShotBank(SHOT_BANK) : nullptr;
}
