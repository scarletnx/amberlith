// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Portable C11 reference models for Wave-2 CPU and GPU shader ISAs.
// All 128-bit and 256-bit vectors use fixed-width integer arrays (no __int128).

typedef struct {
    uint32_t w[4]; // w[0] is bits 0..31 (LE lane 0) or BE word 3 depending on ISA helper
} IsaVec128;

typedef struct {
    uint32_t w[8]; // w[0] is bits 0..31, w[7] is bits 224..255
} IsaVec256;

// --- RISC-V RV64I ---
typedef enum {
    ISA_RV64_ILL = -1,
    ISA_RV64_ADD = 0,
    ISA_RV64_ADDI,
    ISA_RV64_SUB,
    ISA_RV64_AND,
    ISA_RV64_OR,
    ISA_RV64_XOR,
    ISA_RV64_SLL,
    ISA_RV64_LD,
    ISA_RV64_SD,
    ISA_RV64_BNE
} IsaRv64Op;

typedef struct {
    uint64_t x[32];
    uint64_t pc;
    uint64_t npc;
    uint32_t exc;
    uint8_t mem[64];
    uint64_t mem_base;
} IsaRv64Cpu;

uint32_t IsaRv64EncodeR(IsaRv64Op op, uint32_t rd, uint32_t rs1, uint32_t rs2);
uint32_t IsaRv64EncodeI(IsaRv64Op op, uint32_t rd, uint32_t rs1, int32_t imm12);
uint32_t IsaRv64EncodeS(uint32_t rs1, uint32_t rs2, int32_t imm12);
uint32_t IsaRv64EncodeB(uint32_t rs1, uint32_t rs2, int32_t imm13);
IsaRv64Op IsaRv64Decode(uint32_t word);
void IsaRv64Step(IsaRv64Cpu *cpu, uint32_t word);

