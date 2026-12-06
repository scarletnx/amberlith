# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The loops ps1cycles times (ps1/ps1cycles/ps1cycles.c). The first: each pass is 63 instructions, the
# count's decrement, 60 NOPs, the branch back and its delay slot, so its time over a number of passes is
# the cost of an instruction where it runs from. C calls it at its own address, in KSEG0, which the
# instruction cache serves, and at its KSEG1 mirror, which goes to RAM for every instruction. The
# others put loads or stores in the place of NOPs, at an address C gives, and run from the cache.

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

# void Ps1CyclesLoads(uint32_t passes, uint32_t address), passes at least 1: each pass is 63 instructions, the
# count's decrement, 30 loads of the word at address each followed by an add of the loaded register (its load delay
# slot, so the load's time is not hidden behind instructions that do not need it), the branch back and its slot
    .section .text.Ps1CyclesLoads, "ax", @progbits
    .globl Ps1CyclesLoads
    .type Ps1CyclesLoads, @function
    .balign 16
Ps1CyclesLoads:
1:  addiu   $a0, $a0, -1
    .rept 30
    lw      $t0, 0($a1)
    addu    $t1, $t1, $t0
    .endr
    bnez    $a0, 1b
    nop
    jr      $ra
    nop
    .size Ps1CyclesLoads, . - Ps1CyclesLoads

# void Ps1CyclesStores(uint32_t passes, uint32_t address), passes at least 1: each pass is 63 instructions, the
# count's decrement, 4 stores to the words from address on, 56 NOPs, during which the write queue empties, the
# branch back and its slot
    .section .text.Ps1CyclesStores, "ax", @progbits
    .globl Ps1CyclesStores
    .type Ps1CyclesStores, @function
    .balign 16
Ps1CyclesStores:
1:  addiu   $a0, $a0, -1
    sw      $a0, 0($a1)
    sw      $a0, 4($a1)
    sw      $a0, 8($a1)
    sw      $a0, 12($a1)
    .rept 56
    nop
    .endr
    bnez    $a0, 1b
    nop
    jr      $ra
    nop
    .size Ps1CyclesStores, . - Ps1CyclesStores

# void Ps1CyclesStoreRun(uint32_t passes, uint32_t address), passes at least 1: each pass is 63 instructions, the
# count's decrement, 16 stores in a row to the words from address on, more than the write queue holds, 44 NOPs,
# the branch back and its slot
    .section .text.Ps1CyclesStoreRun, "ax", @progbits
    .globl Ps1CyclesStoreRun
    .type Ps1CyclesStoreRun, @function
    .balign 16
Ps1CyclesStoreRun:
1:  addiu   $a0, $a0, -1
    .set i, 0
    .rept 16
    sw      $a0, i($a1)
    .set i, i + 4
    .endr
    .rept 44
    nop
    .endr
    bnez    $a0, 1b
    nop
    jr      $ra
    nop
    .size Ps1CyclesStoreRun, . - Ps1CyclesStoreRun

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
