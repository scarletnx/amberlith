/* SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Dreamcast SH-4 startup at 0x8C010000:
 *   - Masks interrupts and sets supervisor mode with FPU enabled (SR.FD=0)
 *   - Sets FPSCR to single-precision round-to-nearest with denormal flush (0x00040000)
 *   - Clears .bss, sets r15 to __stack_top, installs VBR exception table
 *   - Unblocks synchronous exceptions (SR.BL=0, IMASK=0xF) and calls main()
 *   - VBR+0x100 handles TRAPA and general exceptions using Bank 1 scratch registers
 *   - VBR+0x400 handles TLB miss exceptions (records EXPEVT/TEA and skips faulting load)
 *   - VBR+0x600 handles external/peripheral interrupts (records INTEVT)
 *
 * g_dc_exc layout (verified by static_assert in dc/dc_io.h):
 *   +0  trapa_count    +4  tlb_miss_count  +8  irq_count
 *   +12 last_expevt    +16 last_tra        +20 last_tea       +24 last_intevt
 */

    .section .text.start, "ax", @progbits
    .balign 4
    .globl _start
    .type _start, @function
_start:
    /* Supervisor mode (MD=1), Bank 0 (RB=0), exceptions blocked (BL=1), FPU enabled (FD=0), IMASK=15 */
    mov.l   .L_sr_init, r0
    ldc     r0, sr

    /* FPSCR: DN=1 (flush denormals), PR=0 (single precision), SZ=0, FR=0, RM=00 (nearest) */
    mov.l   .L_fpscr_init, r0
    lds     r0, fpscr

    /* Zero .bss via its P2 uncached alias (0xACxxxxxx) so no dirty P1 cache lines
     * remain over DMA or P2-accessed test buffers (g_dc_mmu, g_dc_maple, g_dc_cpu). */
    mov.l   .L_p2_bit, r3
    mov.l   .L_bss_start, r1
    mov.l   .L_bss_end, r2
    or      r3, r1
    or      r3, r2
    mov     #0, r0
.L_bss_loop:
    cmp/hs  r2, r1
    bt      .L_bss_done
    mov.l   r0, @r1
    bra     .L_bss_loop
    add     #4, r1
.L_bss_done:

    /* Set stack pointer and install our VBR table */
    mov.l   .L_stack_top, r15
    mov.l   .L_vbr_base, r0
    ldc     r0, vbr

    /* Unblock exceptions (BL=0) while keeping maskable IRQs masked (IMASK=15) */
    mov.l   .L_sr_run, r0
    ldc     r0, sr

    /* Call C entry point */
    mov.l   .L_main, r0
    jsr     @r0
    nop

.L_halt:
    sleep
    bra     .L_halt
    nop

    .balign 4
.L_sr_init:     .long 0x500000F0
.L_sr_run:      .long 0x400000F0
.L_fpscr_init:  .long 0x00040000
.L_p2_bit:      .long 0x20000000
.L_bss_start:   .long __bss_start
.L_bss_end:     .long __bss_end
.L_stack_top:   .long __stack_top
.L_vbr_base:    .long __vbr_base
.L_main:        .long main
    .size _start, . - _start

/* ---- SH-4 VBR Exception Table (4 KiB aligned in dc.ld) ---------------------------------------- */

    .section .vbr, "ax", @progbits
    .balign 4096
    .globl _dc_vbr_table
_dc_vbr_table:

    /* General Exception Handler at VBR + 0x100 (Bank 1 registers r0..r7 active) */
    .org 0x100
_dc_exc_general:
    mov.l   .L_exc_g, r2
    mov.l   .L_expevt_g, r0
    mov.l   @r0, r1
    mov.l   r1, @(12, r2)          /* g_dc_exc.last_expevt = EXPEVT */

    /* Check for TRAPA (EXPEVT == 0x160) */
    mov.l   .L_expevt_trapa, r3
    cmp/eq  r3, r1
    bf      .L_exc_non_trapa

    /* Record TRA >> 2 and increment trapa_count (SPC already points past trapa) */
    mov.l   .L_tra_g, r0
    mov.l   @r0, r1
    shlr2   r1
    mov.l   r1, @(16, r2)          /* g_dc_exc.last_tra = TRA >> 2 */

    mov.l   @r2, r1                /* g_dc_exc.trapa_count++ */
    add     #1, r1
    mov.l   r1, @r2
    rte
    nop

.L_exc_non_trapa:
    /* Record TEA and advance SPC by 2 so a controlled probe never loops forever */
    mov.l   .L_tea_g, r0
    mov.l   @r0, r1
    mov.l   r1, @(20, r2)          /* g_dc_exc.last_tea = TEA */

    stc     spc, r0
    add     #2, r0
    ldc     r0, spc
    rte
    nop

    .balign 4
.L_exc_g:        .long g_dc_exc
.L_expevt_g:     .long 0xFF000024
.L_tra_g:        .long 0xFF000020
.L_tea_g:        .long 0xFF00000C
.L_expevt_trapa: .long 0x00000160

    /* TLB Miss Exception Handler at VBR + 0x400 (Bank 1 registers r0..r7 active) */
    .org 0x400
_dc_exc_tlb_miss:
    mov.l   .L_exc_t, r2
    mov.l   .L_expevt_t, r0
    mov.l   @r0, r1
    mov.l   r1, @(12, r2)          /* g_dc_exc.last_expevt = EXPEVT */

    mov.l   .L_tea_t, r0
    mov.l   @r0, r1
    mov.l   r1, @(20, r2)          /* g_dc_exc.last_tea = TEA */

    mov.l   @(4, r2), r1           /* g_dc_exc.tlb_miss_count++ */
    add     #1, r1
    mov.l   r1, @(4, r2)

    /* Advance SPC past the single 2-byte faulting instruction and return */
    stc     spc, r0
    add     #2, r0
    ldc     r0, spc
    rte
    nop

    .balign 4
.L_exc_t:        .long g_dc_exc
.L_expevt_t:     .long 0xFF000024
.L_tea_t:        .long 0xFF00000C

    /* Interrupt Handler at VBR + 0x600 (Bank 1 registers r0..r7 active) */
    .org 0x600
_dc_exc_irq:
    mov.l   .L_exc_i, r2
    mov.l   .L_intevt_i, r0
    mov.l   @r0, r1
    mov.l   r1, @(24, r2)          /* g_dc_exc.last_intevt = INTEVT */

    mov.l   @(8, r2), r3           /* g_dc_exc.irq_count++ */
    add     #1, r3
    mov.l   r3, @(8, r2)

    /* If TMU0 underflow (INTEVT == 0x400), clear TCR0.UNF so it does not re-fire */
    mov.l   .L_intevt_tmu0, r3
    cmp/eq  r3, r1
    bf      .L_irq_done

    mov.l   .L_tcr0_i, r0
    mov.w   @r0, r1
    mov.l   .L_tcr0_mask, r3
    and     r3, r1
    mov.w   r1, @r0

.L_irq_done:
    rte
    nop

    .balign 4
.L_exc_i:        .long g_dc_exc
.L_intevt_i:     .long 0xFF000028
.L_intevt_tmu0:  .long 0x00000400
.L_tcr0_i:       .long 0xFFD80010
.L_tcr0_mask:    .long 0x0000FEFF

/* ---- Exception state in .bss (28 bytes, cleared by _start) ------------------------------------ */

    .section .bss
    .balign 4
    .globl g_dc_exc
g_dc_exc:
    .space 28