// --- PowerPC AltiVec/VMX (big-endian byte order: byte 0 is MSB of w[0]) ---
IsaVec128 IsaVmxAddUbm(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaVmxAddUbs(IsaVec128 a, IsaVec128 b, bool *sat);
IsaVec128 IsaVmxSubUbs(IsaVec128 a, IsaVec128 b, bool *sat);
IsaVec128 IsaVmxAddSbs(IsaVec128 a, IsaVec128 b, bool *sat);
IsaVec128 IsaVmxAvgUb(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaVmxPerm(IsaVec128 a, IsaVec128 b, IsaVec128 ctl);
IsaVec128 IsaVmxSel(IsaVec128 a, IsaVec128 b, IsaVec128 mask);
IsaVec128 IsaVmxMrghb(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaVmxSldoi(IsaVec128 a, IsaVec128 b, uint32_t shb);
IsaVec128 IsaVmxPkuhum(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaVmxPkshss(IsaVec128 a, IsaVec128 b, bool *sat);
IsaVec128 IsaVmxUpkhsb(IsaVec128 a);
IsaVec128 IsaVmxAddFp(IsaVec128 a, IsaVec128 b, bool nj);
IsaVec128 IsaVmxMaddFp(IsaVec128 a, IsaVec128 c, IsaVec128 b, bool nj);
IsaVec128 IsaVmxRoundFp(IsaVec128 a, uint32_t mode);

// --- SPU ALU (big-endian quadword: w[0] is preferred slot 0) ---
IsaVec128 IsaSpuAddW(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaSpuSubFromW(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaSpuCarryGen(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaSpuBorrowGen(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaSpuMpy(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaSpuMpyhhu(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaSpuShufb(IsaVec128 a, IsaVec128 b, IsaVec128 ctl);
IsaVec128 IsaSpuClz(IsaVec128 a);
IsaVec128 IsaSpuCntb(IsaVec128 a);
IsaVec128 IsaSpuAbsdb(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaSpuAvgb(IsaVec128 a, IsaVec128 b);
IsaVec128 IsaSpuRotqbyi(IsaVec128 a, uint32_t n);

// --- x86-64 AVX / FMA ---
IsaVec256 IsaX86Shufps128(IsaVec256 a, IsaVec256 b, uint8_t imm);
IsaVec256 IsaX86Vunpcklps256(IsaVec256 a, IsaVec256 b);
IsaVec256 IsaX86Vpalignr256(IsaVec256 a, IsaVec256 b, uint8_t imm);
IsaVec256 IsaX86Vpavgb256(IsaVec256 a, IsaVec256 b);
IsaVec256 IsaX86Vpaddd(IsaVec256 dst, IsaVec256 a, IsaVec256 b, bool vex128);
IsaVec256 IsaX86Vpermd256(IsaVec256 idx, IsaVec256 src);
IsaVec256 IsaX86Vperm2i128(IsaVec256 a, IsaVec256 b, uint8_t imm);
IsaVec128 IsaX86Vpternlogd(IsaVec128 a, IsaVec128 b, IsaVec128 c, uint8_t imm);
uint64_t IsaX86AddSdRound(uint64_t a, uint64_t b, uint32_t rc, bool sae, uint32_t *mxcsr);
uint64_t IsaX86FmaSdRound(uint64_t a, uint64_t b, uint64_t c, uint32_t rc, bool sae,
                          uint32_t *mxcsr);
uint32_t IsaX86CvtSi2SsRound(int32_t v, uint32_t rc);

// --- ARMv7-A / Thumb-2 ---
typedef enum {
    ISA_ARM_UNDEF = 0,
    ISA_ARM_NOP_HINT,
    ISA_ARM_LDREX,
    ISA_ARM_STREX,
    ISA_ARM_VADD_F32,
    ISA_ARM_VCVTB_F32_F16,
    ISA_ARM_VMSR_FPSCR,
    ISA_ARM_VRECPS_F32,
    ISA_ARM_T32_LDR_LIT,
    ISA_ARM_T32_LDRB_LIT,
    ISA_ARM_T32_LDRSH_LIT
} IsaArmV7Kind;

IsaArmV7Kind IsaArmV7ClassifyA32(uint32_t word, uint32_t fpscr);
IsaArmV7Kind IsaArmV7ClassifyT32(uint16_t h0, uint16_t h1);
uint32_t IsaArmF16ToF32(uint16_t h);
uint32_t IsaArmV7VrecpsF32(uint32_t a, uint32_t b);

// --- Z80 ---
typedef struct {
    uint8_t a, f, b, c, d, e, h, l;
    uint8_t a2, f2, b2, c2, d2, e2, h2, l2;
    uint16_t ix, sp, pc, wz;
    uint8_t iff1, iff2, im, ei_delay, halt, irq, nmi, nmi_prev;
    uint8_t mem[0x3000];
} IsaZ80Cpu;

void IsaZ80Reset(IsaZ80Cpu *cpu);
void IsaZ80Step(IsaZ80Cpu *cpu);

// --- 6502 / 65C02 / 65C816 ---
typedef enum {
    ISA_6502_NMOS = 0,
    ISA_6502_2A03,
    ISA_6502_65C02,
    ISA_6502_65C816
} Isa6502Model;

typedef struct {
    Isa6502Model model;
    uint16_t a, x, y, s, d, pc;
    uint8_t p, pbr, dbr, emu;
    uint8_t mem[0x40000]; // 256 KiB (4 banks) for 65C816 MVN/JSL tests
} Isa6502Cpu;

void Isa6502Init(Isa6502Cpu *cpu, Isa6502Model model, uint16_t a, uint16_t x, uint16_t y,
                 uint8_t p);
void Isa6502Step(Isa6502Cpu *cpu);

// --- MC6809 ---
typedef struct {
    uint8_t a, b, dp, cc;
    uint16_t x, y, u, s, pc;
    uint8_t mem[0x1000];
} Isa6809Cpu;

void Isa6809Reset(Isa6809Cpu *cpu, uint16_t pc);
void Isa6809Step(Isa6809Cpu *cpu);

// --- GPU: SM53 & SM86 ---
uint64_t IsaSm53EncodeCtrl(uint32_t op_hi, uint32_t pred, bool pred_not, uint32_t cc_test,
                           uint32_t target24, uint32_t ra, bool has_guard, bool has_cc);
bool IsaSm53IpaValid(uint32_t mode, uint32_t rb, uint32_t rc);
bool IsaSm86WarpStep(uint64_t lo, uint64_t hi, uint32_t active_mask, uint32_t *pc,
                     uint32_t *warp_exc, uint32_t *lane_exc_out);

// --- GPU: GCN & RDNA ---
uint32_t IsaGcnEvalOp(uint32_t op, uint32_t a, uint32_t b);
typedef struct {
    uint32_t dwords;
    uint32_t enc_class;
} IsaRdnaDecodeInfo;
IsaRdnaDecodeInfo IsaRdnaDecode(const uint8_t *bytes, size_t len);

// --- GPU: R700 ---
int32_t IsaR700DecodeCf(uint32_t word1);
int32_t IsaR700DecodeAlu(uint32_t word1, bool *is_op3);
int32_t IsaR700DecodeFetch(uint32_t word0, bool is_vtx);

// --- GPU: PICA200 ---
int32_t IsaPicaDecodeOp(uint32_t word);
uint32_t IsaPicaF24ToF32(uint32_t v);
uint32_t IsaPicaF32ToF24(uint32_t v);
uint32_t IsaPicaF20ToF32(uint32_t v);
uint32_t IsaPicaMulF32(uint32_t a, uint32_t b);
uint32_t IsaPicaMinF32(uint32_t a, uint32_t b);
uint32_t IsaPicaMaxF32(uint32_t a, uint32_t b);

// --- GPU: RSX FP & VP ---
uint32_t IsaRsxFpFetchWord(uint32_t stored);
uint32_t IsaRsxPackFp16Pair(float lo, float hi);
void IsaRsxFpRunLoopIfe(float *r0_out, float *r1_out);
void IsaRsxVpRunCallLoop(float *o0_out);
float IsaRsxVpAddrStackIndex(const float *consts, uint32_t init_a0, uint32_t temp_a0);

// --- GPU: GX FIFO ---
typedef struct {
    uint32_t bp[256];
    uint32_t kreg[8];
    uint32_t bp_mask;
    uint32_t flushes;
    uint32_t bp40_before_flush;
    uint32_t finish;
    uint16_t token;
    uint32_t token_int;
} IsaGxState;

void IsaGxInit(IsaGxState *g);
void IsaGxBpLoad(IsaGxState *g, uint8_t reg, uint32_t val24);

#ifdef __cplusplus
}
#endif
