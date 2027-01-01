// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast SH-4 / Holly / PowerVR2 / AICA / Maple / GD-ROM hardware registers,
// exception counters, and Amberlith JSONL reporter interface.

#ifndef AMBERLITH_DC_IO_H
#define AMBERLITH_DC_IO_H

#include <stddef.h>
#include <stdint.h>

/* ---- SH-4 P4 on-chip registers ---------------------------------------------------------------- */

#define SH4_PTEH        (*(volatile uint32_t *)0xFF000000u)
#define SH4_PTEL        (*(volatile uint32_t *)0xFF000004u)
#define SH4_TTB         (*(volatile uint32_t *)0xFF000008u)
#define SH4_TEA         (*(volatile uint32_t *)0xFF00000Cu)
#define SH4_MMUCR       (*(volatile uint32_t *)0xFF000010u)
#define SH4_CCR         (*(volatile uint32_t *)0xFF00001Cu)
#define SH4_TRA         (*(volatile uint32_t *)0xFF000020u)
#define SH4_EXPEVT      (*(volatile uint32_t *)0xFF000024u)
#define SH4_INTEVT      (*(volatile uint32_t *)0xFF000028u)
#define SH4_QACR0       (*(volatile uint32_t *)0xFF000038u)
#define SH4_QACR1       (*(volatile uint32_t *)0xFF00003Cu)

#define SH4_UTLB_ADDR(n) (*(volatile uint32_t *)(0xF6000000u + ((uint32_t)(n) << 8)))
#define SH4_UTLB_DATA(n) (*(volatile uint32_t *)(0xF7000000u + ((uint32_t)(n) << 8)))

#define SH4_SQ_BASE     0xE0000000u

/* TMU (Timer Unit) */
#define SH4_TMU_TOCR    (*(volatile uint8_t  *)0xFFD80000u)
#define SH4_TMU_TSTR    (*(volatile uint8_t  *)0xFFD80004u)
#define SH4_TMU_TCOR0   (*(volatile uint32_t *)0xFFD80008u)
#define SH4_TMU_TCNT0   (*(volatile uint32_t *)0xFFD8000Cu)
#define SH4_TMU_TCR0    (*(volatile uint16_t *)0xFFD80010u)

/* SCIF (Serial Communication Interface with FIFO) */
#define SH4_SCSMR2      (*(volatile uint16_t *)0xFFE80000u)
#define SH4_SCBRR2      (*(volatile uint8_t  *)0xFFE80004u)
#define SH4_SCSCR2      (*(volatile uint16_t *)0xFFE80008u)
#define SH4_SCFTDR2     (*(volatile uint8_t  *)0xFFE8000Cu)
#define SH4_SCFSR2      (*(volatile uint16_t *)0xFFE80010u)
#define SH4_SCFRDR2     (*(volatile uint8_t  *)0xFFE80014u)
#define SH4_SCFCR2      (*(volatile uint16_t *)0xFFE80018u)
#define SH4_SCFDR2      (*(volatile uint16_t *)0xFFE8001Cu)
#define SH4_SCSPTR2     (*(volatile uint16_t *)0xFFE80020u)
#define SH4_SCLSR2      (*(volatile uint16_t *)0xFFE80024u)

/* ---- Holly System Bus (SB) registers ---------------------------------------------------------- */

#define SB_FFST         (*(volatile uint32_t *)0xA05F688Cu)
#define SB_ISTNRM       (*(volatile uint32_t *)0xA05F6900u)
#define SB_ISTEXT       (*(volatile uint32_t *)0xA05F6904u)
#define SB_ISTERR       (*(volatile uint32_t *)0xA05F6908u)

#define SB_ISTNRM_PVR_DONE      (1u << 2)
#define SB_ISTNRM_VBLANK_IN     (1u << 3)
#define SB_ISTNRM_VBLANK_OUT    (1u << 4)
#define SB_ISTNRM_TA_OPAQUE     (1u << 7)
#define SB_ISTNRM_MAPLE_DMA     (1u << 12)
#define SB_ISTNRM_GDROM_DMA     (1u << 14)

/* ---- PowerVR2 CLX2 (PVR / TA / SPG) ----------------------------------------------------------- */

