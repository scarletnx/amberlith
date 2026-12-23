// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast dc_fpu suite: SH-4 FPU single-precision ALU, FMAC, FSQRT,
// double-precision mode (FPSCR.PR=1), FRCHG bank switch, 4D dot product
// (FIPR), 4x4 matrix-vector multiply (FTRV), FSRRA, FSCA, and FPSCR.DN flush.

#include <stdint.h>

#include "dc_io.h"

static inline uint32_t FloatToBits(float v) {
    union {
        float f;
        uint32_t u;
    } cast = { .f = v };
    return cast.u;
}

static inline float BitsToFloat(uint32_t u) {
    union {
        uint32_t u;
        float f;
    } cast = { .u = u };
    return cast.f;
}

static inline float AbsF(float x) {
    return BitsToFloat(FloatToBits(x) & 0x7FFFFFFFu);
}

[[gnu::noinline]] static uint32_t RunFmacBits(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t out = 0u;
    __asm__ volatile(
        "lds %1, fpul\n\t"
        "fsts fpul, fr0\n\t"
        "lds %2, fpul\n\t"
        "fsts fpul, fr1\n\t"
        "lds %3, fpul\n\t"
        "fsts fpul, fr2\n\t"
        "fmac fr0, fr1, fr2\n\t"
        "flds fr2, fpul\n\t"
        "sts fpul, %0"
        : "=r"(out)
        : "r"(a), "r"(b), "r"(c)
        : "fr0", "fr1", "fr2", "fpul");
    return out;
}

[[gnu::noinline]] static uint32_t RunFsqrtBits(uint32_t x) {
    uint32_t out = 0u;
    __asm__ volatile(
        "lds %1, fpul\n\t"
        "fsts fpul, fr0\n\t"
        "fsqrt fr0\n\t"
        "flds fr0, fpul\n\t"
        "sts fpul, %0"
        : "=r"(out)
        : "r"(x)
        : "fr0", "fpul");
    return out;
}

[[gnu::noinline]] static void RunDoubleAddMul(uint32_t *out_hi, uint32_t *out_lo) {
    // Computes (1.5 + 2.25) * 4.0 = 15.0 (0x402E0000_00000000) in PR=1 mode.
    // On SH-4, DR0 = (FR0 high, FR1 low), DR2 = (FR2 high, FR3 low), DR4 = (FR4 high, FR5 low).
    uint32_t hi = 0u;
    uint32_t lo = 0u;
    const uint32_t a_hi = 0x3FF80000u; // 1.5
    const uint32_t b_hi = 0x40020000u; // 2.25
    const uint32_t c_hi = 0x40100000u; // 4.0
    const uint32_t zero = 0u;
    const uint32_t fpscr_pr1 = 0x000C0000u; // PR=1, DN=1, SZ=0, FR=0
    uint32_t saved_fpscr = 0u;

    __asm__ volatile(
        "sts fpscr, %2\n\t"
        "lds %3, fpul\n\t"
        "fsts fpul, fr0\n\t"
        "lds %6, fpul\n\t"
        "fsts fpul, fr1\n\t"
        "lds %4, fpul\n\t"
        "fsts fpul, fr2\n\t"
        "lds %6, fpul\n\t"
        "fsts fpul, fr3\n\t"
        "lds %5, fpul\n\t"
        "fsts fpul, fr4\n\t"
        "lds %6, fpul\n\t"
        "fsts fpul, fr5\n\t"
        "lds %7, fpscr\n\t"
        "fadd dr0, dr2\n\t"
        "fmul dr4, dr2\n\t"
        "lds %2, fpscr\n\t"
        "flds fr2, fpul\n\t"
        "sts fpul, %0\n\t"
        "flds fr3, fpul\n\t"
        "sts fpul, %1"
        : "=&r"(hi), "=&r"(lo), "=&r"(saved_fpscr)
        : "r"(a_hi), "r"(b_hi), "r"(c_hi), "r"(zero), "r"(fpscr_pr1)
        : "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fpul");
    *out_hi = hi;
    *out_lo = lo;
}

[[gnu::noinline]] static void RunFrchgSwap(uint32_t *bank0, uint32_t *bank1) {
    uint32_t b0 = 0u;
    uint32_t b1 = 0u;
    const uint32_t v0 = 0x3F800000u; // 1.0f
    const uint32_t v1 = 0x40000000u; // 2.0f
    __asm__ volatile(
        "lds %2, fpul\n\t"
        "fsts fpul, fr0\n\t"
        "frchg\n\t"
        "lds %3, fpul\n\t"
        "fsts fpul, fr0\n\t"
        "frchg\n\t"
        "flds fr0, fpul\n\t"
        "sts fpul, %0\n\t"
        "frchg\n\t"
        "flds fr0, fpul\n\t"
        "sts fpul, %1\n\t"
        "frchg"
        : "=&r"(b0), "=&r"(b1)
        : "r"(v0), "r"(v1)
        : "fr0", "fpul");
    *bank0 = b0;
    *bank1 = b1;
}

