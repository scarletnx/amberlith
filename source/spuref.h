// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The reference and the judges of the PS3's spu suite's instruction cases (ps3/spu.c,
// docs/families/Cpu.md): what the Cell's SPU gives for an instruction, worked out from the
// Synergistic Processor Unit Instruction Set Architecture, version 1.2, in integer arithmetic on a
// register's sixteen bytes, numbered left to right as the document numbers them. The lists below
// are written for the SPU program's assembler too (ps3/spu/spu_ops.S makes each instruction of
// its line here) and for its C, GCC 9's, so the three cannot name different instructions. Pure
// functions, touching nothing but snprintf, so the reference suite pins them on the host, where
// tools/spu-expect.py works out the same rows apart.

/// The instructions asked with rows of operands: X(NAME, mnemonic, FORM, opcode, rows). FORM is
/// how the SPU program's stub gives the instruction its operands: A, register RA alone; AB, RA
/// and RB; FSMBI, no register, one stub for each of SPUREF_FSMBI_VALUES; I7, RA and a 7-bit
/// immediate, one stub for each of its 128 values, made from the 11-bit opcode. In this order
/// the cases name them: the masks, gathers and sums, the quadword shifts by a register, and
/// those by an immediate.
#define SPUREF_OPS(X)                                                                            \
    X(FSMB, fsmb, A, 0, 256)                                                                     \
    X(FSMH, fsmh, A, 0, 256)                                                                     \
    X(FSM, fsm, A, 0, 64)                                                                        \
    X(GBB, gbb, A, 0, 64)                                                                        \
    X(GBH, gbh, A, 0, 64)                                                                        \
    X(GB, gb, A, 0, 64)                                                                          \
    X(SUMB, sumb, AB, 0, 64)                                                                     \
    X(FSMBI, fsmbi, FSMBI, 0, 16)                                                                \
    X(SHLQBI, shlqbi, AB, 0, 256)                                                                \
    X(SHLQBY, shlqby, AB, 0, 256)                                                                \
    X(SHLQBYBI, shlqbybi, AB, 0, 256)                                                            \
    X(ROTQBI, rotqbi, AB, 0, 256)                                                                \
    X(ROTQBY, rotqby, AB, 0, 256)                                                                \
    X(ROTQBYBI, rotqbybi, AB, 0, 256)                                                            \
    X(ROTQMBI, rotqmbi, AB, 0, 256)                                                              \
    X(ROTQMBY, rotqmby, AB, 0, 256)                                                              \
    X(ROTQMBYBI, rotqmbybi, AB, 0, 256)                                                          \
    X(SHLQBII, shlqbii, I7, 0x1fb, 128)                                                          \
    X(SHLQBYI, shlqbyi, I7, 0x1ff, 128)                                                          \
    X(ROTQBII, rotqbii, I7, 0x1f8, 128)                                                          \
    X(ROTQBYI, rotqbyi, I7, 0x1fc, 128)                                                          \
    X(ROTQMBII, rotqmbii, I7, 0x1f9, 128)                                                        \
    X(ROTQMBYI, rotqmbyi, I7, 0x1fd, 128)

/// fsmbi's sixteen immediates, a row each: the row's immediate is its place here.
#define SPUREF_FSMBI_VALUES(X)                                                                   \
    X(0x0000) X(0xffff) X(0x8000) X(0x0001) X(0x00ff) X(0xff00) X(0x5555) X(0xaaaa)              \
    X(0x1234) X(0xfedc) X(0x0f0f) X(0xf0f0) X(0x8001) X(0x7ffe) X(0x0180) X(0xc003)

/// The conditional branches asked with SPUREF_CONDITIONS: X(NAME, mnemonic, FORM), FORM INDIRECT
/// for a target in a register and DIRECT for one in the instruction. Each is taken or not by the
/// preferred word of RT (biz, binz) or by its right half (the rest).
#define SPUREF_BRANCHES(X)                                                                       \
    X(BIZ, biz, INDIRECT)                                                                        \
    X(BINZ, binz, INDIRECT)                                                                      \
    X(BIHZ, bihz, INDIRECT)                                                                      \
    X(BIHNZ, bihnz, INDIRECT)                                                                    \
    X(BRHZ, brhz, DIRECT)                                                                        \
    X(BRHNZ, brhnz, DIRECT)