#define PVR_ID              (*(volatile uint32_t *)0xA05F8000u)
#define PVR_REV             (*(volatile uint32_t *)0xA05F8004u)
#define PVR_SOFTRESET       (*(volatile uint32_t *)0xA05F8008u)
#define PVR_STARTRENDER     (*(volatile uint32_t *)0xA05F8014u)
#define PVR_VO_BORDER_COL   (*(volatile uint32_t *)0xA05F8040u)
#define PVR_FB_R_CTRL       (*(volatile uint32_t *)0xA05F8044u)
#define PVR_FB_W_CTRL       (*(volatile uint32_t *)0xA05F8048u)
#define PVR_FB_W_LINESTRIDE (*(volatile uint32_t *)0xA05F804Cu)
#define PVR_FB_R_SOF1       (*(volatile uint32_t *)0xA05F8050u)
#define PVR_FB_R_SOF2       (*(volatile uint32_t *)0xA05F8054u)
#define PVR_FB_R_SIZE       (*(volatile uint32_t *)0xA05F805Cu)
#define PVR_SPG_HBLANK_INT  (*(volatile uint32_t *)0xA05F80C8u)
#define PVR_SPG_VBLANK_INT  (*(volatile uint32_t *)0xA05F80CCu)
#define PVR_SPG_CONTROL     (*(volatile uint32_t *)0xA05F80D0u)
#define PVR_SPG_HBLANK      (*(volatile uint32_t *)0xA05F80D4u)
#define PVR_SPG_LOAD        (*(volatile uint32_t *)0xA05F80D8u)
#define PVR_SPG_VBLANK      (*(volatile uint32_t *)0xA05F80DCu)
#define PVR_SPG_WIDTH       (*(volatile uint32_t *)0xA05F80E0u)
#define PVR_VO_CONTROL      (*(volatile uint32_t *)0xA05F80E8u)
#define PVR_VO_STARTX       (*(volatile uint32_t *)0xA05F80ECu)
#define PVR_VO_STARTY       (*(volatile uint32_t *)0xA05F80F0u)
#define PVR_SPG_STATUS      (*(volatile uint32_t *)0xA05F810Cu)

#define PVR_TA_OL_BASE      (*(volatile uint32_t *)0xA05F8124u)
#define PVR_TA_ISP_BASE     (*(volatile uint32_t *)0xA05F8128u)
#define PVR_TA_OL_LIMIT     (*(volatile uint32_t *)0xA05F812Cu)
#define PVR_TA_ISP_LIMIT    (*(volatile uint32_t *)0xA05F8130u)
#define PVR_TA_NEXT_OPB     (*(volatile uint32_t *)0xA05F8134u)
#define PVR_TA_GLOB_TILE    (*(volatile uint32_t *)0xA05F813Cu)
#define PVR_TA_ALLOC_CTRL    (*(volatile uint32_t *)0xA05F8140u)
#define PVR_TA_LIST_INIT     (*(volatile uint32_t *)0xA05F8144u)
#define PVR_TA_NEXT_OPB_INIT (*(volatile uint32_t *)0xA05F8164u)

#define PVR_FOG_TABLE       ((volatile uint32_t *)0xA05F8200u)
#define PVR_PALETTE_RAM     ((volatile uint32_t *)0xA05F9000u)
#define PVR_VRAM32          ((volatile uint32_t *)0xA4000000u)
#define PVR_VRAM64          ((volatile uint32_t *)0xA5000000u)
#define PVR_TA_FIFO_PHYS    0x10000000u

/* ---- AICA Sound Processor & RTC --------------------------------------------------------------- */

