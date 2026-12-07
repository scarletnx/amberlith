// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The spu suite's instructions (ps3/spu/amberlith_spu.c calls them, docs/families/Cpu.md): each
// one alone between its operands' registers and the return, made of its line in source/spuref.h,
// so the instruction a row names is the one the SPU runs and no compiler stands between them.
// The SPU's calling convention hands a function its arguments in $3, $4 and $5, takes its answer
// in $3 and returns to $0.

#include "spuref.h"

    .text

// A row's instruction: RA in $3, RB in $4, RT back in $3. Every stub is eight bytes, the
// instruction and the return, so the stub of an immediate form's immediate n is n stubs past
// its first; spu_op_stubs has each instruction's first, in the list's order.

// An I7 form's 128 stubs: opcode, I7, RA and RT as the instruction's page lays them out, since
// the assembler takes only the immediates the count reads
    .macro i7_stubs opcode
    .set spu_i7, 0
    .rept 128
    .long (\opcode << 21) | (spu_i7 << 14) | (3 << 7) | 3
    bi      $0
    .set spu_i7, spu_i7 + 1
    .endr
    .endm

#define FSMBI_STUB(value) fsmbi $3, value; bi $0;
#define STUB_A(mnemonic, opcode) mnemonic $3, $3; bi $0;
#define STUB_AB(mnemonic, opcode) mnemonic $3, $3, $4; bi $0;
#define STUB_FSMBI(mnemonic, opcode) SPUREF_FSMBI_VALUES(FSMBI_STUB)
#define STUB_I7(mnemonic, opcode) i7_stubs opcode;
#define X(NAME, mnemonic, FORM, opcode, rows) \
    .balign 8; spu_stub_##mnemonic: STUB_##FORM(mnemonic, opcode)
SPUREF_OPS(X)
#undef X

// uint32_t SpuBi(uint32_t bits): bi to a landing whose address has @bits set too -> 1 once there
    .balign 8
    .global SpuBi
SpuBi:
    ila     $5, 1f
    or      $5, $5, $3
    il      $3, 0
    bi      $5
    .balign 8
1:  il      $3, 1
    bi      $0

// void SpuBisl(uint32_t bits, vec_uint4 out[3]): bisl to a landing whose address has @bits set
// too, its link register every bit set before -> the link register as the bisl left it, the
// address of the instruction after the bisl (in every word), and 1 once the landing was reached.
// The landing comes back by a branch of its own, so a wrong link is handed back, not followed.
    .balign 8
    .global SpuBisl
SpuBisl:
    ila     $6, 2f
    or      $6, $6, $3
    ila     $8, 1f
    il      $7, -1
    il      $9, 0
    bisl    $7, $6
1:  stqd    $7, 0($4)
    stqd    $8, 16($4)
    stqd    $9, 32($4)
    bi      $0
    .balign 8
2:  il      $9, 1
    br      1b

// uint32_t SpuTaken_<mnemonic>(vec_uint4 condition): the conditional branch on @condition -> 1
// when it was taken, 0 when the next instruction ran
#define TAKEN_INDIRECT(mnemonic) ila $5, 1f; mnemonic $3, $5;
#define TAKEN_DIRECT(mnemonic) mnemonic $3, 1f;
#define X(NAME, mnemonic, FORM)                                                       \
    .balign 8; .global SpuTaken_##mnemonic; SpuTaken_##mnemonic: TAKEN_##FORM(mnemonic) \
    il $3, 0; bi $0; 1: il $3, 1; bi $0;
SPUREF_BRANCHES(X)
#undef X

// void SpuHalt_<FORM>(vec_uint4 a, vec_uint4 b): the halt instruction of SPUREF_HALT_FORMS on
// the preferred words of @a and @b, or of @a and its immediate; it returns when the condition
// does not hold
#define HALT(FORM, ...) \
    .balign 8; .global SpuHalt_##FORM; SpuHalt_##FORM: __VA_ARGS__; bi $0;
HALT(HEQ, heq $3, $4)
HALT(HGT, hgt $3, $4)
HALT(HLGT, hlgt $3, $4)
HALT(HEQI_M1, heqi $3, -1)
HALT(HEQI_511, heqi $3, 511)
HALT(HGTI_M1, hgti $3, -1)
HALT(HGTI_0, hgti $3, 0)
HALT(HLGTI_M1, hlgti $3, -1)
HALT(HLGTI_1, hlgti $3, 1)

    .section .rodata
    .balign 4
    .global spu_op_stubs
spu_op_stubs:
#define X(NAME, mnemonic, FORM, opcode, rows) .long spu_stub_##mnemonic;
SPUREF_OPS(X)
#undef X
