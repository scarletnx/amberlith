// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../isaref.h"
#include "../report.h"
#include "tests.h"

// Portable CPU ISA, SIMD, floating-point, atomic, and edge-case reference checks across AArch64,
// x86-64, ARM32, PowerPC, MIPS/R5900, SH-4, and Motorola 68000. Each case pins hand-worked
// specification vectors and rejects known translator/emulator defects.

static const char *const SUITE = "reference";

static void CheckA64FzUnderflow(void) {
    const uint32_t fz16 = ISA_A64_FPCR_FZ16 | ISA_A64_FPCR_FZ;
    const uint32_t fz32 = ISA_A64_FPCR_FZ;
    uint32_t f = 0u;

    // Normal operands stay exact; subnormals and exact |v| == min_normal rounded up from
    // strictly below min_normal (before-rounding tininess) flush to signed zero under FZ/FZ16.
    const bool f16_ok =
        IsaRefA64FzMul16(0x3C00u, 0x3C00u, fz16, &f) == 0x3C00u &&
        IsaRefA64FzMul16(0x0400u, 0x3800u, fz16, &f) == 0x0000u &&
        IsaRefA64FzMul16(0x8400u, 0x3800u, fz16, &f) == 0x8000u &&
        IsaRefA64FzMul16(0x0400u, 0x3BFFu, fz16, &f) == 0x0000u &&
        IsaRefA64FzMul16(0x8400u, 0x3BFFu, fz16, &f) == 0x8000u &&
        IsaRefA64FzMul16(0x0400u, 0x3BFFu, 0u, &f) == 0x0400u &&
        IsaRefA64FzMul16(0x0400u, 0x3C00u, fz16, &f) == 0x0400u &&
        IsaRefA64FzMul16(0x8400u, 0x3C00u, fz16, &f) == 0x8400u;

    uint32_t f32_tiny_flags = 0u;
    const bool f32_ok =
        IsaRefA64FzMul32(0x3F800000u, 0x3F800000u, fz32, &f) == 0x3F800000u &&
        IsaRefA64FzMul32(0x00800000u, 0x3F000000u, fz32, &f) == 0x00000000u &&
        IsaRefA64FzMul32(0x80800000u, 0x3F000000u, fz32, &f) == 0x80000000u &&
        IsaRefA64FzMul32(0x00800000u, 0x3F7FFFFFu, fz32, &f32_tiny_flags) == 0x00000000u &&
        f32_tiny_flags == ISA_A64_FPSR_UFC &&
        IsaRefA64FzMul32(0x80800000u, 0x3F7FFFFFu, fz32, &f) == 0x80000000u &&
        IsaRefA64FzMul32(0x00800000u, 0x3F7FFFFFu, 0u, &f) == 0x00800000u &&
        IsaRefA64FzMul32(0x00800000u, 0x3F800000u, fz32, &f) == 0x00800000u &&
        IsaRefA64FzMul32(0x80800000u, 0x3F800000u, fz32, &f) == 0x80800000u;

    uint32_t f64_tiny_flags = 0u;
    const bool f64_ok =
        IsaRefA64FzMul64(0x3FF0000000000000ull, 0x3FF0000000000000ull, fz32, &f) ==
            0x3FF0000000000000ull &&
        IsaRefA64FzMul64(0x0010000000000000ull, 0x3FE0000000000000ull, fz32, &f) ==
            0x0000000000000000ull &&
        IsaRefA64FzMul64(0x8010000000000000ull, 0x3FE0000000000000ull, fz32, &f) ==
            0x8000000000000000ull &&
        IsaRefA64FzMul64(0x0010000000000000ull, 0x3FEFFFFFFFFFFFFFull, fz32, &f64_tiny_flags) ==
            0x0000000000000000ull &&
        f64_tiny_flags == ISA_A64_FPSR_UFC &&
        IsaRefA64FzMul64(0x8010000000000000ull, 0x3FEFFFFFFFFFFFFFull, fz32, &f) ==
            0x8000000000000000ull &&
        IsaRefA64FzMul64(0x0010000000000000ull, 0x3FEFFFFFFFFFFFFFull, 0u, &f) ==
            0x0010000000000000ull &&
        IsaRefA64FzMul64(0x0010000000000000ull, 0x3FF0000000000000ull, fz32, &f) ==
            0x0010000000000000ull &&
        IsaRefA64FzMul64(0x8010000000000000ull, 0x3FF0000000000000ull, fz32, &f) ==
            0x8010000000000000ull;

    CHECK_TRUE(SUITE,
               "isa a64: FZ/FZ16 before-rounding underflow flushes tiny-to-min-normal to signed zero",
               CHECK_NONE, f16_ok && f32_ok && f64_ok, "f16=%d f32=%d f64=%d", (int)f16_ok,
               (int)f32_ok, (int)f64_ok);
}