#define AICA_REG_BASE       0xA0700000u
#define AICA_CH_REG(ch, off) (*(volatile uint32_t *)(AICA_REG_BASE + ((uint32_t)(ch) << 7) + (off)))
#define AICA_MASTER_VOL     (*(volatile uint32_t *)0xA0702800u)
#define AICA_TIMA           (*(volatile uint32_t *)0xA0702890u)
#define AICA_TIMB           (*(volatile uint32_t *)0xA0702894u)
#define AICA_TIMC           (*(volatile uint32_t *)0xA0702898u)
#define AICA_SCIEB          (*(volatile uint32_t *)0xA070289Cu)
#define AICA_SCIPD          (*(volatile uint32_t *)0xA07028A0u)
#define AICA_SCIRE          (*(volatile uint32_t *)0xA07028A4u)
#define AICA_MCIEB          (*(volatile uint32_t *)0xA07028B4u)
#define AICA_MCIPD          (*(volatile uint32_t *)0xA07028B8u)
#define AICA_MCIRE          (*(volatile uint32_t *)0xA07028BCu)
#define AICA_ARM_RESET      (*(volatile uint32_t *)0xA0702C00u)

#define AICA_RTC_HIGH       (*(volatile uint32_t *)0xA0710000u)
#define AICA_RTC_LOW        (*(volatile uint32_t *)0xA0710004u)
#define AICA_RTC_EN         (*(volatile uint32_t *)0xA0710008u)

#define AICA_RAM            ((volatile uint32_t *)0xA0800000u)

/* ---- Maple Bus Controller --------------------------------------------------------------------- */

#define SB_MDSTAR           (*(volatile uint32_t *)0xA05F6C04u)
#define SB_MDTSEL           (*(volatile uint32_t *)0xA05F6C10u)
#define SB_MDEN             (*(volatile uint32_t *)0xA05F6C14u)
#define SB_MDST             (*(volatile uint32_t *)0xA05F6C18u)
#define SB_MSYS             (*(volatile uint32_t *)0xA05F6C80u)
#define SB_MST              (*(volatile uint32_t *)0xA05F6C84u)
#define SB_MSHTCL           (*(volatile uint32_t *)0xA05F6C88u)
#define SB_MDAPRO           (*(volatile uint32_t *)0xA05F6C8Cu)
#define SB_MMSEL            (*(volatile uint32_t *)0xA05F6CE8u)

/* ---- G1 Bus & GD-ROM ATA/SPI Controller ------------------------------------------------------- */

#define SB_GDSTAR           (*(volatile uint32_t *)0xA05F7404u)
#define SB_GDLEN            (*(volatile uint32_t *)0xA05F7408u)
#define SB_GDDIR            (*(volatile uint32_t *)0xA05F740Cu)
#define SB_GDEN             (*(volatile uint32_t *)0xA05F7414u)
#define SB_GDST             (*(volatile uint32_t *)0xA05F7418u)
#define SB_G1SYSM           (*(volatile uint32_t *)0xA05F74B0u)
#define SB_GDAPRO           (*(volatile uint32_t *)0xA05F74B8u)
#define SB_G1_UNLOCK        (*(volatile uint32_t *)0xA05F74E4u)

#define GD_ALTSTATUS        (*(volatile uint8_t  *)0xA05F7018u)
#define GD_DEVCTRL          (*(volatile uint8_t  *)0xA05F7018u)
#define GD_DATA             (*(volatile uint16_t *)0xA05F7080u)
#define GD_ERROR            (*(volatile uint8_t  *)0xA05F7084u)
#define GD_FEATURES         (*(volatile uint8_t  *)0xA05F7084u)
#define GD_SECTCNT          (*(volatile uint8_t  *)0xA05F7088u)
#define GD_SECTNUM          (*(volatile uint8_t  *)0xA05F708Cu)
#define GD_BYTELO           (*(volatile uint8_t  *)0xA05F7090u)
#define GD_BYTEHI           (*(volatile uint8_t  *)0xA05F7094u)
#define GD_DRVSEL           (*(volatile uint8_t  *)0xA05F7098u)
#define GD_STATUS           (*(volatile uint8_t  *)0xA05F709Cu)
#define GD_COMMAND          (*(volatile uint8_t  *)0xA05F709Cu)

/* ---- RAM JSONL ring buffer (uncached P2 mirror at 0xACFF0000, 64 KiB) ------------------------- */

#define DC_RAM_LOG_BASE     ((volatile uint8_t *)0xACFF0000u)
constexpr uint32_t DC_RAM_LOG_BYTES = 0x10000u;
constexpr uint32_t DC_RAM_LOG_HEAD = 16u;
constexpr uint32_t DC_RAM_LOG_RING = DC_RAM_LOG_BYTES - DC_RAM_LOG_HEAD;