[[gnu::noinline]] static uint32_t RunFiprDot4(const float *a, const float *b) {
    uint32_t out = 0u;
    __asm__ volatile(
        "fmov.s @%1+, fr0\n\t"
        "fmov.s @%1+, fr1\n\t"
        "fmov.s @%1+, fr2\n\t"
        "fmov.s @%1+, fr3\n\t"
        "fmov.s @%2+, fr4\n\t"
        "fmov.s @%2+, fr5\n\t"
        "fmov.s @%2+, fr6\n\t"
        "fmov.s @%2+, fr7\n\t"
        "fipr fv0, fv4\n\t"
        "flds fr7, fpul\n\t"
        "sts fpul, %0"
        : "=r"(out), "+r"(a), "+r"(b)
        :
        : "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fpul", "memory");
    return out;
}

[[gnu::noinline]] static void RunFtrvMat4(const float *mat16, const float *vec4, float *out4) {
    __asm__ volatile(
        "frchg\n\t"
        "fmov.s @%0+, fr0\n\t"
        "fmov.s @%0+, fr1\n\t"
        "fmov.s @%0+, fr2\n\t"
        "fmov.s @%0+, fr3\n\t"
        "fmov.s @%0+, fr4\n\t"
        "fmov.s @%0+, fr5\n\t"
        "fmov.s @%0+, fr6\n\t"
        "fmov.s @%0+, fr7\n\t"
        "fmov.s @%0+, fr8\n\t"
        "fmov.s @%0+, fr9\n\t"
        "fmov.s @%0+, fr10\n\t"
        "fmov.s @%0+, fr11\n\t"
        "fmov.s @%0+, fr12\n\t"
        "fmov.s @%0+, fr13\n\t"
        "fmov.s @%0+, fr14\n\t"
        "fmov.s @%0+, fr15\n\t"
        "frchg\n\t"
        "fmov.s @%1+, fr0\n\t"
        "fmov.s @%1+, fr1\n\t"
        "fmov.s @%1+, fr2\n\t"
        "fmov.s @%1+, fr3\n\t"
        "ftrv xmtrx, fv0\n\t"
        "add #16, %2\n\t"
        "fmov.s fr3, @-%2\n\t"
        "fmov.s fr2, @-%2\n\t"
        "fmov.s fr1, @-%2\n\t"
        "fmov.s fr0, @-%2"
        : "+r"(mat16), "+r"(vec4), "+r"(out4)
        :
        : "fr0", "fr1", "fr2", "fr3", "memory");
}

[[gnu::noinline]] static uint32_t RunFsrraBits(uint32_t x) {
    uint32_t out = 0u;
    __asm__ volatile(
        "lds %1, fpul\n\t"
        "fsts fpul, fr0\n\t"
        "fsrra fr0\n\t"
        "flds fr0, fpul\n\t"
        "sts fpul, %0"
        : "=r"(out)
        : "r"(x)
        : "fr0", "fpul");
    return out;
}

[[gnu::noinline]] static void RunFscaBits(uint32_t angle, uint32_t *sin_bits, uint32_t *cos_bits) {
    uint32_t s = 0u;
    uint32_t c = 0u;
    __asm__ volatile(
        "lds %2, fpul\n\t"
        "fsca fpul, dr0\n\t"
        "flds fr0, fpul\n\t"
        "sts fpul, %0\n\t"
        "flds fr1, fpul\n\t"
        "sts fpul, %1"
        : "=&r"(s), "=&r"(c)
        : "r"(angle)
        : "fr0", "fr1", "fpul");
    *sin_bits = s;
    *cos_bits = c;
}

[[gnu::noinline]] static uint32_t RunDenormalFlushBits(void) {
    uint32_t out = 0u;
    const uint32_t denorm = 0x00000001u;
    const uint32_t zero = 0x00000000u;
    __asm__ volatile(
        "lds %1, fpul\n\t"
        "fsts fpul, fr0\n\t"
        "lds %2, fpul\n\t"
        "fsts fpul, fr1\n\t"
        "fadd fr1, fr0\n\t"
        "flds fr0, fpul\n\t"
        "sts fpul, %0"
        : "=r"(out)
        : "r"(denorm), "r"(zero)
        : "fr0", "fr1", "fpul");
    return out;
}

