# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The loop ps1cycles times (ps1/ps1cycles/ps1cycles.c): each pass is 63 instructions, the count's
# decrement, 60 NOPs, the branch back and its delay slot, so its time over a number of passes is
# the cost of an instruction where it runs from. C calls it at its own address, in KSEG0, which the
# instruction cache serves, and at its KSEG1 mirror, which goes to RAM for every instruction.

    .set noreorder
    .set noat

    .section .text.Ps1CyclesLoop, "ax", @progbits
    .globl Ps1CyclesLoop
    .type Ps1CyclesLoop, @function
    .balign 16
# void Ps1CyclesLoop(uint32_t passes), passes at least 1
Ps1CyclesLoop:
1:  addiu   $a0, $a0, -1
    .rept 60
    nop
    .endr
    bnez    $a0, 1b
    nop
    jr      $ra
    nop
    .size Ps1CyclesLoop, . - Ps1CyclesLoop

# The BIOS's EnterCriticalSection and ExitCriticalSection (psx-spx's "BIOS Function Summary": SYSCALL with 1 or 2 in
# $a0), so no interrupt's handler runs inside a timed pass
    .section .text.Ps1CyclesQuiet, "ax", @progbits
    .globl Ps1CyclesQuiet
    .type Ps1CyclesQuiet, @function
Ps1CyclesQuiet:
    li      $a0, 1
    syscall
    jr      $ra
    nop
    .size Ps1CyclesQuiet, . - Ps1CyclesQuiet

    .section .text.Ps1CyclesLoud, "ax", @progbits
    .globl Ps1CyclesLoud
    .type Ps1CyclesLoud, @function
Ps1CyclesLoud:
    li      $a0, 2
    syscall
    jr      $ra
    nop
    .size Ps1CyclesLoud, . - Ps1CyclesLoud
