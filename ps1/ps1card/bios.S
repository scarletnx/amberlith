# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The BIOS's memory card functions the ps1card suite asks (docs/families/Fs.md, "ps1card"), as psx-spx's
# "BIOS Function Summary" gives them: a jump to 0xA0 or 0xB0 with the function's number in $t1, its arguments
# in $a0 to $a3 and its answer in $v0. Each a function C calls, so the C holds no instruction of its own.

    .set noreorder

    .section .text.PcOpen, "ax", @progbits
    .globl PcOpen
    .type PcOpen, @function
# B(32h) open
PcOpen:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x32
    .size PcOpen, . - PcOpen

    .section .text.PcClose, "ax", @progbits
    .globl PcClose
    .type PcClose, @function
# B(36h) close
PcClose:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x36
    .size PcClose, . - PcClose

    .section .text.PcFirstFile, "ax", @progbits
    .globl PcFirstFile
    .type PcFirstFile, @function
# B(42h) firstfile2
PcFirstFile:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x42
    .size PcFirstFile, . - PcFirstFile

    .section .text.PcNextFile, "ax", @progbits
    .globl PcNextFile
    .type PcNextFile, @function
# B(43h) nextfile
PcNextFile:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x43
    .size PcNextFile, . - PcNextFile

    .section .text.PcErase, "ax", @progbits
    .globl PcErase
    .type PcErase, @function
# B(45h) erase
PcErase:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x45
    .size PcErase, . - PcErase

    .section .text.PcInitCard, "ax", @progbits
    .globl PcInitCard
    .type PcInitCard, @function
# B(4Ah) InitCARD2
PcInitCard:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x4A
    .size PcInitCard, . - PcInitCard

    .section .text.PcStartCard, "ax", @progbits
    .globl PcStartCard
    .type PcStartCard, @function
# B(4Bh) StartCARD2
PcStartCard:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x4B
    .size PcStartCard, . - PcStartCard

    .section .text.PcStopCard, "ax", @progbits
    .globl PcStopCard
    .type PcStopCard, @function
# B(4Ch) StopCARD2
PcStopCard:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x4C
    .size PcStopCard, . - PcStopCard

    .section .text.PcGetErrno, "ax", @progbits
    .globl PcGetErrno
    .type PcGetErrno, @function
# B(54h) _get_errno
PcGetErrno:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x54
    .size PcGetErrno, . - PcGetErrno

    .section .text.PcCardWait, "ax", @progbits
    .globl PcCardWait
    .type PcCardWait, @function
# B(5Dh) _card_wait
PcCardWait:
    li      $t2, 0xB0
    jr      $t2
    li      $t1, 0x5D
    .size PcCardWait, . - PcCardWait

    .section .text.PcBuInit, "ax", @progbits
    .globl PcBuInit
    .type PcBuInit, @function
# A(70h) _bu_init
PcBuInit:
    li      $t2, 0xA0
    jr      $t2
    li      $t1, 0x70
    .size PcBuInit, . - PcBuInit

    .section .text.PcCardInfo, "ax", @progbits
    .globl PcCardInfo
    .type PcCardInfo, @function
# A(ABh) _card_info
PcCardInfo:
    li      $t2, 0xA0
    jr      $t2
    li      $t1, 0xAB
    .size PcCardInfo, . - PcCardInfo