/// The registers a conditional branch is asked with, word by word: the preferred word alone
/// decides, so the other three say the opposite wherever they can.
#define SPUREF_CONDITIONS(X)                                                                     \
    X(0x00000000, 0xffffffff, 0xffffffff, 0xffffffff)                                            \
    X(0x00000001, 0x00000000, 0x00000000, 0x00000000)                                            \
    X(0x00010000, 0x00000000, 0x00000000, 0x00000000)                                            \
    X(0xffff0000, 0xffffffff, 0xffffffff, 0xffffffff)                                            \
    X(0x80000000, 0x00000000, 0x00000000, 0x00000000)                                            \
    X(0x00008000, 0x00000000, 0x00000000, 0x00000000)                                            \
    X(0xffffffff, 0x00000000, 0x00000000, 0x00000000)                                            \
    X(0x00000000, 0x00000001, 0x00010000, 0x80000000)

/// The bits set in an indirect branch's target that the SPU does not read: the rightmost two, and
/// those past its local store of 256 KiB (LSLR is 0x3ffff). bi is asked with every one, bisl with
/// the first SPUREF_BISL_TARGETS.
#define SPUREF_TARGET_BITS(X)                                                                    \
    X(0x00000000) X(0x00000003) X(0xfffc0000) X(0x00000001) X(0x00000002) X(0x00040000)          \
    X(0xfffc0003)
#define SPUREF_BI_TARGETS 7u
#define SPUREF_BISL_TARGETS 3u

/// What the SPU program hands back of its branches, in 32-bit words: for each bi, 1 once it
/// landed; for each bisl, the link register's four words as the bisl left them (every bit set
/// before it), the address of the instruction after the bisl, and 1 once it landed; then, for
/// each of SPUREF_BRANCHES, a word whose bit k says the branch was taken with condition k.
#define SPUREF_BISL_WORDS 6u
#define SPUREF_BRANCH_COUNT 6u
#define SPUREF_CONDITION_COUNT 8u
#define SPUREF_BRANCH_WORDS                                                                      \
    (SPUREF_BI_TARGETS + SPUREF_BISL_TARGETS * SPUREF_BISL_WORDS + SPUREF_BRANCH_COUNT)

/// The halt instructions asked with a condition that does not hold, so that the SPU goes on:
/// X(FORM, ra, rb), FORM the instruction, and for one with an immediate the immediate
/// (HEQI_M1 is heqi with -1), ra and rb the preferred words. The SPU program fills the other
/// three words of each register with what would halt it, were they read: the same in both for
/// heq, the immediate for heqi, 0x7fffffff against nought for hgt and hgti, every bit set
/// against nought for hlgt and hlgti. Each row is one a machine with a wrong rule stops on: a
/// signed compare for a logical one or the reverse, an immediate not extended by its leftmost
/// bit, a register compared whole.
#define SPUREF_HALTS(X)                                                                          \
    X(HEQ, 0x00000001, 0x00000002)                                                               \
    X(HEQ, 0x80000000, 0x00000000)                                                               \
    X(HEQ, 0xffffffff, 0x7fffffff)                                                               \
    X(HGT, 0x80000000, 0x00000001)                                                               \
    X(HGT, 0x00000005, 0x00000005)                                                               \
    X(HGT, 0xfffffffe, 0xffffffff)                                                               \
    X(HGT, 0x00000000, 0x7fffffff)                                                               \
    X(HLGT, 0x00000001, 0x80000000)                                                              \
    X(HLGT, 0x00000005, 0x00000005)                                                              \
    X(HLGT, 0x00000000, 0xffffffff)                                                              \
    X(HLGT, 0x7fffffff, 0x80000000)                                                              \
    X(HEQI_M1, 0x000003ff, 0)                                                                    \
    X(HEQI_M1, 0xfffffffe, 0)                                                                    \
    X(HEQI_511, 0x000001fe, 0)                                                                   \
    X(HEQI_511, 0xffffffff, 0)                                                                   \
    X(HGTI_M1, 0xffffffff, 0)                                                                    \
    X(HGTI_M1, 0xfffffffe, 0)                                                                    \
    X(HGTI_M1, 0x80000000, 0)                                                                    \
    X(HGTI_0, 0x80000000, 0)                                                                     \
    X(HGTI_0, 0x00000000, 0)                                                                     \
    X(HLGTI_M1, 0x7fffffff, 0)                                                                   \
    X(HLGTI_M1, 0xffffffff, 0)                                                                   \
    X(HLGTI_M1, 0x00000400, 0)                                                                   \
    X(HLGTI_1, 0x00000001, 0)                                                                    \
    X(HLGTI_1, 0x00000000, 0)
