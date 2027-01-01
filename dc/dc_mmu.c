// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast dc_mmu suite: SH-4 MMU registers (PTEH/PTEL/TTB/MMUCR),
// UTLB invalidation (MMUCR.TI), 4 KiB LDTLB address translation, ASID
// isolation, shared page (SH=1) hit across ASIDs, and TLB miss exception
// delivery to VBR+0x400 (EXPEVT=0x040, TEA).
//
// Program code and stack live in P1 (0x8Cxxxxxx), which bypasses MMU
// translation, so enabling MMUCR.AT=1 translates P0 test addresses safely.

#include <stdint.h>

#include "dc_io.h"

constexpr uint32_t MMUCR_AT = 0x00000001u;
constexpr uint32_t MMUCR_TI = 0x00000004u;

// PTEL bits for a valid, dirty, 4 KiB (SZ=01), uncached, RW (PR=11) page.
constexpr uint32_t PTEL_4K_RW_UNCACHED = 0x00000174u;
constexpr uint32_t PTEL_SH = 0x00000002u;

static struct {
    alignas(4096) uint32_t page_a[1024];
    alignas(4096) uint32_t page_b[1024];
} g_dc_mmu;

static inline void MmuSync(void) {
    __asm__ volatile(
        "nop\n\tnop\n\tnop\n\tnop\n\t"
        "nop\n\tnop\n\tnop\n\tnop"
        :
        :
        : "memory");
}

static void MmuReset(void) {
    SH4_MMUCR = MMUCR_TI;
    MmuSync();
    SH4_PTEH = 0u;
    SH4_PTEL = 0u;
}

static void LoadUtlbEntry(uint32_t slot, uint32_t vpn, uint8_t asid, uint32_t phys, uint32_t flags) {
    SH4_PTEH = (vpn & 0xFFFFFC00u) | (uint32_t)asid;
    SH4_PTEL = (phys & 0x1FFFFC00u) | flags;
    SH4_MMUCR = (SH4_MMUCR & ~0x0000FC00u) | ((slot & 0x3Fu) << 10);
    MmuSync();
    __asm__ volatile("ldtlb" : : : "memory");
    MmuSync();
}

[[gnu::noinline]] static uint32_t ReadUtlbAddrP2Impl(uint32_t slot) {
    return SH4_UTLB_ADDR(slot);
}

static uint32_t ReadUtlbAddr(uint32_t slot) {
    // SH7750 Manual Section 3.6: 0xF2000000..0xF7FFFFFF memory-mapped TLB/cache
    // accesses must execute from a P2 uncached instruction address.
    typedef uint32_t (*ReadFn)(uint32_t);
    const ReadFn fn = (ReadFn)DcUncachedAddr((const void *)&ReadUtlbAddrP2Impl);
    return fn(slot);
}

[[gnu::noinline]] static uint32_t ProbeLoad32(uint32_t vaddr) {
    uint32_t val = 0u;
    // Exactly one 2-byte mov.l @Rm, Rn so VBR+0x400 advancing SPC by 2 skips it cleanly.
    __asm__ volatile(
        "mov.l @%1, %0"
        : "=r"(val)
        : "r"(vaddr)
        : "memory");
    return val;
}

