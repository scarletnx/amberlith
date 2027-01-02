// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Portable CPU ISA, SIMD, floating-point, atomic, and edge-case reference models and judges
/// across AArch64, x86-64, ARM32, PowerPC, MIPS/R5900, SH-4, and Motorola 68000. Pure C11 with
/// integer-only bit-exact IEEE-754 helpers where rounding or flags matter, so every frontend
/// (32-bit and 64-bit, with or without __int128) gets the exact same answers.

// ---- AArch64: FP FZ/FZ16 before-rounding underflow, FCMP, FRINTX/FRINTI, FCVTZ, LSE atomics ----

/// AArch64 FPSR cumulative flag bits used by the FP reference helpers.
#define ISA_A64_FPSR_IOC (1u << 0)
#define ISA_A64_FPSR_DZC (1u << 1)
#define ISA_A64_FPSR_OFC (1u << 2)
#define ISA_A64_FPSR_UFC (1u << 3)
#define ISA_A64_FPSR_IXC (1u << 4)
#define ISA_A64_FPSR_IDC (1u << 7)

/// AArch64 FPCR control bits used by the FP reference helpers.
#define ISA_A64_FPCR_FZ16 (1u << 19)
#define ISA_A64_FPCR_RMODE_SHIFT 22u
#define ISA_A64_FPCR_RMODE_MASK (3u << 22)
#define ISA_A64_FPCR_FZ (1u << 24)
#define ISA_A64_FPCR_DN (1u << 25)

/// Exact IEEE-754 binary16 / binary32 / binary64 multiplication (round-to-nearest-even) with
/// Armv8 before-rounding tininess detection and FPCR.FZ / FPCR.FZ16 flush-to-zero.
uint16_t IsaRefA64FzMul16(uint16_t a, uint16_t b, uint32_t fpcr, uint32_t *fpsr);
uint32_t IsaRefA64FzMul32(uint32_t a, uint32_t b, uint32_t fpcr, uint32_t *fpsr);
uint64_t IsaRefA64FzMul64(uint64_t a, uint64_t b, uint32_t fpcr, uint32_t *fpsr);

/// AArch64 FCMP / FCMPE NZCV nibble (bits [3:0] = N,Z,C,V): LT=0x8, EQ=0x6, GT=0x2, UNORD=0x3.
uint32_t IsaRefA64Fcmp32(uint32_t a, uint32_t b, uint32_t fpcr, bool signal_all_nans,
                         uint32_t *fpsr);
uint32_t IsaRefA64Fcmp64(uint64_t a, uint64_t b, uint32_t fpcr, bool signal_all_nans,
                         uint32_t *fpsr);

/// AArch64 FRINTX (@p exact true) and FRINTI (@p exact false) on binary64 under FPCR (RMode, FZ,
/// DN), implemented in integer arithmetic only.
uint64_t IsaRefA64Frint64(uint64_t bits, uint32_t fpcr, bool exact, uint32_t *fpsr);

/// AArch64 FCVTZS / FCVTZU scalar fixed-point conversion from binary64 to 64-bit integer with 64
/// fraction bits, recording IOC on saturation/NaN/Inf and IXC on fractional truncation.
uint64_t IsaRefA64FcvtzFixed64(uint64_t bits, bool is_unsigned, uint32_t *fpsr);

/// AArch64 LSE atomic RMW operations.
typedef enum {
    ISA_A64_LSE_ADD = 0,
    ISA_A64_LSE_CLR = 1,
    ISA_A64_LSE_EOR = 2,
    ISA_A64_LSE_SET = 3,
    ISA_A64_LSE_SMAX = 4,
    ISA_A64_LSE_SMIN = 5,
    ISA_A64_LSE_UMAX = 6,
    ISA_A64_LSE_UMIN = 7,
    ISA_A64_LSE_SWP = 8,
} IsaA64LseOp;

/// Apply one AArch64 LSE atomic RMW op of @p bits width (8, 16, 32, or 64) to @p mem_val and
/// @p operand; writes the updated masked value to @p new_val and returns the zero-extended old
/// value.
uint64_t IsaRefA64LseRmw(IsaA64LseOp op, unsigned bits, uint64_t mem_val, uint64_t operand,
                         uint64_t *new_val);

/// Apply AArch64 CAS (32 or 64 bits): compares masked @p mem_val against masked @p expected,
/// stores masked @p desired on equality, and returns the zero-extended old value.
uint64_t IsaRefA64LseCas(unsigned bits, uint64_t mem_val, uint64_t expected, uint64_t desired,
                         uint64_t *new_val);