/* ---- Exception state updated by dc/crt0.S ----------------------------------------------------- */

typedef struct {
    volatile uint32_t trapa_count;
    volatile uint32_t tlb_miss_count;
    volatile uint32_t irq_count;
    volatile uint32_t last_expevt;
    volatile uint32_t last_tra;
    volatile uint32_t last_tea;
    volatile uint32_t last_intevt;
} DcExcState;

static_assert(offsetof(DcExcState, trapa_count) == 0u, "crt0.S offset 0");
static_assert(offsetof(DcExcState, tlb_miss_count) == 4u, "crt0.S offset 4");
static_assert(offsetof(DcExcState, irq_count) == 8u, "crt0.S offset 8");
static_assert(offsetof(DcExcState, last_expevt) == 12u, "crt0.S offset 12");
static_assert(offsetof(DcExcState, last_tra) == 16u, "crt0.S offset 16");
static_assert(offsetof(DcExcState, last_tea) == 20u, "crt0.S offset 20");
static_assert(offsetof(DcExcState, last_intevt) == 24u, "crt0.S offset 24");
static_assert(sizeof(DcExcState) == 28u, "crt0.S reserves 28 bytes");

extern DcExcState g_dc_exc;

/* ---- Address helpers -------------------------------------------------------------------------- */

/// Physical address (bits 28..0) of a P1/P2 pointer.
static inline uint32_t DcPhysAddr(const volatile void *ptr) {
    return (uint32_t)((uintptr_t)ptr & 0x1FFFFFFFu);
}

/// Uncached P2 mirror of a P1/P2 pointer.
static inline uintptr_t DcUncachedAddr(const volatile void *ptr) {
    return ((uintptr_t)ptr & 0x1FFFFFFFu) | 0xA0000000u;
}

/// Invalidates SH-4 operand cache lines (32 bytes each) covering [ptr, ptr + bytes).
static inline void DcCacheInvalidateRange(const volatile void *ptr, size_t bytes) {
    if (bytes == 0u) {
        return;
    }
    const uintptr_t start = (uintptr_t)ptr & ~(uintptr_t)31u;
    const uintptr_t end = ((uintptr_t)ptr + bytes + 31u) & ~(uintptr_t)31u;
    for (uintptr_t addr = start; addr < end; addr += 32u) {
        __asm__ volatile("ocbi @%0" : : "r"(addr) : "memory");
    }
}

/// Waits for the G2 bus FIFO (AICA/extension) to drain before accessing G2 peripherals.
static inline void DcG2FifoWait(void) {
    for (uint32_t i = 0; i < 4096u; ++i) {
        if ((SB_FFST & 0x30u) == 0u) {
            break;
        }
    }
}

/* ---- Platform log & JSONL reporter (dc/platform_dc.c) ----------------------------------------- */

/// Writes one finished line to both SCIF (57600 8N1) and the AMBRLOG1 RAM ring buffer.
void DcLogLine(const char *line);

/// Emits a JSONL note line.
void DcNote(const char *text);

/// Records an exact-tier hardware verdict against the specification.
void DcCheck(const char *suite, const char *name, bool pass, uint32_t got, uint32_t want);

/// Records a hardware verdict at an explicit tier ("exact", "bound", "ulp", ...).
void DcCheckTier(const char *suite, const char *name, const char *tier, bool pass,
                 uint32_t got, uint32_t want);

/// Records a skipped hardware case with its reason and detail.
void DcSkip(const char *suite, const char *name, const char *reason, const char *detail);

/// Emits the JSONL summary line and the AMBERLITH DONE trailer.
void DcReportSummary(void);

/// Counts of completed verdicts so far.
uint32_t DcPassed(void);
uint32_t DcFailed(void);
uint32_t DcSkipped(void);

/* ---- Dreamcast hardware suites ---------------------------------------------------------------- */

void RunDcCpu(void);
void RunDcFpu(void);
void RunDcMmu(void);
void RunDcPvr(void);
void RunDcAica(void);
void RunDcMaple(void);
void RunDcGdrom(void);

#endif
