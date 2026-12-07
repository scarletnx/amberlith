/* SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
OUTPUT_ARCH(m68k)
ENTRY(_start)

MEMORY
{
    ROM (rx)  : ORIGIN = 0x000000, LENGTH = 0x200000
    RAM (rwx) : ORIGIN = 0xFF0000, LENGTH = 0x010000
}

SECTIONS
{
    .vectors 0x000000 : { KEEP(*(.vectors)) } > ROM
    .header  0x000100 : { KEEP(*(.header))  } > ROM
    .text    0x000200 : {
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
        _sdata_rom = .;
    } > ROM

    .data 0xFF0000 : AT(_sdata_rom) {
        _sdata = .;
        *(.data .data.*)
        . = ALIGN(4);
        _edata = .;
    } > RAM

    .bss (NOLOAD) : {
        _sbss = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM
}