/// Apply AArch64 CASP (64-bit or 128-bit pair of @p lane_bits = 32 or 64): compares both halves,
/// updates both halves only if both match, and returns the old pair.
void IsaRefA64LseCasp(unsigned lane_bits, uint64_t mem_lo, uint64_t mem_hi, uint64_t exp_lo,
                      uint64_t exp_hi, uint64_t des_lo, uint64_t des_hi, uint64_t *old_lo,
                      uint64_t *old_hi, uint64_t *new_lo, uint64_t *new_hi);

/// Judge a 128-bit atomic pair race summary (invariant: hi == ~lo at every observation, no torn
/// reads, final lo equals expected total updates).
bool IsaRefJudgeAtomicPair(uint64_t final_lo, uint64_t final_hi, uint64_t expected_updates,
                           uint32_t torn_count, char *out, size_t out_size);

// ---- x86-64: SSE MIN/MAX NaN/zero asymmetry, COMISD/UCOMISD, CVTTSD2SI ----

#define ISA_X86_MXCSR_IE (1u << 0)
#define ISA_X86_MXCSR_DE (1u << 1)
#define ISA_X86_MXCSR_PE (1u << 5)
#define ISA_X86_MXCSR_DAZ (1u << 6)
#define ISA_X86_MXCSR_FTZ (1u << 15)

/// x86 SSE MINSS/MAXSS and MINSD/MAXSD: returns second operand @p b if either operand is NaN or
/// if both are zeros (+0 / -0), setting IE on any NaN.
uint32_t IsaRefX86MinMax32(uint32_t a, uint32_t b, bool is_max, uint32_t mxcsr,
                           uint32_t *mxcsr_flags);
uint64_t IsaRefX86MinMax64(uint64_t a, uint64_t b, bool is_max, uint32_t mxcsr,
                           uint32_t *mxcsr_flags);

/// x86 COMISD (@p ordered true) and UCOMISD (@p ordered false): returns {ZF, PF, CF} in bits
/// [2:0] (LT=1, GT=0, EQ=4, UNORD=7) and sets MXCSR IE appropriately.
uint32_t IsaRefX86Comisd(uint64_t a, uint64_t b, bool ordered, uint32_t mxcsr,
                         uint32_t *mxcsr_flags);

/// x86 CVTTSD2SI to 32-bit (@p is_64 false) or 64-bit (@p is_64 true) signed integer: returns
/// the integer indefinite value (0x80000000 / 0x8000000000000000) with IE on overflow/Inf/NaN.
uint64_t IsaRefX86Cvttsd2si(uint64_t bits, bool is_64, uint32_t *mxcsr_flags);

// ---- ARM32: ARMv6 DSP saturating ops & sticky Q flag ----

/// ARMv6 SSAT / USAT with optional shift (@p asr true for ASR, false for LSL; @p shift 0..32).
/// Sets *@p q_flag = true if saturation occurs (sticky: never clears *@p q_flag).
uint32_t IsaRefA32Ssat(uint32_t rn, unsigned sat_bits, unsigned shift, bool asr, bool *q_flag);
uint32_t IsaRefA32Usat(uint32_t rn, unsigned sat_bits, unsigned shift, bool asr, bool *q_flag);

/// ARMv6 SSAT16 / USAT16 on two packed signed 16-bit halfwords, sticky *@p q_flag.
uint32_t IsaRefA32Ssat16(uint32_t rn, unsigned sat_bits, bool *q_flag);
uint32_t IsaRefA32Usat16(uint32_t rn, unsigned sat_bits, bool *q_flag);

/// ARMv6 QDADD (Rm + sat32(2*Rn)) and QDSUB (Rm - sat32(2*Rn)), sticky *@p q_flag on inner or
/// outer saturation.
uint32_t IsaRefA32Qdadd(uint32_t rm, uint32_t rn, bool *q_flag);
uint32_t IsaRefA32Qdsub(uint32_t rm, uint32_t rn, bool *q_flag);

/// ARMv6 USAD8 / USADA8: sum of absolute differences of four unsigned bytes plus @p acc.
uint32_t IsaRefA32Usada8(uint32_t rn, uint32_t rm, uint32_t acc);

// ---- PowerPC: 64-bit addo/nego, 128-bit carry chains, rlwinm wrapping mask, sraw/srad CA ----

/// PowerPC 64-bit addo / nego: updates *@p ov and sticky *@p so on signed 64-bit overflow.
uint64_t IsaRefPpcAddo64(uint64_t a, uint64_t b, bool *ov, bool *so);
uint64_t IsaRefPpcNego64(uint64_t a, bool *ov, bool *so);