static void CheckA64Fcmp(void) {
    uint32_t f[6] = { 0u };
    const bool ok =
        IsaRefA64Fcmp32(0x00000000u, 0x80000000u, 0u, false, &f[0]) == 0x6u && f[0] == 0u &&
        IsaRefA64Fcmp32(0xBF800000u, 0x3F800000u, 0u, false, &f[0]) == 0x8u &&
        IsaRefA64Fcmp32(0x40000000u, 0x3F800000u, 0u, false, &f[0]) == 0x2u &&
        IsaRefA64Fcmp32(0x7FC00001u, 0x3F800000u, 0u, false, &f[1]) == 0x3u && f[1] == 0u &&
        IsaRefA64Fcmp32(0x7FC00001u, 0x3F800000u, 0u, true, &f[2]) == 0x3u &&
        f[2] == ISA_A64_FPSR_IOC &&
        IsaRefA64Fcmp32(0x7F800001u, 0x3F800000u, 0u, false, &f[3]) == 0x3u &&
        f[3] == ISA_A64_FPSR_IOC &&
        IsaRefA64Fcmp32(0x00000001u, 0x00000000u, 0u, false, &f[4]) == 0x2u && f[4] == 0u &&
        IsaRefA64Fcmp32(0x00000001u, 0x00000000u, ISA_A64_FPCR_FZ, false, &f[5]) == 0x6u &&
        f[5] == ISA_A64_FPSR_IDC &&
        IsaRefA64Fcmp64(0xC000000000000000ull, 0xBFF0000000000000ull, 0u, false, &f[0]) == 0x8u &&
        IsaRefA64Fcmp64(0x7FF8000000000001ull, 0x0000000000000000ull, 0u, false, &f[0]) == 0x3u;
    CHECK_TRUE(SUITE,
               "isa a64: FCMP and FCMPE NZCV flags handle signed zeros, NaNs, and FZ denormals",
               CHECK_NONE, ok, "f1=%u f2=%u f3=%u f5=%u", (unsigned)f[1], (unsigned)f[2], (unsigned)f[3], (unsigned)f[5]);
}

static void CheckA64FrintAndFcvtz(void) {
    const uint32_t rp = 1u << ISA_A64_FPCR_RMODE_SHIFT;
    const uint32_t rm = 2u << ISA_A64_FPCR_RMODE_SHIFT;
    const uint32_t rz = 3u << ISA_A64_FPCR_RMODE_SHIFT;
    uint32_t f[12] = { 0u };

    const bool frint_ok =
        IsaRefA64Frint64(0x4004000000000000ull, 0u, true, &f[0]) == 0x4000000000000000ull &&
        f[0] == ISA_A64_FPSR_IXC &&
        IsaRefA64Frint64(0x4090020000000000ull, 0u, true, &f[1]) == 0x4090000000000000ull &&
        f[1] == ISA_A64_FPSR_IXC &&
        IsaRefA64Frint64(0x4000000000000000ull, 0u, true, &f[2]) == 0x4000000000000000ull &&
        f[2] == 0u &&
        IsaRefA64Frint64(0x4004000000000000ull, 0u, false, &f[3]) == 0x4000000000000000ull &&
        f[3] == 0u &&
        IsaRefA64Frint64(0x3FD3333333333333ull, rp, true, &f[4]) == 0x3FF0000000000000ull &&
        f[4] == ISA_A64_FPSR_IXC &&
        IsaRefA64Frint64(0xBFD3333333333333ull, rm, true, &f[5]) == 0xBFF0000000000000ull &&
        f[5] == ISA_A64_FPSR_IXC &&
        IsaRefA64Frint64(0xBFE6666666666666ull, rz, true, &f[6]) == 0x8000000000000000ull &&
        f[6] == ISA_A64_FPSR_IXC &&
        IsaRefA64Frint64(0x0000000000000001ull, ISA_A64_FPCR_FZ, true, &f[7]) == 0ull &&
        f[7] == ISA_A64_FPSR_IDC &&
        IsaRefA64Frint64(0x7FF8000000000123ull, ISA_A64_FPCR_DN, true, &f[8]) ==
            0x7FF8000000000000ull &&
        f[8] == 0u &&
        IsaRefA64Frint64(0x7FF0000000000001ull, ISA_A64_FPCR_DN, true, &f[9]) ==
            0x7FF8000000000000ull &&
        f[9] == ISA_A64_FPSR_IOC;

    uint32_t c[8] = { 0u };
    const bool fcvtz_ok =
        IsaRefA64FcvtzFixed64(0xBFE0000000000000ull, false, &c[0]) == 0x8000000000000000ull &&
        c[0] == 0u &&
        IsaRefA64FcvtzFixed64(0x3FE0000000000000ull, false, &c[1]) == 0x7FFFFFFFFFFFFFFFull &&
        c[1] == ISA_A64_FPSR_IOC &&
        IsaRefA64FcvtzFixed64(0x3BE0000000000000ull, false, &c[2]) == 0ull &&
        c[2] == ISA_A64_FPSR_IXC &&
        IsaRefA64FcvtzFixed64(0x3FEFFFFFFFFFFFFFull, true, &c[3]) == 0xFFFFFFFFFFFFF800ull &&
        c[3] == 0u &&
        IsaRefA64FcvtzFixed64(0x3FF0000000000000ull, true, &c[4]) == UINT64_MAX &&
        c[4] == ISA_A64_FPSR_IOC &&
        IsaRefA64FcvtzFixed64(0xBBE0000000000000ull, true, &c[5]) == 0ull &&
        c[5] == ISA_A64_FPSR_IXC &&
        IsaRefA64FcvtzFixed64(0xBFD0000000000000ull, true, &c[6]) == 0ull &&
        c[6] == ISA_A64_FPSR_IOC &&
        IsaRefA64FcvtzFixed64(0x7FF8000000000000ull, false, &c[7]) == 0ull &&
        c[7] == ISA_A64_FPSR_IOC;

    CHECK_TRUE(SUITE,
               "isa a64: FRINTX/FRINTI modes and FCVTZS/FCVTZU 64-bit fixed-point flags match spec",
               CHECK_NONE, frint_ok && fcvtz_ok, "frint=%d fcvtz=%d", (int)frint_ok,
               (int)fcvtz_ok);
}

