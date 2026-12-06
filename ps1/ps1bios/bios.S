# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The BIOS's Kanji font functions the ps1bios suite asks (docs/families/Kernel.md, "ps1bios"), as psx-spx's
# "BIOS Function Summary" gives them: B(51h) Krom2RawAdd and B(53h) Krom2Offset, a jump to 0xB0 with the
# function's number in $t1, its argument in $a0 and its answer in $v0. Each a function C calls, so the C holds
# no instruction of its own.

    .set noreorder

    .section .text.PbKrom2RawAdd, "ax", @progbits
    .globl PbKrom2RawAdd
    .type PbKrom2RawAdd, @function
PbKrom2RawAdd:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x51
    .size PbKrom2RawAdd, . - PbKrom2RawAdd

    .section .text.PbKrom2Offset, "ax", @progbits
    .globl PbKrom2Offset
    .type PbKrom2Offset, @function
PbKrom2Offset:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x53
    .size PbKrom2Offset, . - PbKrom2Offset