/// PowerPC 64-bit addc / adde / subfc / subfe carry chain helpers.
uint64_t IsaRefPpcAddc64(uint64_t a, uint64_t b, bool *ca);
uint64_t IsaRefPpcAdde64(uint64_t a, uint64_t b, bool *ca);
uint64_t IsaRefPpcSubfc64(uint64_t a, uint64_t b, bool *ca);
uint64_t IsaRefPpcSubfe64(uint64_t a, uint64_t b, bool *ca);

/// PowerPC rlwinm: 32-bit left rotate of low word of @p rs by @p sh, duplicated to 64 bits and
/// ANDed with the bitmask from @p mb to @p me (wrapping when mb > me).
uint32_t IsaRefPpcRlwinm(uint32_t rs, unsigned sh, unsigned mb, unsigned me);

/// PowerPC sraw / srad: arithmetic right shift with XER[CA] rule (CA=1 iff negative and any 1 bit
/// shifted out; shift >= width yields -1 and CA=1 for negative, 0 and CA=0 for non-negative).
uint32_t IsaRefPpcSraw(uint32_t rs, unsigned sh, bool *ca);
uint64_t IsaRefPpcSrad(uint64_t rs, unsigned sh, bool *ca);

/// PowerPC cntlzw / cntlzd.
uint32_t IsaRefPpcCntlzw(uint32_t v);
uint64_t IsaRefPpcCntlzd(uint64_t v);

// ---- MIPS / R5900 MMI: 128-bit SIMD (w0 = least-significant word .. w3 = most-significant) ----

typedef struct {
    uint32_t w[4];
} IsaU128;

IsaU128 IsaRefMipsPaddsw(IsaU128 a, IsaU128 b);
IsaU128 IsaRefMipsPsubsw(IsaU128 a, IsaU128 b);
IsaU128 IsaRefMipsPadduw(IsaU128 a, IsaU128 b);
IsaU128 IsaRefMipsPsubuw(IsaU128 a, IsaU128 b);
IsaU128 IsaRefMipsPabsw(IsaU128 a);
IsaU128 IsaRefMipsPabsh(IsaU128 a);
IsaU128 IsaRefMipsPext5(IsaU128 a);
IsaU128 IsaRefMipsPpac5(IsaU128 a);
IsaU128 IsaRefMipsQfsrv(IsaU128 rs, IsaU128 rt, unsigned sa_bytes);
uint32_t IsaRefMipsPlzcwWord(uint32_t word);

// ---- SH-4 FPU: FSRRA special cases + DN flush, FIPR dot product ----

#define ISA_SH4_CAUSE_I (1u << 0)
#define ISA_SH4_CAUSE_U (1u << 1)
#define ISA_SH4_CAUSE_O (1u << 2)
#define ISA_SH4_CAUSE_Z (1u << 3)
#define ISA_SH4_CAUSE_V (1u << 4)
#define ISA_SH4_CAUSE_E (1u << 5)

/// SH-4 FSRRA special-case and denormal-mode judge: handles +/-0, +/-Inf, negative, qNaN, sNaN,
/// and denormals under @p dn (DN=0 raises FPU error E and leaves input unchanged; DN=1 flushes
/// denormal to +0 and returns +Inf with Z). Returns true if @p x is a special/denormal case.
bool IsaRefSh4FsrraSpecial(uint32_t x, bool dn, uint32_t *out, uint32_t *cause);

/// SH-4 FIPR 4-element single-precision dot product special-case + finite reference.
uint32_t IsaRefSh4Fipr(const uint32_t a[4], const uint32_t b[4], bool dn, uint32_t *cause);

// ---- Motorola 68000: ASL.{B,W,L} bit-by-bit CCR (X N Z V C) ----

#define ISA_M68K_CCR_C (1u << 0)
#define ISA_M68K_CCR_V (1u << 1)
#define ISA_M68K_CCR_Z (1u << 2)
#define ISA_M68K_CCR_N (1u << 3)
#define ISA_M68K_CCR_X (1u << 4)

/// Motorola 68000 ASL.{B,W,L} iterative 1-bit-per-step hardware definition (M68000PM):
/// @p width is 8, 16, or 32; @p count is 0..63; @p x_in is the incoming X flag (0 or 1).
/// Writes the resulting 5-bit CCR (X N Z V C) to @p ccr_out and returns the masked result.
uint32_t IsaRefM68kAsl(unsigned width, uint32_t value, unsigned count, unsigned x_in,
                       uint32_t *ccr_out);

#ifdef __cplusplus
}
#endif