static void CheckA64LseAtomics(void) {
    uint64_t nv = 0u, olo = 0u, ohi = 0u, nlo = 0u, nhi = 0u;
    bool ok = true;

    // LDADD 64-bit, LDSMAX 16-bit (signed: -32768 < +1), LDEOR 8-bit, SWP 32-bit
    ok = ok && IsaRefA64LseRmw(ISA_A64_LSE_ADD, 64u, 0xF0E1D2C3B4A59687ull, 0x0123456789ABCDEFull,
                               &nv) == 0xF0E1D2C3B4A59687ull &&
         nv == 0xF205182B3E516476ull;
    ok = ok && IsaRefA64LseRmw(ISA_A64_LSE_SMAX, 16u, 0x8000u, 0x0001u, &nv) == 0x8000u &&
         nv == 0x0001u;
    ok = ok && IsaRefA64LseRmw(ISA_A64_LSE_EOR, 8u, 0xA5u, 0x3Cu, &nv) == 0xA5u && nv == 0x99u;
    ok = ok && IsaRefA64LseRmw(ISA_A64_LSE_SWP, 32u, 0x11223344u, 0x55667788u, &nv) == 0x11223344u &&
         nv == 0x55667788u;
    // LDUMIN 32-bit (unsigned: 1 < 0x80000000), LDCLR 16-bit, LDSMIN 8-bit (-1 < +1)
    ok = ok && IsaRefA64LseRmw(ISA_A64_LSE_UMIN, 32u, 0x80000000u, 0x00000001u, &nv) == 0x80000000u &&
         nv == 0x00000001u;
    ok = ok && IsaRefA64LseRmw(ISA_A64_LSE_CLR, 16u, 0xF0F0u, 0x30C0u, &nv) == 0xF0F0u &&
         nv == 0xC030u;
    ok = ok && IsaRefA64LseRmw(ISA_A64_LSE_SMIN, 8u, 0x01u, 0xFFu, &nv) == 0x01u && nv == 0xFFu;

    // CAS 64-bit mismatch and match
    ok = ok && IsaRefA64LseCas(64u, 100u, 99u, 200u, &nv) == 100u && nv == 100u;
    ok = ok && IsaRefA64LseCas(64u, 100u, 100u, 200u, &nv) == 100u && nv == 200u;

    // CASP 128-bit pair: mismatch on hi leaves memory untouched; match updates both halves
    IsaRefA64LseCasp(64u, 10u, 20u, 10u, 21u, 30u, 40u, &olo, &ohi, &nlo, &nhi);
    ok = ok && olo == 10u && ohi == 20u && nlo == 10u && nhi == 20u;
    IsaRefA64LseCasp(64u, 10u, 20u, 10u, 20u, 30u, 40u, &olo, &ohi, &nlo, &nhi);
    ok = ok && olo == 10u && ohi == 20u && nlo == 30u && nhi == 40u;

    CHECK_TRUE(SUITE,
               "isa a64: LSE atomics (LDADD/LDSMAX/LDEOR/SWP/LDUMIN/LDCLR/LDSMIN/CAS/CASP) match spec",
               CHECK_NONE, ok, "LSE atomic model mismatch");
}