void RunDcFpu(void) {
    // Single-precision arithmetic: ((1.5 + 2.25) * 4.0) / 3.0 = 5.0 (0x40A00000)
    const volatile float a = 1.5f;
    const volatile float b = 2.25f;
    const volatile float c = 4.0f;
    const volatile float d = 3.0f;
    const uint32_t single_bits = FloatToBits(((a + b) * c) / d);
    DcCheck("dc_fpu", "single_arith", single_bits == 0x40A00000u, single_bits, 0x40A00000u);

    // FMAC: 2.5 * 4.0 + 3.25 = 13.25 (0x41540000)
    const uint32_t fmac_bits = RunFmacBits(0x40200000u, 0x40800000u, 0x40500000u);
    DcCheck("dc_fpu", "fmac_single", fmac_bits == 0x41540000u, fmac_bits, 0x41540000u);

    // FSQRT: sqrt(6.25) = 2.5 (0x40200000)
    const uint32_t sqrt_bits = RunFsqrtBits(0x40C80000u);
    DcCheck("dc_fpu", "fsqrt_single", sqrt_bits == 0x40200000u, sqrt_bits, 0x40200000u);

    // Double-precision PR=1: (1.5 + 2.25) * 4.0 = 15.0 (0x402E0000_00000000)
    uint32_t dbl_hi = 0u;
    uint32_t dbl_lo = 0u;
    RunDoubleAddMul(&dbl_hi, &dbl_lo);
    DcCheck("dc_fpu", "double_add_mul",
            dbl_hi == 0x402E0000u && dbl_lo == 0u, dbl_hi, 0x402E0000u);

    // FRCHG dual-bank isolation
    uint32_t bank0 = 0u;
    uint32_t bank1 = 0u;
    RunFrchgSwap(&bank0, &bank1);
    DcCheck("dc_fpu", "frchg_bank_swap",
            bank0 == 0x3F800000u && bank1 == 0x40000000u, bank0, 0x3F800000u);

    // FIPR: dot((1,2,3,4), (5,6,7,8)) = 70.0 (0x428C0000)
    static const float VA[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    static const float VB[4] = { 5.0f, 6.0f, 7.0f, 8.0f };
    const uint32_t dot_bits = RunFiprDot4(VA, VB);
    DcCheck("dc_fpu", "fipr_dot4", dot_bits == 0x428C0000u, dot_bits, 0x428C0000u);

    // FTRV: column-major 4x4 affine scale+translate on (1,2,3,1) -> (12,26,42,1)
    static const float MAT[16] = {
        2.0f,  0.0f,  0.0f, 0.0f,
        0.0f,  3.0f,  0.0f, 0.0f,
        0.0f,  0.0f,  4.0f, 0.0f,
        10.0f, 20.0f, 30.0f, 1.0f,
    };
    static const float VEC[4] = { 1.0f, 2.0f, 3.0f, 1.0f };
    float res[4] = { 0 };
    RunFtrvMat4(MAT, VEC, res);
    const bool ftrv_ok = FloatToBits(res[0]) == 0x41400000u &&
                         FloatToBits(res[1]) == 0x41D00000u &&
                         FloatToBits(res[2]) == 0x42280000u &&
                         FloatToBits(res[3]) == 0x3F800000u;
    DcCheck("dc_fpu", "ftrv_mat4_vec4", ftrv_ok, FloatToBits(res[2]), 0x42280000u);

    // FSRRA: approximate 1 / sqrt(4.0) ~= 0.5 (within 1e-4)
    const uint32_t rsqrt_bits = RunFsrraBits(0x40800000u);
    const float rsqrt_err = AbsF(BitsToFloat(rsqrt_bits) - 0.5f);
    DcCheckTier("dc_fpu", "fsrra_rsqrt", "bound", rsqrt_err <= 0.0001f, rsqrt_bits, 0x3F000000u);

    // FSCA: angle 0x4000 (90 deg) -> sin ~= 1.0, cos ~= 0.0 (within 1e-3)
    uint32_t sin_bits = 0u;
    uint32_t cos_bits = 0u;
    RunFscaBits(0x4000u, &sin_bits, &cos_bits);
    const bool fsca_ok = AbsF(BitsToFloat(sin_bits) - 1.0f) <= 0.001f &&
                         AbsF(BitsToFloat(cos_bits)) <= 0.001f;
    DcCheckTier("dc_fpu", "fsca_sincos_90deg", "bound", fsca_ok, sin_bits, 0x3F800000u);

    // FPSCR.DN=1 flushes subnormal input to +0.0
    const uint32_t dn_bits = RunDenormalFlushBits();
    DcCheck("dc_fpu", "fpscr_dn_flush", dn_bits == 0u, dn_bits, 0u);
}
