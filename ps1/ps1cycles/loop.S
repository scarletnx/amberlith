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

# void Ps1CyclesLoadOverlap(uint32_t passes, uint32_t address), passes at least 1: each pass is 63 instructions,
# the count's decrement, 6 groups of a load of the word at address, 6 NOPs that do not need it and an add of it,
# 12 NOPs, the branch back and its slot
    .section .text.Ps1CyclesLoadOverlap, "ax", @progbits
    .globl Ps1CyclesLoadOverlap
    .type Ps1CyclesLoadOverlap, @function
    .balign 16
Ps1CyclesLoadOverlap:
1:  addiu   $a0, $a0, -1
    .rept 6
    lw      $t0, 0($a1)
    .rept 6
    nop
    .endr
    addu    $t1, $t1, $t0
    .endr
    .rept 12
    nop
    .endr
    bnez    $a0, 1b
    nop
    jr      $ra
    nop
    .size Ps1CyclesLoadOverlap, . - Ps1CyclesLoadOverlap

# The multiply and divide loops, void Ps1Cycles<Op>(uint32_t passes, uint32_t rs, uint32_t rt), passes at least 1:
# each pass is 63 instructions, the count's decrement, 30 of the operation on rs and rt (its word, so no assembler
# adds a check for a zero divisor) each followed by an MFLO, which waits for it, the branch back and its slot
    .macro muldiv name, word
    .section .text.Ps1Cycles\name, "ax", @progbits
    .globl Ps1Cycles\name
    .type Ps1Cycles\name, @function
    .balign 16
Ps1Cycles\name:
1:  addiu   $a0, $a0, -1
    .rept 30
    .word   \word
    mflo    $t0
    .endr
    bnez    $a0, 1b
    nop
    jr      $ra
    nop
    .size Ps1Cycles\name, . - Ps1Cycles\name
    .endm
    muldiv Multu, 0x00a60019             # multu $a1, $a2
    muldiv Mult, 0x00a60018             # mult $a1, $a2
    muldiv Divu, 0x00a6001b             # divu $a1, $a2
    muldiv Div, 0x00a6001a             # div $a1, $a2

# The GTE command loops, void Ps1CyclesGte<Command>(uint32_t passes), passes at least 1: SR's COP2 enable bit set
# (psx-spx: it takes effect 2 cycles on, hence the NOPs), then each pass is 63 instructions, the count's decrement,
# 30 of the command (its COP2 imm25 word) each followed by an MFC2 of OTZ, which waits for it, the branch back and
# its slot
    .macro gte name, word
    .section .text.Ps1CyclesGte\name, "ax", @progbits
    .globl Ps1CyclesGte\name
    .type Ps1CyclesGte\name, @function
    .balign 16
Ps1CyclesGte\name:
    mfc0    $t2, $12
    lui     $t3, 0x4000
    or      $t2, $t2, $t3
    mtc0    $t2, $12
    nop
    nop
1:  addiu   $a0, $a0, -1
    .rept 30
    .word   \word
    mfc2    $t0, $7
    .endr
    bnez    $a0, 1b
    nop
    jr      $ra
    nop
    .size Ps1CyclesGte\name, . - Ps1CyclesGte\name
    .endm
    gte Rtps, 0x4a180001
    gte Rtpt, 0x4a280030
    gte Nclip, 0x4b400006
    gte Avsz3, 0x4b58002d
    gte Mvmva, 0x4a400012
    gte Sqr, 0x4aa00428
    gte Ncds, 0x4ae80413
    gte Ncct, 0x4b18043f

# uint32_t Ps1CyclesDmaOverlap(uint32_t passes, uint32_t madr, uint32_t words): in two rounds of the same code, starts
# an OTC burst (DMA6, CHCR 11000002h: start, trigger, backwards) ending at madr, runs passes of 63 instructions from
# the cache while it goes, then reads root counter 2, which waits for the burst's end. The first round, one word and
# one pass, puts the code in the instruction cache; the second, words words and passes passes, is timed: -> the
# cycles from just before its start to its read, counter 2 at the CPU clock. Nothing between the start and the read
# touches RAM, and no code but this function's runs between the rounds, so none of its lines leaves the cache
    .section .text.Ps1CyclesDmaOverlap, "ax", @progbits
    .globl Ps1CyclesDmaOverlap
    .type Ps1CyclesDmaOverlap, @function
    .balign 16
Ps1CyclesDmaOverlap:
    lui     $t0, 0x1f80
    li      $t5, 1
    li      $t6, 1
    li      $t7, 2
2:  sw      $a1, 0x10e0($t0)
    sw      $t5, 0x10e4($t0)
    lui     $t1, 0x1100
    ori     $t1, $t1, 0x0002
    lw      $t2, 0x1120($t0)
    sw      $t1, 0x10e8($t0)
    move    $t8, $t6
1:  addiu   $t8, $t8, -1
    .rept 60
    nop
    .endr
    bnez    $t8, 1b
    nop
    lw      $t3, 0x1120($t0)
    addiu   $t7, $t7, -1
    move    $t5, $a2
    bnez    $t7, 2b
    move    $t6, $a0
    subu    $v0, $t3, $t2
    jr      $ra
    andi    $v0, $v0, 0xffff
    .size Ps1CyclesDmaOverlap, . - Ps1CyclesDmaOverlap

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