static void CheckAtomicPairJudge(void) {
    // Simulate interleaved 128-bit CASP and 64-bit RMW updates preserving hi == ~lo.
    uint64_t lo = 0u;
    uint64_t hi = ~lo;
    uint32_t torn = 0u;
    for (uint64_t i = 0u; i < 64u; ++i) {
        if (hi != ~lo) {
            ++torn;
        }
        if ((i & 1u) == 0u) {
            uint64_t olo = 0u, ohi = 0u, nlo = 0u, nhi = 0u;
            IsaRefA64LseCasp(64u, lo, hi, lo, hi, lo + 1u, ~(lo + 1u), &olo, &ohi, &nlo, &nhi);
            lo = nlo;
            hi = nhi;
        } else {
            uint64_t nlo = 0u;
            IsaRefA64LseRmw(ISA_A64_LSE_ADD, 64u, lo, 1u, &nlo);
            lo = nlo;
            hi = ~nlo;
        }
    }

    char said[160];
    const bool good = IsaRefJudgeAtomicPair(lo, hi, 64u, torn, said, sizeof(said)) &&
                      strstr(said, "pair intact") != NULL;
    const bool reject_torn = !IsaRefJudgeAtomicPair(lo, hi, 64u, 1u, said, sizeof(said)) &&
                             strstr(said, "torn") != NULL;
    const bool reject_final = !IsaRefJudgeAtomicPair(64u, 0u, 64u, 0u, said, sizeof(said)) &&
                              strstr(said, "final 128-bit pair torn") != NULL;
    const bool reject_lost = !IsaRefJudgeAtomicPair(63u, ~63ull, 64u, 0u, said, sizeof(said)) &&
                             strstr(said, "lost updates") != NULL;

    CHECK_TRUE(SUITE,
               "isa atomic: 128-bit pair judge accepts intact hi == ~lo and rejects torn or lost updates",
               CHECK_NONE, good && reject_torn && reject_final && reject_lost,
               "good=%d torn=%d final=%d lost=%d", (int)good, (int)reject_torn, (int)reject_final,
               (int)reject_lost);
}

