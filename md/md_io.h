// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_MD_IO_H
#define AMBERLITH_MD_IO_H

#include <stdint.h>

#define VDP_DATA    (*(volatile uint16_t *)0xC00000)
#define VDP_CTRL    (*(volatile uint16_t *)0xC00004)
#define VDP_CTRL32  (*(volatile uint32_t *)0xC00004)
#define VDP_HV      (*(volatile uint16_t *)0xC00008)
#define PSG_PORT    (*(volatile uint8_t  *)0xC00011)

#define IO_VERSION  (*(volatile uint8_t  *)0xA10001)
#define IO_DATA1    (*(volatile uint8_t  *)0xA10003)
#define IO_DATA2    (*(volatile uint8_t  *)0xA10005)
#define IO_CTRL1    (*(volatile uint8_t  *)0xA10009)
#define IO_CTRL2    (*(volatile uint8_t  *)0xA1000B)

#define Z80_BUSREQ  (*(volatile uint16_t *)0xA11100)
#define Z80_RESET   (*(volatile uint16_t *)0xA11200)
#define Z80_RAM     ((volatile uint8_t   *)0xA00000)
#define YM_ADDR0    (*(volatile uint8_t  *)0xA04000)
#define YM_DATA0    (*(volatile uint8_t  *)0xA04001)
#define YM_ADDR1    (*(volatile uint8_t  *)0xA04002)
#define YM_DATA1    (*(volatile uint8_t  *)0xA04003)

#define SRAM_CTRL   (*(volatile uint8_t  *)0xA130F1)
#define SRAM_BASE   ((volatile uint8_t   *)0x200001)

extern volatile uint32_t g_vint_count;
extern volatile uint32_t g_hint_count;
extern volatile uint32_t g_trap0_count;

static inline void VdpReg(uint8_t r, uint8_t v) {
    VDP_CTRL = (uint16_t)(0x8000u | ((uint16_t)r << 8) | v);
}

static inline void VdpCmd(uint8_t code, uint16_t addr) {
    VDP_CTRL = (uint16_t)((((uint16_t)(code & 3u)) << 14) | (addr & 0x3FFFu));
    VDP_CTRL = (uint16_t)((((uint16_t)(code & 0x3Cu)) << 2) | (addr >> 14));
}

void MdLogLine(const char *s);
void MdCheck(const char *suite, const char *name, int pass, uint32_t got, uint32_t want);
void MdReportSummary(void);
uint32_t MdPassed(void);
uint32_t MdFailed(void);

void RunMdCpu(void);
void RunMdVdp(void);
void RunMdZ80(void);
void RunMdSound(void);
void RunMdIo(void);

#endif
