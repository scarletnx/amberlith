/* SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Dreamcast SH-4 linker script: 16 MiB main RAM at P1 0x8C000000..0x8CFFFFFF.
 *   0x8C000000..0x8C00FFFF : BIOS vectors and IP.BIN work area (64 KiB)
 *   0x8C010000..0x8CFDFFFF : Program code, VBR exception table, rodata, data, bss
 *   0x8CFE0000..0x8CFEFFFF : Stack (64 KiB, grows down from 0x8CFF0000)
 *   0x8CFF0000..0x8CFFFFFF : AMBRLOG1 RAM ring buffer (64 KiB, accessed uncached at 0xACFF0000)
 */

OUTPUT_FORMAT("elf32-shl", "elf32-shl", "elf32-shl")
OUTPUT_ARCH(sh)
ENTRY(_start)

__stack_bottom = 0x8CFE0000;
__stack_top    = 0x8CFF0000;
__ram_log_p1   = 0x8CFF0000;
__ram_log_p2   = 0xACFF0000;
__ram_log_size = 0x00010000;

MEMORY
{
    RAM (rwx) : ORIGIN = 0x8C010000, LENGTH = 0x8CFE0000 - 0x8C010000
}

SECTIONS
{
    .text 0x8C010000 : {
        KEEP(*(.text.start))
        *(.text .text.*)
        . = ALIGN(4);
    } > RAM

    .vbr ALIGN(0x1000) : {
        __vbr_base = .;
        KEEP(*(.vbr))
        . = ALIGN(4);
    } > RAM

    .rodata : {
        *(.rodata .rodata.* .rodata1)
        . = ALIGN(4);
    } > RAM

    .data : {
        *(.data .data.*)
        . = ALIGN(4);
    } > RAM

    .bss (NOLOAD) : {
        . = ALIGN(4);
        __bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > RAM

    /DISCARD/ : {
        *(.comment .note.* .eh_frame)
    }
}