static void CheckX86SseFp(void) {
    uint32_t f[10] = { 0u };
    // x86 MINSS/MAXSS/MINSD/MAXSD return the SECOND operand on NaN or (+0, -0) pairs.
    const bool minmax_ok =
        IsaRefX86MinMax32(0x00000000u, 0x80000000u, false, 0u, &f[0]) == 0x80000000u &&
        IsaRefX86MinMax32(0x80000000u, 0x00000000u, false, 0u, &f[0]) == 0x00000000u &&
        IsaRefX86MinMax32(0x00000000u, 0x80000000u, true, 0u, &f[0]) == 0x80000000u &&
        IsaRefX86MinMax32(0x80000000u, 0x00000000u, true, 0u, &f[0]) == 0x00000000u &&
        f[0] == 0u &&
        IsaRefX86MinMax64(0x7FF8000000000001ull, 0x3FF0000000000000ull, false, 0u, &f[1]) ==
            0x3FF0000000000000ull &&
        f[1] == ISA_X86_MXCSR_IE &&
        IsaRefX86MinMax64(0x3FF0000000000000ull, 0x7FF8000000000001ull, true, 0u, &f[2]) ==
            0x7FF8000000000001ull &&
        f[2] == ISA_X86_MXCSR_IE &&
        IsaRefX86MinMax32(0x00000001u, 0x00000000u, true, ISA_X86_MXCSR_DAZ, &f[3]) == 0x00000000u &&
        f[3] == 0u;

    // COMISD vs UCOMISD flags (ZF=4, PF=2, CF=1)
    const bool comisd_ok =
        IsaRefX86Comisd(0x3FF0000000000000ull, 0x4000000000000000ull, true, 0u, &f[4]) == 1u &&
        IsaRefX86Comisd(0x4000000000000000ull, 0x3FF0000000000000ull, true, 0u, &f[4]) == 0u &&
        IsaRefX86Comisd(0x0000000000000000ull, 0x8000000000000000ull, true, 0u, &f[4]) == 4u &&
        f[4] == 0u &&
        IsaRefX86Comisd(0x7FF8000000000001ull, 0x3FF0000000000000ull, true, 0u, &f[5]) == 7u &&
        f[5] == ISA_X86_MXCSR_IE &&
        IsaRefX86Comisd(0x7FF8000000000001ull, 0x3FF0000000000000ull, false, 0u, &f[6]) == 7u &&
        f[6] == 0u &&
        IsaRefX86Comisd(0x7FF0000000000001ull, 0x3FF0000000000000ull, false, 0u, &f[7]) == 7u &&
        f[7] == ISA_X86_MXCSR_IE;

    // CVTTSD2SI integer indefinite (0x80000000 / 0x8000000000000000) on overflow, Inf, NaN
    uint32_t cf[4] = { 0u };
    const bool cvt_ok =
        IsaRefX86Cvttsd2si(0xC1E0000000000000ull, false, &cf[0]) == 0x80000000ull && cf[0] == 0u &&
        IsaRefX86Cvttsd2si(0x41E0000000000000ull, false, &cf[1]) == 0x80000000ull &&
        cf[1] == ISA_X86_MXCSR_IE &&
        IsaRefX86Cvttsd2si(0x7FF0000000000000ull, true, &cf[2]) == 0x8000000000000000ull &&
        cf[2] == ISA_X86_MXCSR_IE &&
        IsaRefX86Cvttsd2si(0xC00E000000000000ull, true, &cf[3]) == (uint64_t)(int64_t)-3 &&
        cf[3] == ISA_X86_MXCSR_PE;

    CHECK_TRUE(SUITE,
               "isa x86: SSE MIN/MAX asymmetry, COMISD/UCOMISD flags, and CVTTSD2SI indefinite match spec",
               CHECK_NONE, minmax_ok && comisd_ok && cvt_ok, "minmax=%d comisd=%d cvt=%d",
               (int)minmax_ok, (int)comisd_ok, (int)cvt_ok);
}

static void CheckA32V6Dsp(void) {
    bool q = false;
    bool ok = true;

    // SSAT #8: in-range keeps Q=0, overflow sets Q=1, sticky Q stays 1 on subsequent in-range op
    ok = ok && IsaRefA32Ssat(100u, 8u, 0u, false, &q) == 100u && !q;
    ok = ok && IsaRefA32Ssat(300u, 8u, 0u, false, &q) == 127u && q;
    ok = ok && IsaRefA32Ssat(50u, 8u, 0u, false, &q) == 50u && q;

    // SSAT with ASR #32 on negative -> -1, Q=0
    q = false;
    ok = ok && IsaRefA32Ssat(0x80000000u, 8u, 32u, true, &q) == 0xFFFFFFFFu && !q;

    // USAT #8: negative clamps to 0 with Q=1; LSL #1 saturates to 255 with Q=1
    q = false;
    ok = ok && IsaRefA32Usat(0xFFFFFFFBu, 8u, 0u, false, &q) == 0u && q;
    q = false;
    ok = ok && IsaRefA32Usat(300u, 8u, 1u, false, &q) == 255u && q;

    // SSAT16 / USAT16 dual 16-bit saturation
    q = false;
    ok = ok && IsaRefA32Ssat16(0xFF00012Cu, 8u, &q) == 0xFF80007Fu && q;
    q = false;
    ok = ok && IsaRefA32Ssat16(0xFFE00020u, 8u, &q) == 0xFFE00020u && !q;
    q = false;
    ok = ok && IsaRefA32Usat16(0xFFFB0190u, 8u, &q) == 0x000000FFu && q;

    // QDADD inner saturation sets Q=1 even when outer sum does not overflow; QDSUB saturates
    q = false;
    ok = ok && IsaRefA32Qdadd(0x80000000u, 0x50000000u, &q) == 0xFFFFFFFFu && q;
    q = false;
    ok = ok && IsaRefA32Qdsub(0x80000000u, 0x40000000u, &q) == 0x80000000u && q;

    // USADA8 4-byte sum of absolute differences
    ok = ok && IsaRefA32Usada8(0x10203040u, 0x15183530u, 100u) == 134u;

    CHECK_TRUE(SUITE,
               "isa a32: ARMv6 DSP SSAT/USAT/SSAT16/USAT16/QDADD/QDSUB sticky Q and USADA8 match spec",
               CHECK_NONE, ok, "ARMv6 DSP reference mismatch");
}

