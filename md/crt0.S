/* SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Mega Drive 68000 startup: vector table, ROM header with 32 KiB odd-byte
 * SRAM at 0x200001-0x20FFFF, TMSS unlock, .data/.bss init, V-int/H-int/TRAP0.
 */

    .section .vectors, "a"
    .global _vectors
_vectors:
    .long   0x00FFFFF0          /* 0: Initial SSP */
    .long   _start              /* 1: Initial PC */
    .rept   26
    .long   _md_rte             /* 2..27: Bus/Addr/Illegal/... */
    .endr
    .long   _md_hint            /* 28 (0x70): Level 4 autovector (H-int) */
    .long   _md_rte             /* 29 (0x74): Level 5 */
    .long   _md_vint            /* 30 (0x78): Level 6 autovector (V-int) */
    .long   _md_rte             /* 31 (0x7C): Level 7 */
    .long   _md_trap0           /* 32 (0x80): TRAP #0 */
    .rept   31
    .long   _md_rte             /* 33..63: TRAP #1..15, reserved */
    .endr

    .section .header, "a"
    .ascii  "SEGA MEGA DRIVE "  /* 0x100: Console name (16) */
    .ascii  "(C)AMBR 2026.DEC"  /* 0x110: Copyright (16) */
    .ascii  "AMBERLITH MEGA DRIVE TEST SUITE                 " /* 0x120: Domestic (48) */
    .ascii  "AMBERLITH MEGA DRIVE TEST SUITE                 " /* 0x150: Overseas (48) */
    .ascii  "GM AMBR0001-00"    /* 0x180: Product code (14) */
    .word   0x0000              /* 0x18E: Checksum */
    .ascii  "J               "  /* 0x190: I/O support (16) */
    .long   0x00000000          /* 0x1A0: ROM start */
    .long   0x0003FFFF          /* 0x1A4: ROM end */
    .long   0x00FF0000          /* 0x1A8: RAM start */
    .long   0x00FFFFFF          /* 0x1AC: RAM end */
    .ascii  "RA"                /* 0x1B0: SRAM marker */
    .byte   0xF8                /* 0x1B2: Battery-backed odd-byte SRAM */
    .byte   0x20                /* 0x1B3: Reserved */
    .long   0x00200001          /* 0x1B4: SRAM start */
    .long   0x0020FFFF          /* 0x1B8: SRAM end (32 KiB odd bytes) */
    .ascii  "                                                    " /* 0x1BC: Notes (52) */
    .ascii  "JUE             "  /* 0x1F0: Regions (16) */

    .section .text
    .global _start
_start:
    move.w  #0x2700, %sr        /* Supervisor, interrupts masked */
    /* TMSS unlock if hardware version (A10001 bits 3..0) != 0 */
    move.b  0xA10001, %d0
    andi.b  #0x0F, %d0
    beq.s   1f
    move.l  #0x53454741, 0xA14000
1:
    /* Copy .data from ROM to RAM */
    lea     _sdata_rom, %a0
    lea     _sdata, %a1
    lea     _edata, %a2
2:
    cmpa.l  %a2, %a1
    bge.s   3f
    move.w  (%a0)+, (%a1)+
    bra.s   2b
3:
    /* Zero .bss */
    lea     _sbss, %a1
    lea     _ebss, %a2
4:
    cmpa.l  %a2, %a1
    bge.s   5f
    clr.w   (%a1)+
    bra.s   4b
5:
    jsr     main
6:
    bra.s   6b

    .global _md_vint
_md_vint:
    addq.l  #1, g_vint_count
    rte

    .global _md_hint
_md_hint:
    addq.l  #1, g_hint_count
    rte

    .global _md_trap0
_md_trap0:
    addq.l  #1, g_trap0_count
    rte

    .global _md_rte
_md_rte:
    rte