#define SPUREF_HALT_COUNT 25u

/// The forms of SPUREF_HALTS, in the order of the SPU program's stubs for them.
#define SPUREF_HALT_FORMS(X)                                                                     \
    X(HEQ) X(HGT) X(HLGT) X(HEQI_M1) X(HEQI_511) X(HGTI_M1) X(HGTI_0) X(HLGTI_M1) X(HLGTI_1)

#ifndef __ASSEMBLER__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
#define X(NAME, mnemonic, FORM, opcode, rows) SPUREF_##NAME,
    SPUREF_OPS(X)
#undef X
    SPUREF_OP_COUNT
} SpuRefOp;

typedef enum {
#define X(FORM) SPUREF_HALT_##FORM,
    SPUREF_HALT_FORMS(X)
#undef X
    SPUREF_HALT_FORM_COUNT
} SpuRefHaltForm;

/// A row: the instruction, its immediate (an I7 form's 7 bits, fsmbi's place in
/// SPUREF_FSMBI_VALUES, nought otherwise) and registers RA and RB, byte 0 the leftmost.
typedef struct {
    uint32_t op;
    uint32_t immediate;
    uint8_t a[16];
    uint8_t b[16];
} SpuRefRow;

/// The instruction's mnemonic, "?" past the list.
const char *SpuRefName(uint32_t op);

/// How many rows the instructions @p first to @p last have together.
uint32_t SpuRefRows(uint32_t first, uint32_t last);

/// Row @p index of the instructions @p first to @p last, each instruction's rows in a run. The
/// operands are a fixed pseudo-random sequence, with the bits an instruction reads its count or
/// its mask from walked through every value, and the rows a known wrong rule gets wrong.
void SpuRefRowAt(uint32_t first, uint32_t last, uint32_t index, SpuRefRow *row);

/// Register RT after @p row's instruction, as the instruction set defines it.
void SpuRefResult(const SpuRefRow *row, uint8_t out[16]);

/// @p results, sixteen bytes a row, are RT after each row of the instructions @p first to
/// @p last: on a pass how many rows; on a failure the first wrong row, with its operands, what
/// came back and what the instruction set gives, and how many rows differ.
bool SpuRefJudgeRows(uint32_t first, uint32_t last, const uint8_t *results, char *out,
                     size_t out_size);

/// Whether branch @p branch of SPUREF_BRANCHES is taken with a register whose preferred word is
/// @p word.
bool SpuRefBranchTaken(uint32_t branch, uint32_t word);

/// @p words, SPUREF_BRANCH_WORDS of them as the SPU program hands them back: every bi landed at
/// its target whatever the bits the SPU does not read; every bisl landed and left the address of
/// the next instruction in the preferred word of its link register and nought in the other
/// three; every conditional branch was taken with the conditions its rule names and no other.
bool SpuRefJudgeBranches(const uint32_t *words, char *out, size_t out_size);

/// The halt instructions an SPU thread went past, of SPUREF_HALT_COUNT: on a failure, the one it
/// stopped at, with its operands.
bool SpuRefJudgeHalts(uint32_t passed, char *out, size_t out_size);

/// What the SPU program was at in its branches when it had handed back @p step of its
/// SPUREF_BRANCH_STEPS answers, for a thread that never came back from one: the bi or bisl with
/// its target's bits, or the conditional branch with its condition.
#define SPUREF_BRANCH_STEPS                                                                      \
    (SPUREF_BI_TARGETS + SPUREF_BISL_TARGETS + SPUREF_BRANCH_COUNT * SPUREF_CONDITION_COUNT)
const char *SpuRefBranchStep(uint32_t step, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif

#endif