static void CheckPpcFixedPoint(void) {
    bool ov = false, so = false, ca = false;
    bool ok = true;

    // 64-bit addo / nego with sticky SO
    ok = ok && IsaRefPpcAddo64(0x7FFFFFFFFFFFFFFFull, 1ull, &ov, &so) == 0x8000000000000000ull &&
         ov && so;
    ok = ok && IsaRefPpcAddo64(0x7FFFFFFFull, 1ull, &ov, &so) == 0x80000000ull && !ov && so;
    so = false;
    ok = ok && IsaRefPpcNego64(0x8000000000000000ull, &ov, &so) == 0x8000000000000000ull && ov &&
         so;

    // 128-bit carry chain: (-1, -1) + (1, 0) = (0, 0) with CA=1; (0, 0) - (1, 0) = (-1, -1) CA=0
    const uint64_t lo_add = IsaRefPpcAddc64(UINT64_MAX, 1ull, &ca);
    const uint64_t hi_add = IsaRefPpcAdde64(UINT64_MAX, 0ull, &ca);
    ok = ok && lo_add == 0ull && hi_add == 0ull && ca;

    const uint64_t lo_sub = IsaRefPpcSubfc64(1ull, 0ull, &ca);
    const uint64_t hi_sub = IsaRefPpcSubfe64(0ull, 0ull, &ca);
    ok = ok && lo_sub == UINT64_MAX && hi_sub == UINT64_MAX && !ca;

    // rlwinm rotate and wrapping mask (mb=24 > me=7)
    ok = ok && IsaRefPpcRlwinm(0x12345678u, 8u, 0u, 31u) == 0x34567812u;
    ok = ok && IsaRefPpcRlwinm(0x12345678u, 0u, 24u, 7u) == 0x12000078u;

    // sraw / srad XER[CA] rule
    ok = ok && IsaRefPpcSraw(0x80000001u, 31u, &ca) == 0xFFFFFFFFu && ca;
    ok = ok && IsaRefPpcSraw(0x80000001u, 0u, &ca) == 0x80000001u && !ca;
    ok = ok && IsaRefPpcSraw(0x80000000u, 1u, &ca) == 0xC0000000u && !ca;
    ok = ok && IsaRefPpcSraw(4u, 1u, &ca) == 2u && !ca;
    ok = ok && IsaRefPpcSrad(0x8000000000000001ull, 64u, &ca) == UINT64_MAX && ca;

    // cntlzw / cntlzd
    ok = ok && IsaRefPpcCntlzw(0u) == 32u && IsaRefPpcCntlzw(0x80u) == 24u &&
         IsaRefPpcCntlzd(0ull) == 64u && IsaRefPpcCntlzd(0x80ull) == 56u;

    CHECK_TRUE(SUITE,
               "isa ppc: addo/nego SO, 128-bit carry chains, rlwinm wrap, sraw/srad CA, and cntlz match spec",
               CHECK_NONE, ok, "PowerPC fixed-point reference mismatch");
}

static bool U128Eq(IsaU128 a, uint32_t w3, uint32_t w2, uint32_t w1, uint32_t w0) {
    return a.w[0] == w0 && a.w[1] == w1 && a.w[2] == w2 && a.w[3] == w3;
}