void RunDcMmu(void) {
    MmuReset();

    // 1. Register read/write: TTB, PTEH, PTEL
    SH4_TTB = 0x8C080000u;
    SH4_PTEH = 0x1234502Au;
    SH4_PTEL = 0x0C100174u;
    const uint32_t got_ttb = SH4_TTB;
    const uint32_t got_pteh = SH4_PTEH & 0xFFFFFCFFu;
    const uint32_t got_ptel = SH4_PTEL & 0x1FFFFDFFu;
    SH4_TTB = 0u;
    SH4_PTEH = 0u;
    SH4_PTEL = 0u;
    DcCheck("dc_mmu", "mmucr_pteh_ptel_rw",
            got_ttb == 0x8C080000u && got_pteh == 0x1234502Au && got_ptel == 0x0C100174u,
            got_pteh, 0x1234502Au);

    // 2. UTLB load and MMUCR.TI invalidate clears entry 0 valid bit (bit 8)
    DcCacheInvalidateRange(&g_dc_mmu, sizeof(g_dc_mmu));
    const uint32_t phys_a = DcPhysAddr(&g_dc_mmu.page_a[0]);
    const uint32_t phys_b = DcPhysAddr(&g_dc_mmu.page_b[0]);
    LoadUtlbEntry(0u, 0x00100000u, 1u, phys_a, PTEL_4K_RW_UNCACHED);
    const uint32_t addr_before = ReadUtlbAddr(0u);
    SH4_MMUCR = MMUCR_TI;
    MmuSync();
    const uint32_t addr_after = ReadUtlbAddr(0u);
    DcCheck("dc_mmu", "utlb_ti_invalidate",
            (addr_before & 0x00000100u) != 0u && (addr_after & 0x00000100u) == 0u,
            addr_after & 0x00000100u, 0u);

    // 3. 4 KiB P0 virtual address translation (read + write)
    volatile uint32_t *pa_p2 = (volatile uint32_t *)DcUncachedAddr(&g_dc_mmu.page_a[0]);
    volatile uint32_t *pb_p2 = (volatile uint32_t *)DcUncachedAddr(&g_dc_mmu.page_b[0]);
    pa_p2[0] = 0xCAFEBABEu;
    pa_p2[1] = 0x00000000u;

    MmuReset();
    LoadUtlbEntry(0u, 0x00100000u, 1u, phys_a, PTEL_4K_RW_UNCACHED);
    SH4_PTEH = 1u;
    SH4_MMUCR = MMUCR_AT;
    MmuSync();

    volatile uint32_t *va = (volatile uint32_t *)0x00100000u;
    const uint32_t rd_val = va[0];
    va[1] = 0x1234FACEu;

    MmuReset();
    const uint32_t wr_back = pa_p2[1];
    DcCheck("dc_mmu", "utlb_4k_translate_rw",
            rd_val == 0xCAFEBABEu && wr_back == 0x1234FACEu,
            wr_back, 0x1234FACEu);

    // 4. ASID isolation: same VPN 0x00200000 maps to page_a (ASID 1) and page_b (ASID 2)
    pa_p2[2] = 0x1111AAAAu;
    pb_p2[2] = 0x2222BBBBu;

    MmuReset();
    LoadUtlbEntry(1u, 0x00200000u, 1u, phys_a, PTEL_4K_RW_UNCACHED);
    LoadUtlbEntry(2u, 0x00200000u, 2u, phys_b, PTEL_4K_RW_UNCACHED);
    SH4_MMUCR = MMUCR_AT;
    MmuSync();

    SH4_PTEH = 1u;
    MmuSync();
    const uint32_t got_asid1 = *(volatile uint32_t *)0x00200008u;

    SH4_PTEH = 2u;
    MmuSync();
    const uint32_t got_asid2 = *(volatile uint32_t *)0x00200008u;

    MmuReset();
    DcCheck("dc_mmu", "utlb_asid_isolation",
            got_asid1 == 0x1111AAAAu && got_asid2 == 0x2222BBBBu,
            (got_asid1 & 0xFFFF0000u) | (got_asid2 & 0xFFFFu),
            0x1111BBBBu);

    // 5. Shared page (SH=1): mapped under ASID 1, readable under ASID 9
    pa_p2[3] = 0x55AA33CCu;
    MmuReset();
    LoadUtlbEntry(3u, 0x00300000u, 1u, phys_a, PTEL_4K_RW_UNCACHED | PTEL_SH);
    SH4_PTEH = 9u;
    SH4_MMUCR = MMUCR_AT;
    MmuSync();

    const uint32_t got_shared = *(volatile uint32_t *)0x0030000Cu;
    MmuReset();
    DcCheck("dc_mmu", "utlb_shared_page", got_shared == 0x55AA33CCu, got_shared, 0x55AA33CCu);

    // 6. TLB miss exception delivery (EXPEVT=0x040, TEA=0x00400010)
    MmuReset();
    g_dc_exc.tlb_miss_count = 0u;
    g_dc_exc.last_expevt = 0u;
    g_dc_exc.last_tea = 0u;
    SH4_PTEH = 1u;
    SH4_MMUCR = MMUCR_AT;
    MmuSync();

    [[maybe_unused]] const uint32_t missed = ProbeLoad32(0x00400010u);

    MmuReset();
    const uint32_t misses = g_dc_exc.tlb_miss_count;
    const uint32_t expevt = g_dc_exc.last_expevt;
    const uint32_t tea = g_dc_exc.last_tea;
    DcCheck("dc_mmu", "tlb_miss_exception",
            misses == 1u && expevt == 0x040u && tea == 0x00400010u,
            tea, 0x00400010u);
}