static void CheckMipsMmiSimd(void) {
    const IsaU128 r1 = { { 0xFFFFFFFEu, 3u, 0x7FFFFFFFu, 0x80000000u } };
    const IsaU128 r2 = { { 5u, 0xFFFFFFFDu, 1u, 1u } };
    const IsaU128 r3 = { { 0xFFFE0004u, 0x00020003u, 0x0001FFFFu, 0x80007FFFu } };
    const IsaU128 r6 = { { 0xFC15u, 0xFC15u, 0xFC15u, 0xFC15u } };

    bool ok = true;
    ok = ok && U128Eq(IsaRefMipsPaddsw(r1, r2), 0x80000001u, 0x7FFFFFFFu, 0u, 3u);
    ok = ok && U128Eq(IsaRefMipsPsubsw(r1, r2), 0x80000000u, 0x7FFFFFFEu, 6u, 0xFFFFFFF9u);
    ok = ok && U128Eq(IsaRefMipsPadduw(r1, r2), 0x80000001u, 0x80000000u, 0xFFFFFFFFu, 0xFFFFFFFFu);
    ok = ok && U128Eq(IsaRefMipsPsubuw(r1, r2), 0x7FFFFFFFu, 0x7FFFFFFEu, 0u, 0xFFFFFFF9u);
    ok = ok && U128Eq(IsaRefMipsPabsw(r1), 0x7FFFFFFFu, 0x7FFFFFFFu, 3u, 2u);
    ok = ok && U128Eq(IsaRefMipsPabsh(r3), 0x7FFF7FFFu, 0x00010001u, 0x00020003u, 0x00020004u);

    const IsaU128 unpacked = IsaRefMipsPext5(r6);
    ok = ok && U128Eq(unpacked, 0x80F800A8u, 0x80F800A8u, 0x80F800A8u, 0x80F800A8u);
    ok = ok && U128Eq(IsaRefMipsPpac5(unpacked), 0xFC15u, 0xFC15u, 0xFC15u, 0xFC15u);

    ok = ok && U128Eq(IsaRefMipsQfsrv(r1, r2, 4u), 0xFFFFFFFEu, 1u, 1u, 0xFFFFFFFDu);
    ok = ok && U128Eq(IsaRefMipsQfsrv(r1, r2, 0u), 1u, 1u, 0xFFFFFFFDu, 5u);

    ok = ok && IsaRefMipsPlzcwWord(0xF0000000u) == 3u && IsaRefMipsPlzcwWord(1u) == 30u &&
         IsaRefMipsPlzcwWord(0u) == 31u && IsaRefMipsPlzcwWord(0xFFFFFFFFu) == 31u;

    CHECK_TRUE(SUITE,
               "isa mips: R5900 128-bit MMI saturating ops, PEXT5/PPAC5, QFSRV, and PLZCW match spec",
               CHECK_NONE, ok, "R5900 MMI SIMD reference mismatch");
}

static void CheckSh4Fpu(void) {
    uint32_t out = 0u, cause = 0u;
    bool ok = true;

    ok = ok && IsaRefSh4FsrraSpecial(0x00000000u, false, &out, &cause) && out == 0x7F800000u &&
         cause == ISA_SH4_CAUSE_Z;
    ok = ok && IsaRefSh4FsrraSpecial(0x80000000u, false, &out, &cause) && out == 0xFF800000u &&
         cause == ISA_SH4_CAUSE_Z;
    ok = ok && IsaRefSh4FsrraSpecial(0x7F800000u, false, &out, &cause) && out == 0x00000000u &&
         cause == 0u;
    ok = ok && IsaRefSh4FsrraSpecial(0xFF800000u, false, &out, &cause) && out == 0x7FBFFFFFu &&
         cause == ISA_SH4_CAUSE_V;
    ok = ok && IsaRefSh4FsrraSpecial(0xBF800000u, false, &out, &cause) && out == 0x7FBFFFFFu &&
         cause == ISA_SH4_CAUSE_V;
    ok = ok && IsaRefSh4FsrraSpecial(0x00000001u, false, &out, &cause) && out == 0x00000001u &&
         cause == ISA_SH4_CAUSE_E;
    ok = ok && IsaRefSh4FsrraSpecial(0x00000001u, true, &out, &cause) && out == 0x7F800000u &&
         cause == ISA_SH4_CAUSE_Z;
    ok = ok && IsaRefSh4FsrraSpecial(0x7FC00000u, false, &out, &cause) && out == 0x7FBFFFFFu &&
         cause == ISA_SH4_CAUSE_V;
    ok = ok && IsaRefSh4FsrraSpecial(0x7F800001u, false, &out, &cause) && out == 0x7FBFFFFFu &&
         cause == 0u;
    ok = ok && !IsaRefSh4FsrraSpecial(0x3F800000u, false, &out, &cause);

    const uint32_t va[4] = { 0x3F800000u, 0x40000000u, 0x40400000u, 0x40800000u };
    const uint32_t vb[4] = { 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u };
    ok = ok && IsaRefSh4Fipr(va, vb, false, &cause) == 0x41200000u && cause == ISA_SH4_CAUSE_I;

    const uint32_t vinf[4] = { 0x7F800000u, 0u, 0u, 0u };
    const uint32_t v1[4] = { 0x3F800000u, 0u, 0u, 0u };
    ok = ok && IsaRefSh4Fipr(vinf, v1, false, &cause) == 0x7F800000u && cause == 0u;

    const uint32_t vnan[4] = { 0x7FC00000u, 0u, 0u, 0u };
    ok = ok && IsaRefSh4Fipr(vnan, v1, false, &cause) == 0x7FBFFFFFu && cause == ISA_SH4_CAUSE_V;

    CHECK_TRUE(SUITE,
               "isa sh4: FSRRA special/DN rules and FIPR dot product match SH-4 FPU semantics",
               CHECK_NONE, ok, "SH-4 FPU reference mismatch");
}

// Independent closed-form check for 8-bit 68k ASL: V=1 iff the top (count + 1) bits of the
// (8 + count)-bit shifted stream (zeros entering from the right) are not all identical.
static uint32_t M68kAsl8ClosedFormCcr(uint32_t x, unsigned n, unsigned x_in, uint32_t *res_out) {
    const uint32_t res = (n >= 8u) ? 0u : ((x << n) & 0xFFu);
    if (res_out) {
        *res_out = res;
    }
    const uint32_t n_flag = (res >> 7) & 1u;
    const uint32_t z_flag = (res == 0u) ? 1u : 0u;
    if (n == 0u) {
        return ((x_in & 1u) << 4) | (n_flag << 3) | (z_flag << 2);
    }
    const uint32_t c_flag = (n <= 8u) ? ((x >> (8u - n)) & 1u) : 0u;
    // All bits that pass through the MSB position: bits 7 down to max(0, 7 - n), plus a 0 if n >= 8.
    const uint32_t orig_msb = (x >> 7) & 1u;
    uint32_t v_flag = 0u;
    for (unsigned step = 1u; step <= n; ++step) {
        const uint32_t b = (step < 8u) ? ((x >> (7u - step)) & 1u) : 0u;
        if (b != orig_msb) {
            v_flag = 1u;
            break;
        }
    }
    return (c_flag << 4) | (n_flag << 3) | (z_flag << 2) | (v_flag << 1) | c_flag;
}

static void CheckM68kAsl(void) {
    unsigned mismatches = 0u;
    for (unsigned n = 0u; n <= 9u; ++n) {
        const unsigned x_in = (n == 0u) ? 1u : 0u;
        for (uint32_t x = 0u; x < 256u; ++x) {
            uint32_t got_ccr = 0u, want_res = 0u;
            const uint32_t got_res = IsaRefM68kAsl(8u, x, n, x_in, &got_ccr);
            const uint32_t want_ccr = M68kAsl8ClosedFormCcr(x, n, x_in, &want_res);
            if (got_res != want_res || got_ccr != want_ccr) {
                ++mismatches;
            }
        }
    }

    // 16-bit and 32-bit boundary vectors: transient MSB flip (0->1->0) sets V=1!
    uint32_t ccr = 0u;
    const bool b16_1 = IsaRefM68kAsl(16u, 0x4000u, 2u, 0u, &ccr) == 0u &&
                       ccr == (ISA_M68K_CCR_X | ISA_M68K_CCR_Z | ISA_M68K_CCR_V | ISA_M68K_CCR_C);
    const bool b16_2 = IsaRefM68kAsl(16u, 0x2000u, 2u, 0u, &ccr) == 0x8000u &&
                       ccr == (ISA_M68K_CCR_N | ISA_M68K_CCR_V);
    const bool b32_1 = IsaRefM68kAsl(32u, 0x00000001u, 32u, 0u, &ccr) == 0u &&
                       ccr == (ISA_M68K_CCR_X | ISA_M68K_CCR_Z | ISA_M68K_CCR_V | ISA_M68K_CCR_C);
    const bool b32_2 = IsaRefM68kAsl(32u, 0x00000001u, 33u, 0u, &ccr) == 0u &&
                       ccr == (ISA_M68K_CCR_Z | ISA_M68K_CCR_V);
    const bool b32_0 = IsaRefM68kAsl(32u, 0x80000000u, 0u, 1u, &ccr) == 0x80000000u &&
                       ccr == (ISA_M68K_CCR_X | ISA_M68K_CCR_N);

    CHECK_TRUE(SUITE,
               "isa m68k: ASL.{B,W,L} CCR (X N Z V C) matches exhaustive 8-bit and 16/32-bit edge rules",
               CHECK_NONE, mismatches == 0u && b16_1 && b16_2 && b32_1 && b32_2 && b32_0,
               "8-bit mismatches=%u, 16/32=%d%d%d%d%d", (unsigned)mismatches, (int)b16_1, (int)b16_2,
               (int)b32_1, (int)b32_2, (int)b32_0);
}

void RunReferenceIsa(void) {
    CheckA64FzUnderflow();
    CheckA64Fcmp();
    CheckA64FrintAndFcvtz();
    CheckA64LseAtomics();
    CheckAtomicPairJudge();
    CheckX86SseFp();
    CheckA32V6Dsp();
    CheckPpcFixedPoint();
    CheckMipsMmiSimd();
    CheckSh4Fpu();
    CheckM68kAsl();
}
