// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../check.h"
#include "../isawave2ref.h"
#include "../report.h"
#include "tests.h"

// Wave-2 CPU and GPU shader ISA reference judges: RISC-V RV64I, PowerPC AltiVec/VMX, SPU ALU,
// x86-64 AVX/FMA, ARMv7/Thumb-2, Z80, 6502/65C02/65C816, MC6809, and SM53/SM86, GCN, RDNA,
// R700, PICA200, RSX, and GX shader/FIFO encodings and semantics.

static const char *const SUITE = "reference";

static struct {
    IsaZ80Cpu z80;
    Isa6502Cpu m6502;
    Isa6809Cpu m6809;
    IsaGxState gx;
} g_isa2;

static bool Vec128Eq(IsaVec128 a, IsaVec128 b) {
    return a.w[0] == b.w[0] && a.w[1] == b.w[1] && a.w[2] == b.w[2] && a.w[3] == b.w[3];
}

static bool Vec256Eq(IsaVec256 a, IsaVec256 b) {
    for (uint32_t i = 0; i < 8u; ++i) {
        if (a.w[i] != b.w[i]) return false;
    }
    return true;
}

static uint32_t F32Bits(float f) {
    uint32_t u = 0;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static void CheckRv64Encoding(void) {
    const uint32_t got[10] = {
        IsaRv64EncodeR(ISA_RV64_ADD, 1, 2, 3),
        IsaRv64EncodeI(ISA_RV64_ADDI, 5, 6, -7),
        IsaRv64EncodeR(ISA_RV64_SUB, 7, 8, 9),
        IsaRv64EncodeR(ISA_RV64_AND, 10, 11, 12),
        IsaRv64EncodeR(ISA_RV64_OR, 13, 14, 15),
        IsaRv64EncodeR(ISA_RV64_XOR, 16, 17, 18),
        IsaRv64EncodeR(ISA_RV64_SLL, 19, 20, 21),
        IsaRv64EncodeI(ISA_RV64_LD, 22, 23, -16),
        IsaRv64EncodeS(25, 24, 40),
        IsaRv64EncodeB(1, 0, -8),
    };
    static const uint32_t WANT[10] = {
        0x003100B3u, 0xFF930293u, 0x409403B3u, 0x00C5F533u, 0x00F766B3u,
        0x0128C833u, 0x015A19B3u, 0xFF0BBB03u, 0x038CB423u, 0xFE009CE3u,
    };
    static const IsaRv64Op OPS[10] = {
        ISA_RV64_ADD, ISA_RV64_ADDI, ISA_RV64_SUB, ISA_RV64_AND, ISA_RV64_OR,
        ISA_RV64_XOR, ISA_RV64_SLL,  ISA_RV64_LD,  ISA_RV64_SD,  ISA_RV64_BNE,
    };
    bool ok = (IsaRv64Decode(0u) == ISA_RV64_ILL);
    for (uint32_t i = 0; i < 10u; ++i) {
        if (got[i] != WANT[i] || IsaRv64Decode(got[i]) != OPS[i]) ok = false;
    }
    CHECK_TRUE(SUITE, "isawave2: rv64 encoding, decoding, and round-trip against independent words",
               CHECK_NONE, ok, "rv64 encode/decode mismatch");
}

static void CheckRv64Semantics(void) {
    IsaRv64Cpu cpu;
    memset(&cpu, 0, sizeof(cpu));
    cpu.pc = 0x1000u;
    cpu.mem_base = 0x1FE0u;
    cpu.x[1] = 0xFFFFFFFFFFFFFFFFull;
    cpu.x[2] = 5ull;
    cpu.x[3] = 0x8000000000000000ull;
    cpu.x[4] = 70ull;
    cpu.x[5] = 0x0102030405060708ull;
    cpu.x[6] = 0x2000ull;

    bool ok = true;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_ADD, 10, 1, 2));
    ok = ok && cpu.x[10] == 4ull;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_ADD, 10, 3, 3));
    ok = ok && cpu.x[10] == 0ull;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_SUB, 10, 2, 1));
    ok = ok && cpu.x[10] == 6ull;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_SUB, 10, 0, 2));
    ok = ok && cpu.x[10] == 0xFFFFFFFFFFFFFFFBull;
    IsaRv64Step(&cpu, IsaRv64EncodeI(ISA_RV64_ADDI, 11, 2, -2048));
    ok = ok && cpu.x[11] == 0xFFFFFFFFFFFFF805ull;
    IsaRv64Step(&cpu, IsaRv64EncodeI(ISA_RV64_ADDI, 11, 0, 2047));
    ok = ok && cpu.x[11] == 2047ull;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_AND, 12, 1, 4));
    ok = ok && cpu.x[12] == 70ull;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_OR, 12, 3, 2));
    ok = ok && cpu.x[12] == 0x8000000000000005ull;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_XOR, 12, 1, 2));
    ok = ok && cpu.x[12] == 0xFFFFFFFFFFFFFFFAull;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_SLL, 13, 2, 4));
    ok = ok && cpu.x[13] == 320ull;
    IsaRv64Step(&cpu, IsaRv64EncodeR(ISA_RV64_SLL, 13, 1, 2));
    ok = ok && cpu.x[13] == 0xFFFFFFFFFFFFFFE0ull;
    IsaRv64Step(&cpu, IsaRv64EncodeI(ISA_RV64_ADDI, 0, 2, 1));
    ok = ok && cpu.x[0] == 0ull;
    IsaRv64Step(&cpu, IsaRv64EncodeS(6, 5, -8));
    ok = ok && cpu.mem[0x18] == 8u && cpu.mem[0x1F] == 1u;
    IsaRv64Step(&cpu, IsaRv64EncodeI(ISA_RV64_LD, 14, 6, -8));
    ok = ok && cpu.x[14] == 0x0102030405060708ull;
    IsaRv64Step(&cpu, IsaRv64EncodeB(1, 2, -8));
    ok = ok && cpu.npc == 0xFF8ull;
    IsaRv64Step(&cpu, IsaRv64EncodeB(2, 2, -8));
    ok = ok && cpu.npc == 0x1004ull;
    IsaRv64Step(&cpu, 0u);
    ok = ok && cpu.exc == 1u;
    CHECK_TRUE(SUITE, "isawave2: rv64 integer, shift, memory, branch, and x0 semantics",
               CHECK_NONE, ok, "rv64 semantics mismatch");
}

static void CheckVmxInteger(void) {
    const IsaVec128 v1 = {{0x00010203u, 0x04050607u, 0x08090A0Bu, 0x0C0D0E0Fu}};
    const IsaVec128 v2 = {{0xF0F1F2F3u, 0xF4F5F6F7u, 0xF8F9FAFBu, 0xFCFDFEFFu}};
    const IsaVec128 v5 = {{0x7FFF8000u, 0x00010002u, 0x7FFFFFFFu, 0x80000000u}};
    bool sat = false;
    bool ok = true;
    ok = ok && Vec128Eq(IsaVmxAddUbm(v1, v2),
                        (IsaVec128){{0xF0F2F4F6u, 0xF8FAFCFEu, 0x00020406u, 0x080A0C0Eu}});
    ok = ok && Vec128Eq(IsaVmxAddUbs(v1, v2, &sat),
                        (IsaVec128){{0xF0F2F4F6u, 0xF8FAFCFEu, 0xFFFFFFFFu, 0xFFFFFFFFu}}) &&
         sat;
    sat = false;
    ok = ok && Vec128Eq(IsaVmxSubUbs(v1, v2, &sat), (IsaVec128){{0u, 0u, 0u, 0u}}) && sat;
    sat = false;
    ok = ok && Vec128Eq(IsaVmxAddSbs(v2, v2, &sat),
                        (IsaVec128){{0xE0E2E4E6u, 0xE8EAECEEu, 0xF0F2F4F6u, 0xF8FAFCFEu}}) &&
         !sat;
    ok = ok && Vec128Eq(IsaVmxAvgUb(v1, v2),
                        (IsaVec128){{0x78797A7Bu, 0x7C7D7E7Fu, 0x80818283u, 0x84858687u}});
    ok = ok && Vec128Eq(IsaVmxPerm(v1, v2, v2), v2);
    ok = ok && Vec128Eq(IsaVmxMrghb(v1, v2),
                        (IsaVec128){{0x00F001F1u, 0x02F203F3u, 0x04F405F5u, 0x06F607F7u}});
    ok = ok && Vec128Eq(IsaVmxSldoi(v1, v2, 5u),
                        (IsaVec128){{0x05060708u, 0x090A0B0Cu, 0x0D0E0FF0u, 0xF1F2F3F4u}});
    ok = ok && Vec128Eq(IsaVmxPkuhum(v1, v2),
                        (IsaVec128){{0x01030507u, 0x090B0D0Fu, 0xF1F3F5F7u, 0xF9FBFDFFu}});
    sat = false;
    ok = ok && Vec128Eq(IsaVmxPkshss(v5, v2, &sat),
                        (IsaVec128){{0x7F800102u, 0x7FFF8000u, 0x80808080u, 0x80808080u}}) &&
         sat;
    ok = ok && Vec128Eq(IsaVmxUpkhsb(v2),
                        (IsaVec128){{0xFFF0FFF1u, 0xFFF2FFF3u, 0xFFF4FFF5u, 0xFFF6FFF7u}});
    ok = ok && Vec128Eq(IsaVmxSel(v1, v2, (IsaVec128){{0xFFFFFFFFu, 0u, 0xFFFFFFFFu, 0u}}),
                        (IsaVec128){{0xF0F1F2F3u, 0x04050607u, 0xF8F9FAFBu, 0x0C0D0E0Fu}});
    CHECK_TRUE(SUITE, "isawave2: ppc altivec integer saturation, permute, pack, and merge",
               CHECK_NONE, ok, "vmx integer mismatch");
}

/// Holds the lanes of `got` that `lanes` names (bit 0 the first) to `want`, and says the first that differs.
static bool VmxLanes(const char *what, IsaVec128 got, IsaVec128 want, unsigned lanes, char *said, size_t size) {
    for (unsigned i = 0; i < 4u; ++i) {
        if ((lanes & (1u << i)) != 0u && got.w[i] != want.w[i]) {
            snprintf(said, size, "%s: lane %u is 0x%08X, expected 0x%08X", what, i, (unsigned)got.w[i],
                     (unsigned)want.w[i]);
            return false;
        }
    }
    return true;
}

static void CheckVmxFloat(void) {
    const IsaVec128 v3 = {{0x3F800000u, 0xC0200000u, 0x00000001u, 0xFF800001u}};
    const IsaVec128 v4 = {{0x40000000u, 0x3F000000u, 0x40400000u, 0x3F800000u}};
    const IsaVec128 v7 = {{0x40200000u, 0xC0200000u, 0x3F400000u, 0xBE800000u}};
    const IsaVec128 den = {{0x00400000u, 0x00400000u, 0x00400000u, 0x00400000u}};
    const IsaVec128 zero = {{0u, 0u, 0u, 0u}};
    char said[128] = "every lane as expected";
    const bool ok =
        VmxLanes("vaddfp", IsaVmxAddFp(v3, v4, false),
                 (IsaVec128){{F32Bits(3.0f), F32Bits(-2.0f), F32Bits(3.0f), 0x7FC00000u}}, 0xFu, said, sizeof(said)) &&
        VmxLanes("vmaddfp", IsaVmxMaddFp(v3, v4, v4, false),
                 (IsaVec128){{F32Bits(4.0f), F32Bits(-0.75f), 0u, 0u}}, 0x3u, said, sizeof(said)) &&
        // NJ=1 flushes denormal inputs to zero: 0x00000001 + 0x00000001 -> +0.0f
        VmxLanes("vaddfp with NJ", IsaVmxAddFp(v3, v3, true), zero, 0x4u, said, sizeof(said)) &&
        VmxLanes("vmaddfp with NJ", IsaVmxMaddFp(v3, den, den, true), zero, 0x5u, said, sizeof(said)) &&
        // Rounding modes on [2.5, -2.5, 0.75, -0.25]
        VmxLanes("vrfin", IsaVmxRoundFp(v7, 0u),
                 (IsaVec128){{F32Bits(2.0f), F32Bits(-2.0f), F32Bits(1.0f), F32Bits(0.0f)}}, 0xFu, said, sizeof(said)) &&
        VmxLanes("vrfiz", IsaVmxRoundFp(v7, 1u),
                 (IsaVec128){{F32Bits(2.0f), F32Bits(-2.0f), F32Bits(0.0f), F32Bits(-0.0f)}}, 0xFu, said, sizeof(said)) &&
        VmxLanes("vrfip", IsaVmxRoundFp(v7, 2u),
                 (IsaVec128){{F32Bits(3.0f), F32Bits(-2.0f), F32Bits(1.0f), F32Bits(-0.0f)}}, 0xFu, said, sizeof(said)) &&
        VmxLanes("vrfim", IsaVmxRoundFp(v7, 3u),
                 (IsaVec128){{F32Bits(2.0f), F32Bits(-3.0f), F32Bits(0.0f), F32Bits(-1.0f)}}, 0xFu, said, sizeof(said));
    CHECK_TRUE(SUITE, "isawave2: ppc altivec float lanes, rounding, and non-Java denormal flush",
               CHECK_NONE, ok, "%s", said);
}

static void CheckSpuAlu(void) {
    const IsaVec128 va = {{0x80000001u, 0x7FFFFFFFu, 0x0000FFFFu, 0x12345678u}};
    const IsaVec128 vb = {{0xFFFFFFFFu, 0x00000001u, 0x00010002u, 0x87654321u}};
    const IsaVec128 vctl = {{0x00111F10u, 0x80C0E003u, 0x04050607u, 0x18191A1Bu}};
    bool ok = true;
    ok = ok && Vec128Eq(IsaSpuAddW(va, vb),
                        (IsaVec128){{0x80000000u, 0x80000000u, 0x00020001u, 0x99999999u}});
    ok = ok && Vec128Eq(IsaSpuSubFromW(va, vb),
                        (IsaVec128){{0x7FFFFFFEu, 0x80000002u, 0x00000003u, 0x7530ECA9u}});
    ok = ok && Vec128Eq(IsaSpuCarryGen(va, vb), (IsaVec128){{1u, 0u, 0u, 0u}});
    ok = ok && Vec128Eq(IsaSpuBorrowGen(va, vb), (IsaVec128){{1u, 0u, 1u, 1u}});
    ok = ok && Vec128Eq(IsaSpuMpy(va, vb),
                        (IsaVec128){{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFEu, 0x16AC8D78u}});
    ok = ok && Vec128Eq(IsaSpuMpyhhu(va, vb),
                        (IsaVec128){{0x7FFF8000u, 0x00000000u, 0x00000000u, 0x09A09A84u}});
    ok = ok && Vec128Eq(IsaSpuShufb(va, vb, vctl),
                        (IsaVec128){{0x80FF21FFu, 0x00FF8001u, 0x7FFFFFFFu, 0x00010002u}});
    ok = ok && Vec128Eq(IsaSpuClz(va), (IsaVec128){{0u, 1u, 16u, 3u}});
    ok = ok && Vec128Eq(IsaSpuCntb(va),
                        (IsaVec128){{0x01000001u, 0x07080808u, 0x00000808u, 0x02030404u}});
    ok = ok && Vec128Eq(IsaSpuAbsdb(va, vb),
                        (IsaVec128){{0x7FFFFFFEu, 0x7FFFFFFEu, 0x0001FFFDu, 0x75311357u}});
    ok = ok && Vec128Eq(IsaSpuAvgb(va, vb),
                        (IsaVec128){{0xC0808080u, 0x40808080u, 0x00018081u, 0x4D4D4D4Du}});
    ok = ok && Vec128Eq(IsaSpuRotqbyi(va, 3u),
                        (IsaVec128){{0x017FFFFFu, 0xFF0000FFu, 0xFF123456u, 0x78800000u}});
    CHECK_TRUE(SUITE, "isawave2: spu integer lanes, shufb, quadword rotates, and carry-generate",
               CHECK_NONE, ok, "spu alu mismatch");
}

static void CheckX86AvxInt(void) {
    const IsaVec256 a = {{1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u}};
    const IsaVec256 b = {{9u, 10u, 11u, 12u, 13u, 14u, 15u, 16u}};
    bool ok = true;
    // shufps imm 0xB1 on [1,2,3,4], [5,6,7,8] -> [2,1,8,7]
    const IsaVec256 sh = IsaX86Shufps128((IsaVec256){{1u, 2u, 3u, 4u, 0, 0, 0, 0}},
                                         (IsaVec256){{5u, 6u, 7u, 8u, 0, 0, 0, 0}}, 0xB1u);
    ok = ok && sh.w[0] == 2u && sh.w[1] == 1u && sh.w[2] == 8u && sh.w[3] == 7u;
    ok = ok && Vec256Eq(IsaX86Vunpcklps256(a, b),
                        (IsaVec256){{1u, 9u, 2u, 10u, 5u, 13u, 6u, 14u}});
    ok = ok && Vec256Eq(IsaX86Vpalignr256(a, b, 12u),
                        (IsaVec256){{12u, 1u, 2u, 3u, 16u, 5u, 6u, 7u}});
    ok = ok && Vec256Eq(IsaX86Vpavgb256(
                            (IsaVec256){{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                                         0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu}},
                            (IsaVec256){{0x02020202u, 0x02020202u, 0x02020202u, 0x02020202u,
                                         0x02020202u, 0x02020202u, 0x02020202u, 0x02020202u}}),
                        (IsaVec256){{0x81818181u, 0x81818181u, 0x81818181u, 0x81818181u,
                                     0x81818181u, 0x81818181u, 0x81818181u, 0x81818181u}});
    // VEX 128-bit zeroes upper half; legacy SSE keeps upper half
    const IsaVec256 all_ff = {{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                               0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu}};
    const IsaVec256 ones = {{1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u}};
    ok = ok && Vec256Eq(IsaX86Vpaddd(all_ff, ones, a, true),
                        (IsaVec256){{2u, 3u, 4u, 5u, 0u, 0u, 0u, 0u}});
    ok = ok && Vec256Eq(IsaX86Vpaddd(all_ff, all_ff, ones, false),
                        (IsaVec256){{0u, 0u, 0u, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                                     0xFFFFFFFFu}});
    ok = ok && Vec256Eq(IsaX86Vpermd256((IsaVec256){{7u, 6u, 5u, 4u, 3u, 2u, 1u, 0u}},
                                        (IsaVec256){{10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u}}),
                        (IsaVec256){{17u, 16u, 15u, 14u, 13u, 12u, 11u, 10u}});
    ok = ok && Vec256Eq(IsaX86Vperm2i128(a, b, 0x21u),
                        (IsaVec256){{5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u}});
    // VPTERNLOGD across 10 immediates: 0x00=0, 0xFF=~0, 0x96=a^b^c, 0xCA=(a?b:c)
    const IsaVec128 ta = {{0x76543210u, 0xFEDCBA98u, 0x89ABCDEFu, 0x01234567u}};
    const IsaVec128 tb = {{0x0000FFFFu, 0xAAAAAAAAu, 0xCCCCCCCCu, 0xF0F0F0F0u}};
    const IsaVec128 tc = {{0x01234567u, 0x96969696u, 0x3C3C3C3Cu, 0x5A5A5A5Au}};
    ok = ok && Vec128Eq(IsaX86Vpternlogd(ta, tb, tc, 0x00u), (IsaVec128){{0u, 0u, 0u, 0u}});
    ok = ok && Vec128Eq(IsaX86Vpternlogd(ta, tb, tc, 0xFFu),
                        (IsaVec128){{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu}});
    const IsaVec128 x3 = IsaX86Vpternlogd(ta, tb, tc, 0x96u);
    const IsaVec128 mux = IsaX86Vpternlogd(ta, tb, tc, 0xCAu);
    for (uint32_t i = 0; i < 4u; ++i) {
        if (x3.w[i] != (ta.w[i] ^ tb.w[i] ^ tc.w[i])) ok = false;
        if (mux.w[i] != ((ta.w[i] & tb.w[i]) | (~ta.w[i] & tc.w[i]))) ok = false;
    }
    CHECK_TRUE(SUITE, "isawave2: x86-64 avx integer lanes, cross-lane permutes, and upper-half zeroing",
               CHECK_NONE, ok, "x86 avx integer mismatch");
}

static void CheckX86AvxFma(void) {
    const uint64_t one = 0x3FF0000000000000ull;
    const uint64_t neg_one = 0xBFF0000000000000ull;
    const uint64_t eps = 0x3C30000000000000ull; // 2^-60
    uint32_t mxcsr = 0x1F80u;
    bool ok = true;
    ok = ok && IsaX86AddSdRound(one, eps, 2u, true, &mxcsr) == 0x3FF0000000000001ull &&
         mxcsr == 0x1F80u;
    ok = ok && IsaX86AddSdRound(one, eps, 3u, true, &mxcsr) == one && mxcsr == 0x1F80u;
    ok = ok && IsaX86AddSdRound(one, eps, 0u, false, &mxcsr) == one && mxcsr == 0x1FA0u;
    mxcsr = 0x1F80u;
    ok = ok && IsaX86FmaSdRound(one, neg_one, eps, 3u, true, &mxcsr) == 0xBFEFFFFFFFFFFFFFull &&
         mxcsr == 0x1F80u;
    ok = ok && IsaX86FmaSdRound(one, neg_one, eps, 1u, true, &mxcsr) == neg_one && mxcsr == 0x1F80u;
    // vcvtsi2ss 2^24 + 1: rn-sae rounds to even (0x4B800000), ru-sae rounds up (0x4B800001)
    ok = ok && IsaX86CvtSi2SsRound(0x01000001, 0u) == 0x4B800000u;
    ok = ok && IsaX86CvtSi2SsRound(0x01000001, 2u) == 0x4B800001u;
    CHECK_TRUE(SUITE, "isawave2: x86-64 avx/fma scalar rounding, embedded sae, and mxcsr flags",
               CHECK_NONE, ok, "x86 fma/sae mismatch");
}

static void CheckArmV7Thumb2(void) {
    bool ok = true;
    // ARMv7-A (Cortex-A9): SDIV, LDA, LDAEX, VFPv4 VFMA, ARMv8 VSELEQ/VRINTM/VMAXNM/CRC32/AESE undef
    ok = ok && IsaArmV7ClassifyA32(0xE710F211u, 0u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xE1910C9Fu, 0u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xE1910E9Fu, 0u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xEEA00A81u, 0u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xFE000A81u, 0u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xFEBB0A60u, 0u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xFE800A81u, 0u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xE1010042u, 0u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xF3B00302u, 0u) == ISA_ARM_UNDEF;
    // Supported v7-A instructions + FPSCR Len!=0 trap
    ok = ok && IsaArmV7ClassifyA32(0xE320F005u, 0u) == ISA_ARM_NOP_HINT;
    ok = ok && IsaArmV7ClassifyA32(0xE1910F9Fu, 0u) == ISA_ARM_LDREX;
    ok = ok && IsaArmV7ClassifyA32(0xE1812F93u, 0u) == ISA_ARM_STREX;
    ok = ok && IsaArmV7ClassifyA32(0xEE300A81u, 0u) == ISA_ARM_VADD_F32;
    ok = ok && IsaArmV7ClassifyA32(0xEE300A81u, 0xFFF7009Fu) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyA32(0xEEB20A60u, 0u) == ISA_ARM_VCVTB_F32_F16;
    ok = ok && IsaArmV7ClassifyA32(0xF2010F12u, 0u) == ISA_ARM_VRECPS_F32;
    // T32 literal loads, hints, and UDIV undef
    ok = ok && IsaArmV7ClassifyT32(0xFBB1u, 0xF0F2u) == ISA_ARM_UNDEF;
    ok = ok && IsaArmV7ClassifyT32(0xF85Fu, 0x1008u) == ISA_ARM_T32_LDR_LIT;
    ok = ok && IsaArmV7ClassifyT32(0xF81Fu, 0x1008u) == ISA_ARM_T32_LDRB_LIT;
    ok = ok && IsaArmV7ClassifyT32(0xF93Fu, 0x1008u) == ISA_ARM_T32_LDRSH_LIT;
    ok = ok && IsaArmV7ClassifyT32(0xF81Fu, 0xF00Fu) == ISA_ARM_NOP_HINT;
    // VFPv3 half-precision & VRECPS.F32 rounded product
    ok = ok && IsaArmF16ToF32(0x3C00u) == 0x3F800000u;
    ok = ok && IsaArmV7VrecpsF32(0x3F800800u, 0x3F800800u) == 0x3F7FE000u;
    CHECK_TRUE(SUITE, "isawave2: armv7 and thumb-2 decode, literal loads, vfpv3, and v7 feature gates",
               CHECK_NONE, ok, "armv7/thumb-2 mismatch");
}

static void CheckZ80(void) {
    IsaZ80Cpu *c = &g_isa2.z80;
    bool ok = true;
    // 1. DJNZ sum 1..5 = 15 + HALT
    IsaZ80Reset(c);
    static const uint8_t P1[] = {0x3E, 0x00, 0x06, 0x05, 0x80, 0x10, 0xFD, 0x76};
    memcpy(c->mem, P1, sizeof(P1));
    for (int i = 0; i < 30; ++i) IsaZ80Step(c);
    ok = ok && c->a == 15u && c->b == 0u && c->halt == 1u;
    // 2. DAA: 0x19 + 0x28 = 0x47
    IsaZ80Reset(c);
    static const uint8_t P2[] = {0x3E, 0x19, 0xC6, 0x28, 0x27};
    memcpy(c->mem, P2, sizeof(P2));
    for (int i = 0; i < 3; ++i) IsaZ80Step(c);
    ok = ok && c->a == 0x47u;
    // 3. EX AF,AF' and EXX
    IsaZ80Reset(c);
    static const uint8_t P3[] = {0x3E, 0x12, 0x08, 0x3E, 0x34, 0x08, 0x01, 0xAA, 0xBB, 0xD9,
                                 0x01, 0xCC, 0xDD, 0xD9};
    memcpy(c->mem, P3, sizeof(P3));
    for (int i = 0; i < 8; ++i) IsaZ80Step(c);
    ok = ok && c->a == 0x12u && c->a2 == 0x34u && (((uint16_t)c->b << 8) | c->c) == 0xBBAAu &&
         (((uint16_t)c->b2 << 8) | c->c2) == 0xDDCCu;
    // 4. DD CB SET 4 + undocumented SLA (IX+2), B
    IsaZ80Reset(c);
    static const uint8_t P4[] = {0xDD, 0x21, 0x00, 0x10, 0xDD, 0x36, 0x02, 0x05, 0xDD, 0xCB, 0x02,
                                 0xE6, 0xDD, 0xCB, 0x02, 0x20, 0xDD, 0x7E, 0x02};
    memcpy(c->mem, P4, sizeof(P4));
    for (int i = 0; i < 5; ++i) IsaZ80Step(c);
    ok = ok && c->mem[0x1002] == 0x2Au && c->b == 0x2Au && c->a == 0x2Au;
    // 5. ED LDIR + SBC HL, DE
    IsaZ80Reset(c);
    c->mem[0x2000] = 0x11u; c->mem[0x2001] = 0x22u; c->mem[0x2002] = 0x33u; c->mem[0x2003] = 0x44u;
    static const uint8_t P5[] = {0x21, 0x00, 0x20, 0x11, 0x10, 0x20, 0x01, 0x04, 0x00, 0xED, 0xB0,
                                 0xB7, 0xED, 0x52};
    memcpy(c->mem, P5, sizeof(P5));
    for (int i = 0; i < 9; ++i) IsaZ80Step(c);
    ok = ok && c->mem[0x2010] == 0x11u && c->mem[0x2013] == 0x44u && c->b == 0u && c->c == 0u &&
         (((uint16_t)c->h << 8) | c->l) == 0xFFF0u && (c->f & 1u) == 1u;
    // 6. EI delay + IM 1 + NMI + WZ tracking
    IsaZ80Reset(c);
    c->sp = 0x2000u; c->irq = 1u;
    static const uint8_t P6[] = {0xED, 0x56, 0xFB, 0x3E, 0x77, 0x00};
    memcpy(c->mem, P6, sizeof(P6));
    c->mem[0x38] = 0x3Cu; c->mem[0x39] = 0xC9u;
    for (int i = 0; i < 3; ++i) IsaZ80Step(c);
    ok = ok && c->a == 0x77u;
    IsaZ80Step(c);
    ok = ok && c->pc == 0x0038u;
    c->irq = 0u;
    IsaZ80Step(c); IsaZ80Step(c);
    ok = ok && c->a == 0x78u && c->pc == 5u;
    // WZ tracking: LD A, (28FFh) -> WZ=2900h; LD (12FFh), A -> WZ=4200h; LD A, (BC) -> WZ=1300h
    IsaZ80Reset(c);
    c->mem[0x28FF] = 0x42u;
    static const uint8_t P8[] = {0x3A, 0xFF, 0x28, 0x32, 0xFF, 0x12, 0x01, 0xFF, 0x12, 0x02, 0x0A};
    memcpy(c->mem, P8, sizeof(P8));
    IsaZ80Step(c); ok = ok && c->wz == 0x2900u;
    IsaZ80Step(c); ok = ok && c->wz == 0x4200u;
    IsaZ80Step(c); IsaZ80Step(c); ok = ok && c->wz == 0x4200u;
    IsaZ80Step(c); ok = ok && c->wz == 0x1300u;
    CHECK_TRUE(SUITE, "isawave2: z80 alu, daa, ix/dd-cb indexed bit ops, ldir, and wz tracking",
               CHECK_NONE, ok, "z80 semantics mismatch");
}

static void Check6502(void) {
    Isa6502Cpu *c = &g_isa2.m6502;
    bool ok = true;
    // Binary ADC overflow: $50 + $50 = $A0, V=1, N=1, C=0
    Isa6502Init(c, ISA_6502_NMOS, 0x50u, 0u, 0u, 0x20u);
    c->mem[0x200] = 0x69u; c->mem[0x201] = 0x50u;
    Isa6502Step(c);
    ok = ok && c->a == 0xA0u && (c->p & 0xC1u) == 0xC0u;
    // NMOS decimal ADC: $58 + $46 + 1 = $05, C=1; $99 + $01 = $00, C=1, Z=0, N=1
    Isa6502Init(c, ISA_6502_NMOS, 0x58u, 0u, 0u, 0x29u);
    c->mem[0x200] = 0x69u; c->mem[0x201] = 0x46u;
    Isa6502Step(c);
    ok = ok && c->a == 0x05u && (c->p & 1u) == 1u;
    Isa6502Init(c, ISA_6502_NMOS, 0x99u, 0u, 0u, 0x28u);
    c->mem[0x200] = 0x69u; c->mem[0x201] = 0x01u;
    Isa6502Step(c);
    ok = ok && c->a == 0x00u && (c->p & 0x83u) == 0x81u;
    // 2A03 ignores D flag: $99 + $01 = $9A
    Isa6502Init(c, ISA_6502_2A03, 0x99u, 0u, 0u, 0x28u);
    c->mem[0x200] = 0x69u; c->mem[0x201] = 0x01u;
    Isa6502Step(c);
    ok = ok && c->a == 0x9Au && (c->p & 0x08u) == 0x08u;
    // 65C02 decimal $99 + $01 = $00 with valid Z=1, N=0
    Isa6502Init(c, ISA_6502_65C02, 0x99u, 0u, 0u, 0x28u);
    c->mem[0x200] = 0x69u; c->mem[0x201] = 0x01u;
    Isa6502Step(c);
    ok = ok && c->a == 0x00u && (c->p & 0x83u) == 0x03u;
    // JMP ($02FF): NMOS wraps page ($6C34), 65C02 carries ($1234)
    Isa6502Init(c, ISA_6502_NMOS, 0u, 0u, 0u, 0x20u);
    c->mem[0x200] = 0x6Cu; c->mem[0x201] = 0xFFu; c->mem[0x202] = 0x02u;
    c->mem[0x2FF] = 0x34u; c->mem[0x300] = 0x12u;
    Isa6502Step(c);
    ok = ok && c->pc == 0x6C34u;
    Isa6502Init(c, ISA_6502_65C02, 0u, 0u, 0u, 0x20u);
    c->mem[0x200] = 0x6Cu; c->mem[0x201] = 0xFFu; c->mem[0x202] = 0x02u;
    c->mem[0x2FF] = 0x34u; c->mem[0x300] = 0x12u;
    Isa6502Step(c);
    ok = ok && c->pc == 0x1234u;
    // BRK clears D on 65C02; undocumented LAX/DCP/SBX on NMOS; TSB/STZ/PHX/PLY on 65C02
    Isa6502Init(c, ISA_6502_65C02, 0u, 0u, 0u, 0x28u);
    c->mem[0x200] = 0x00u; c->mem[0xFFFE] = 0x00u; c->mem[0xFFFF] = 0x30u;
    Isa6502Step(c);
    ok = ok && c->pc == 0x3000u && (c->p & 0x0Cu) == 0x04u;
    Isa6502Init(c, ISA_6502_NMOS, 0x1Fu, 0x30u, 0u, 0x20u);
    c->mem[0x200] = 0xCBu; c->mem[0x201] = 0x01u;
    Isa6502Step(c);
    ok = ok && c->x == 0x0Fu && (c->p & 1u) == 1u;
    Isa6502Init(c, ISA_6502_65C02, 0xF0u, 0x81u, 0u, 0x20u);
    c->mem[0x10] = 0x0Fu;
    c->mem[0x200] = 0x04u; c->mem[0x201] = 0x10u; // TSB $10
    c->mem[0x202] = 0xDAu; c->mem[0x203] = 0x7Au; // PHX; PLY
    Isa6502Step(c); Isa6502Step(c); Isa6502Step(c);
    ok = ok && c->mem[0x10] == 0xFFu && c->y == 0x81u;
    CHECK_TRUE(SUITE, "isawave2: 6502 decimal quirks, indirect jmp wrap, undocumented ops, and 65c02",
               CHECK_NONE, ok, "6502/65c02 mismatch");
}

static void Check65816(void) {
    Isa6502Cpu *c = &g_isa2.m6502;
    bool ok = true;
    // Native 16-bit ADC: $1234 + $0001 = $1235
    Isa6502Init(c, ISA_6502_65C816, 0u, 0u, 0u, 0x30u);
    static const uint8_t P1[] = {0x18, 0xFB, 0xC2, 0x31, 0xA9, 0x34, 0x12, 0x69, 0x01, 0x00};
    memcpy(&c->mem[0x200], P1, sizeof(P1));
    for (int i = 0; i < 5; ++i) Isa6502Step(c);
    ok = ok && c->a == 0x1235u && c->emu == 0u;
    // 16-bit BCD ADC: $0999 + $0001 = $1000
    Isa6502Init(c, ISA_6502_65C816, 0u, 0u, 0u, 0x30u);
    static const uint8_t P2[] = {0x18, 0xFB, 0xC2, 0x31, 0xF8, 0xA9, 0x99, 0x09, 0x69, 0x01, 0x00};
    memcpy(&c->mem[0x200], P2, sizeof(P2));
    for (int i = 0; i < 6; ++i) Isa6502Step(c);
    ok = ok && c->a == 0x1000u;
    // XBA swaps B and A: $1234 -> $3412
    Isa6502Init(c, ISA_6502_65C816, 0u, 0u, 0u, 0x30u);
    static const uint8_t P3[] = {0x18, 0xFB, 0xC2, 0x30, 0xA9, 0x34, 0x12, 0xEB};
    memcpy(&c->mem[0x200], P3, sizeof(P3));
    for (int i = 0; i < 5; ++i) Isa6502Step(c);
    ok = ok && c->a == 0x3412u;
    // JSL $010300 -> RTL returns to $00:0206
    Isa6502Init(c, ISA_6502_65C816, 0u, 0u, 0u, 0x30u);
    static const uint8_t P4[] = {0x18, 0xFB, 0x22, 0x00, 0x03, 0x01};
    memcpy(&c->mem[0x200], P4, sizeof(P4));
    c->mem[0x010300] = 0x6Bu;
    for (int i = 0; i < 4; ++i) Isa6502Step(c);
    ok = ok && c->pbr == 0u && c->pc == 0x0206u;
    // PEA $1234; PLD; TDC -> D=$1234, A=$1234
    Isa6502Init(c, ISA_6502_65C816, 0u, 0u, 0u, 0x30u);
    static const uint8_t P5[] = {0x18, 0xFB, 0xF4, 0x34, 0x12, 0x2B, 0x7B};
    memcpy(&c->mem[0x200], P5, sizeof(P5));
    for (int i = 0; i < 5; ++i) Isa6502Step(c);
    ok = ok && c->d == 0x1234u && c->a == 0x1234u;
    // MVN copies 2 bytes from bank $02:$0010 to $03:$0020
    Isa6502Init(c, ISA_6502_65C816, 0u, 0u, 0u, 0x30u);
    static const uint8_t P6[] = {0x18, 0xFB, 0xC2, 0x30, 0xA9, 0x01, 0x00, 0xA2, 0x10, 0x00,
                                 0xA0, 0x20, 0x00, 0x54, 0x03, 0x02};
    memcpy(&c->mem[0x200], P6, sizeof(P6));
    c->mem[0x020010] = 0xAAu; c->mem[0x020011] = 0x55u;
    for (int i = 0; i < 8; ++i) Isa6502Step(c);
    ok = ok && c->dbr == 0x03u && c->a == 0xFFFFu && c->mem[0x030020] == 0xAAu &&
         c->mem[0x030021] == 0x55u;
    CHECK_TRUE(SUITE, "isawave2: 65c816 native 16-bit mode, bcd, xba, long calls, and block move",
               CHECK_NONE, ok, "65c816 mismatch");
}

static void Check6809(void) {
    Isa6809Cpu *c = &g_isa2.m6809;
    bool ok = true;
    // ALU: DAA (0x15+0x27=0x42), MUL (0x12*0x10=0x0120), ADDD/SUBD (0x01FF), SEX (0xFF80), ABX, EXG/TFR
    Isa6809Reset(c, 0x0400u);
    c->s = 0x0300u; c->y = 0x1234u;
    static const uint8_t P1[] = {
        0x86, 0x15, 0x8B, 0x27, 0x19,             // LDA #15; ADDA #27; DAA -> A=42
        0x86, 0x12, 0xC6, 0x10, 0x3D,             // LDA #12; LDB #10; MUL -> D=0120
        0xC3, 0x00, 0xE0, 0x83, 0x00, 0x01,       // ADDD #00E0; SUBD #0001 -> D=01FF
        0xC6, 0x80, 0x1D,                         // LDB #80; SEX -> D=FF80
        0x8E, 0x01, 0x00, 0xC6, 0x20, 0x3A,       // LDX #0100; LDB #20; ABX -> X=0120
        0x1E, 0x12, 0x1F, 0x20,                   // EXG X,Y; TFR Y,D -> X=1234, Y=0120, D=0120
    };
    memcpy(&c->mem[0x0400], P1, sizeof(P1));
    for (int i = 0; i < 3; ++i) Isa6809Step(c);
    ok = ok && c->a == 0x42u;
    for (int i = 0; i < 3; ++i) Isa6809Step(c);
    ok = ok && c->a == 0x01u && c->b == 0x20u;
    Isa6809Step(c); Isa6809Step(c);
    ok = ok && c->a == 0x01u && c->b == 0xFFu;
    Isa6809Step(c); Isa6809Step(c);
    ok = ok && c->a == 0xFFu && c->b == 0x80u;
    for (int i = 0; i < 5; ++i) Isa6809Step(c);
    ok = ok && c->x == 0x1234u && c->y == 0x0120u && c->a == 0x01u && c->b == 0x20u;

    // Indexed + DP + PSHS/PULS + BSR/RTS
    Isa6809Reset(c, 0x0400u);
    c->s = 0x0300u;
    c->mem[0x0500] = 0xAAu; c->mem[0x0501] = 0xBBu; c->mem[0x0504] = 0xCCu;
    c->mem[0x0600] = 0x05u; c->mem[0x0601] = 0x04u;
    static const uint8_t P2[] = {
        0x86, 0x07, 0x1F, 0x8B,                   // LDA #07; TFR A,DP
        0x8E, 0x05, 0x00,                         // LDX #0500
        0xA6, 0x80, 0x97, 0x10,                   // LDA ,X+; STA <10 ([0710]=AA)
        0x30, 0x03, 0xA6, 0x84, 0x97, 0x12,       // LEAX 3,X; LDA ,X; STA <12 ([0712]=CC)
        0xE6, 0x9F, 0x06, 0x00, 0xD7, 0x13,       // LDB [$0600]; STB <13 ([0713]=CC)
        0xCC, 0x45, 0x67, 0x34, 0x06,             // LDD #4567; PSHS A,B
        0xCC, 0x00, 0x00, 0x35, 0x06,             // LDD #0000; PULS A,B -> D=4567
        0x8D, 0x01, 0x12,                         // BSR +1; NOP
        0x86, 0x99, 0x39,                         // sub: LDA #99; RTS
    };
    memcpy(&c->mem[0x0400], P2, sizeof(P2));
    for (int i = 0; i < 16; ++i) Isa6809Step(c);
    ok = ok && c->mem[0x0710] == 0xAAu && c->mem[0x0712] == 0xCCu && c->mem[0x0713] == 0xCCu &&
         c->b == 0x67u;
    Isa6809Step(c); Isa6809Step(c); Isa6809Step(c);
    ok = ok && c->a == 0x99u;
    CHECK_TRUE(SUITE, "isawave2: mc6809 alu, daa, mul, sex, tfr/exg, indexed modes, and stacks",
               CHECK_NONE, ok, "mc6809 mismatch");
}

static void CheckSm53(void) {
    bool ok = true;
    ok = ok && IsaSm53EncodeCtrl(0xE3000000u, 7u, false, 0xFu, 0u, 0u, true, true) ==
                   0xE30000000007000Full;
    ok = ok && IsaSm53EncodeCtrl(0xF0F80000u, 7u, false, 0xFu, 0u, 0u, true, true) ==
                   0xF0F800000007000Full;
    ok = ok && IsaSm53EncodeCtrl(0xE2400000u, 7u, false, 0xFu, 0xFFFFF8u, 0u, true, true) ==
                   0xE2400FFFFF87000Full;
    ok = ok && IsaSm53EncodeCtrl(0xE2400000u, 2u, true, 0xFu, 0x100u, 0u, true, true) ==
                   0xE2400000100A000Full;
    ok = ok && IsaSm53EncodeCtrl(0xE2400000u, 7u, false, 5u, 0u, 0u, true, true) ==
                   0xE240000000070005ull;
    ok = ok && IsaSm53EncodeCtrl(0xE2900000u, 0u, false, 0u, 0x20u, 0u, false, false) ==
                   0xE290000002000000ull;
    ok = ok && IsaSm53EncodeCtrl(0xE2100000u, 7u, false, 0xFu, 0x1230u, 0u, true, true) ==
                   0xE21000012307000Full;
    ok = ok && IsaSm53EncodeCtrl(0xE2200000u, 7u, false, 0u, 0x1230u, 0u, true, false) ==
                   0xE220000123070000ull;
    ok = ok && IsaSm53EncodeCtrl(0xE2500000u, 7u, false, 0xFu, 0x10u, 3u, true, true) ==
                   0xE25000000107030Full;
    // Scheduling layout: 6 instructions in 8 words (sched words at 0 and 4); bra top from 0x1028 -> -40
    const uint32_t disp = (uint32_t)(0x1008 - 0x1030) & 0xFFFFFFu;
    ok = ok && IsaSm53EncodeCtrl(0xE2400000u, 7u, false, 0xFu, disp, 0u, true, true) ==
                   0xE2400FFFFD87000Full;
    // IPA unused-register rules
    ok = ok && IsaSm53IpaValid(0u, 255u, 255u) && !IsaSm53IpaValid(0u, 0u, 255u) &&
         !IsaSm53IpaValid(2u, 255u, 255u) && IsaSm53IpaValid(1u, 4u, 255u);
    CHECK_TRUE(SUITE, "isawave2: sm53 control-flow encoding, scheduling words, and ipa rules",
               CHECK_NONE, ok, "sm53 mismatch");
}

static void CheckSm86(void) {
    uint32_t pc = 0x4000u, warp_exc = 0u, lane_exc[32] = {0};
    // Illegal opcode 0x000 guarded by PT (pred=7 at bit 12) with active mask 6 (lanes 1,2)
    const uint64_t ill_pt = (7ull << 12);
    bool stepped = IsaSm86WarpStep(ill_pt, 0u, 6u, &pc, &warp_exc, lane_exc);
    bool ok = !stepped && warp_exc == 1u && pc == 0x4000u && lane_exc[1] == 1u && lane_exc[2] == 0u;
    // Same illegal opcode guarded by @!PT (bit 15 = 1): no lane runs, PC advances +16
    warp_exc = 0u;
    pc = 0x4010u;
    const uint64_t ill_npt = (7ull << 12) | (1ull << 15);
    stepped = IsaSm86WarpStep(ill_npt, 0u, 6u, &pc, &warp_exc, lane_exc);
    ok = ok && stepped && warp_exc == 0u && pc == 0x4020u;
    CHECK_TRUE(SUITE, "isawave2: sm86 128-bit opcode decode and predicated warp execution",
               CHECK_NONE, ok, "sm86 warp mismatch");
}

static void CheckGcn(void) {
    bool ok = true;
    ok = ok && IsaGcnEvalOp(0u, 2u, 5u) == 3u && IsaGcnEvalOp(0u, 0xFFFFFFFFu, 0u) == 1u &&
         IsaGcnEvalOp(0u, 0x80000000u, 0u) == 0x80000000u &&
         IsaGcnEvalOp(0u, 0x80000000u, 1u) == 0x7FFFFFFFu;
    ok = ok && IsaGcnEvalOp(1u, 0u, 0u) == 32u && IsaGcnEvalOp(1u, 0xCCCCCCCCu, 0u) == 16u &&
         IsaGcnEvalOp(2u, 0xFFFFFFFFu, 0u) == 32u;
    ok = ok && IsaGcnEvalOp(3u, 0xAAAAAAAAu, 0u) == 0u && IsaGcnEvalOp(3u, 0x55555555u, 0u) == 1u &&
         IsaGcnEvalOp(3u, 0xFFFFFFFFu, 0u) == 0xFFFFFFFFu &&
         IsaGcnEvalOp(3u, 0xFFFEFFFFu, 0u) == 16u;
    ok = ok && IsaGcnEvalOp(4u, 0xAAAAAAAAu, 0u) == 1u && IsaGcnEvalOp(4u, 0u, 0u) == 0xFFFFFFFFu &&
         IsaGcnEvalOp(4u, 0x00010000u, 0u) == 16u;
    ok = ok && IsaGcnEvalOp(5u, 0u, 0u) == 0xFFFFFFFFu && IsaGcnEvalOp(5u, 0x0000CCCCu, 0u) == 16u &&
         IsaGcnEvalOp(5u, 0x7FFFFFFFu, 0u) == 1u && IsaGcnEvalOp(5u, 0x80000000u, 0u) == 0u;
    ok = ok && IsaGcnEvalOp(6u, 0xFFFF3333u, 0u) == 16u &&
         IsaGcnEvalOp(6u, 0x80000000u, 0u) == 1u &&
         IsaGcnEvalOp(6u, 0xFFFFFFFFu, 0u) == 0xFFFFFFFFu;
    ok = ok && IsaGcnEvalOp(7u, 0x80000000u, 0u) == 0x80000000u &&
         IsaGcnEvalOp(7u, 0xFFFFFFFFu, 0u) == 1u;
    ok = ok && IsaGcnEvalOp(8u, 0xC0000000u, 0u) == 0xBF000000u &&
         IsaGcnEvalOp(8u, 0u, 0u) == 0x7F800000u;
    ok = ok && IsaGcnEvalOp(9u, 0x40800000u, 0u) == 0x3F000000u &&
         IsaGcnEvalOp(9u, 0xFF800000u, 0u) == 0xFFC00000u;
    ok = ok && IsaGcnEvalOp(10u, 0x40800000u, 0u) == 0x40000000u &&
         IsaGcnEvalOp(10u, 0xFF800000u, 0u) == 0xFFC00000u;
    CHECK_TRUE(SUITE, "isawave2: gcn scalar and vector bit-ops and transcendentals",
               CHECK_NONE, ok, "gcn ops mismatch");
}

static void CheckRdna(void) {
    static const struct {
        uint8_t bytes[12];
        uint32_t len;
        uint32_t dwords;
        uint32_t enc_class;
    } CASES[] = {
        {{0x01, 0xFF, 0x00, 0x80, 0x78, 0x56, 0x34, 0x12}, 8u, 2u, 5u}, // s_add_u32 lit
        {{0xFF, 0x03, 0x80, 0xBE, 0x78, 0x56, 0x34, 0x12}, 8u, 2u, 1u}, // s_mov_b32 lit
        {{0x00, 0xFF, 0x06, 0xBF, 0x78, 0x56, 0x34, 0x12}, 8u, 2u, 2u}, // s_cmp_eq_u32 lit
        {{0x01, 0xF8, 0x80, 0xBA, 0x05, 0x00, 0x00, 0x00}, 8u, 2u, 4u}, // s_setreg_imm32
        {{0x00, 0x00, 0x81, 0xBF}, 4u, 1u, 3u},                          // s_endpgm
        {{0xFF, 0x02, 0x00, 0x06, 0xDB, 0x0F, 0x49, 0x40}, 8u, 2u, 8u}, // v_add_f32_e32 lit
        {{0x01, 0x05, 0x00, 0x58, 0xDB, 0x0F, 0x49, 0x40}, 8u, 2u, 8u}, // v_fmamk_f32
        {{0xFA, 0x02, 0x00, 0x7E, 0x01, 0xB1, 0x00, 0xFF}, 8u, 2u, 6u}, // v_mov_b32_dpp16
        {{0xE9, 0x02, 0x00, 0x7E, 0x01, 0x77, 0x39, 0x05}, 8u, 2u, 6u}, // v_mov_b32_dpp8
        {{0xF9, 0x04, 0x00, 0x06, 0x01, 0x05, 0x00, 0x06}, 8u, 2u, 8u}, // v_add_f32_sdwa
        {{0x00, 0x00, 0x4B, 0xD5, 0x01, 0xFF, 0x09, 0x04, 0xDB, 0x0F, 0x49, 0x40}, 12u, 3u, 9u},
        {{0x00, 0x40, 0x0F, 0xCC, 0x01, 0xFF, 0x01, 0x18, 0x34, 0x12, 0x00, 0x00}, 12u, 3u, 10u},
        {{0x00, 0x02, 0x03, 0xD5, 0x01, 0x05, 0x02, 0x20}, 8u, 2u, 9u}, // v_add_f32_e64
        {{0x00, 0x00, 0x00, 0xD6, 0x00, 0x02, 0x02, 0x00}, 8u, 2u, 9u}, // v_interp_p1_e64
        {{0x12, 0x0F, 0x80, 0xF0, 0x04, 0x00, 0x40, 0x00, 0x06, 0x08, 0x00, 0x00}, 12u, 3u, 12u},
        {{0x0F, 0x18, 0x00, 0xF8, 0x00, 0x01, 0x02, 0x03}, 8u, 2u, 13u}, // exp mrt0
        {{0x00, 0x80, 0x30, 0xDC, 0x02, 0x00, 0x7D, 0x00}, 8u, 2u, 14u}, // global_load_dword
    };
    bool ok = true;
    for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); ++i) {
        const IsaRdnaDecodeInfo d = IsaRdnaDecode(CASES[i].bytes, CASES[i].len);
        if (d.dwords != CASES[i].dwords || d.enc_class != CASES[i].enc_class) ok = false;
    }
    CHECK_TRUE(SUITE, "isawave2: rdna instruction length, literal, dpp, sdwa, vop3, and nsa decode",
               CHECK_NONE, ok, "rdna decode mismatch");
}

static void CheckR700(void) {
    bool is_op3 = false;
    bool ok = true;
    ok = ok && IsaR700DecodeCf(0u) == 0 && IsaR700DecodeCf(8u << 26) == 108 &&
         IsaR700DecodeCf(25u << 23) == -1;
    ok = ok && IsaR700DecodeAlu(0u, &is_op3) == 0 && !is_op3;
    ok = ok && IsaR700DecodeAlu(16u << 13, &is_op3) == 216 && is_op3;
    ok = ok && IsaR700DecodeFetch(16u, false) == 16;
    ok = ok && IsaR700DecodeFetch(0u, true) == 0 &&
         IsaR700DecodeFetch(2u | (0u << 8), true) == 300 &&
         IsaR700DecodeFetch(2u | (4u << 8), true) == 304 &&
         IsaR700DecodeFetch(2u | (5u << 8), true) == 305 &&
         IsaR700DecodeFetch(2u | (3u << 8), true) == -1;
    CHECK_TRUE(SUITE, "isawave2: r700 format bitfields, cf/alu/tex/vtx decode, and reserved slots",
               CHECK_NONE, ok, "r700 decode mismatch");
}

static void CheckPica200(void) {
    bool ok = true;
    ok = ok && IsaPicaDecodeOp(0x00u << 26) == 0x00 && IsaPicaDecodeOp(0x22u << 26) == 0x22 &&
         IsaPicaDecodeOp(0x3Fu << 26) == 0x3F;
    ok = ok && IsaPicaDecodeOp(0x10u << 26) == -1 && IsaPicaDecodeOp(0x17u << 26) == -1 &&
         IsaPicaDecodeOp(0x1Fu << 26) == -1;
    // Float formats: f24, f20, f16
    ok = ok && IsaPicaF24ToF32(0x3F0000u) == F32Bits(1.0f) &&
         IsaPicaF24ToF32(0xC04000u) == F32Bits(-2.5f) &&
         IsaPicaF24ToF32(0u) == 0u && IsaPicaF24ToF32(0x800000u) == 0x80000000u &&
         IsaPicaF24ToF32(0x7F0000u) == 0x7F800000u &&
         IsaPicaF24ToF32(0x7F0001u) == 0x7F800080u &&
         IsaPicaF24ToF32(1u) == (49u << 23) &&
         IsaPicaF20ToF32(0xBF000u) == F32Bits(-1.0f) &&
         IsaPicaF24ToF32(IsaPicaF32ToF24(F32Bits(0.375f))) == F32Bits(0.375f);
    // PICA MUL (0 * inf = +0) and MIN/MAX NaN second-operand rule
    ok = ok && IsaPicaMulF32(0u, 0x7F800000u) == 0u && IsaPicaMulF32(0x7F800000u, 0u) == 0u &&
         IsaPicaMulF32(F32Bits(2.0f), F32Bits(3.0f)) == F32Bits(6.0f);
    ok = ok && IsaPicaMaxF32(0u, 0x7FC00000u) == 0x7FC00000u &&
         IsaPicaMaxF32(0x7FC00000u, 0u) == 0u &&
         IsaPicaMinF32(0u, 0x7FC00000u) == 0x7FC00000u &&
         IsaPicaMinF32(0x7FC00000u, 0u) == 0u;
    CHECK_TRUE(SUITE, "isawave2: pica200 decoder, f24/f20/f16 floats, and vector alu semantics",
               CHECK_NONE, ok, "pica200 mismatch");
}

static void CheckRsxFp(void) {
    bool ok = true;
    ok = ok && IsaRsxFpFetchWord(0x9E023100u) == 0x31009E02u;
    // H1 = (0.5, 0.25, 1.0, 0.75) aliases R0.zw as two packed fp16 pairs
    const uint32_t r0_z = IsaRsxPackFp16Pair(0.5f, 0.25f);
    const uint32_t r0_w = IsaRsxPackFp16Pair(1.0f, 0.75f);
    ok = ok && r0_z == 0x34003800u && r0_w == 0x3A003C00u;
    float r0 = 0.0f, r1 = 0.0f;
    IsaRsxFpRunLoopIfe(&r0, &r1);
    ok = ok && F32Bits(r0) == F32Bits(6.0f) && F32Bits(r1) == F32Bits(1.0f);
    CHECK_TRUE(SUITE,
               "isawave2: rsx fragment shader halfword fetch, register aliasing, and control flow",
               CHECK_NONE, ok, "rsx fp mismatch");
}

static void CheckRsxVp(void) {
    float o0 = 0.0f;
    IsaRsxVpRunCallLoop(&o0);
    const float consts[8] = {1.0f, 2.0f, 3.0f, 42.5f, 5.0f, 6.0f, 7.0f, 8.0f};
    const float indexed = IsaRsxVpAddrStackIndex(consts, 2u, 5u);
    const bool ok = (F32Bits(o0) == F32Bits(10.0f)) && (F32Bits(indexed) == F32Bits(42.5f));
    CHECK_TRUE(SUITE,
               "isawave2: rsx vertex shader dual-slot decode, condition loop, and addr stack",
               CHECK_NONE, ok, "rsx vp mismatch");
}

static void CheckGxFifo(void) {
    IsaGxState *g = &g_isa2.gx;
    IsaGxInit(g);
    bool ok = true;
    IsaGxBpLoad(g, 0x41u, 0xABCDEFu);
    ok = ok && g->bp[0x41u] == 0xABCDEFu;
    IsaGxBpLoad(g, 0xFEu, 0x00F0F0u);
    ok = ok && g->bp[0xFEu] == 0u;
    IsaGxBpLoad(g, 0x41u, 0x123456u);
    ok = ok && g->bp[0x41u] == 0xAB3D5Fu;
    IsaGxBpLoad(g, 0x41u, 1u);
    ok = ok && g->bp[0x41u] == 1u;
    // Bit 23 of E0..E7 routes to kreg whole regardless of mask, and still consumes the mask
    IsaGxBpLoad(g, 0xE3u, 0x123456u);
    IsaGxBpLoad(g, 0xFEu, 0x00000Fu);
    IsaGxBpLoad(g, 0xE3u, 0x8FF123u);
    ok = ok && g->bp[0xE3u] == 0x123456u && g->kreg[3] == 0x8FF123u && g->kreg[2] == 0u;
    IsaGxBpLoad(g, 0x40u, 0x1Fu);
    ok = ok && g->bp[0x40u] == 0x1Fu;
    IsaGxBpLoad(g, 0x40u, 0x2Au);
    const uint32_t f_before = g->flushes;
    IsaGxBpLoad(g, 0x40u, 0x02u);
    ok = ok && (g->flushes - f_before) == 1u && g->bp40_before_flush == 0x2Au;
    // Finish & token signals
    IsaGxBpLoad(g, 0x45u, 2u);
    ok = ok && g->finish == 1u && g->token == 0u;
    IsaGxBpLoad(g, 0x47u, 0x12BEEFu);
    ok = ok && g->token == 0xBEEFu && g->token_int == 0u;
    IsaGxBpLoad(g, 0x48u, 0x375678u);
    ok = ok && g->token == 0x5678u && g->token_int == 1u && g->finish == 1u;
    CHECK_TRUE(SUITE,
               "isawave2: gx fifo bp mask, tev constant bit-23, flush, and token signals",
               CHECK_NONE, ok, "gx fifo mismatch");
}

void RunReferenceIsaWave2(void) {
    CheckRv64Encoding();
    CheckRv64Semantics();
    CheckVmxInteger();
    CheckVmxFloat();
    CheckSpuAlu();
    CheckX86AvxInt();
    CheckX86AvxFma();
    CheckArmV7Thumb2();
    CheckZ80();
    Check6502();
    Check65816();
    Check6809();
    CheckSm53();
    CheckSm86();
    CheckGcn();
    CheckRdna();
    CheckR700();
    CheckPica200();
    CheckRsxFp();
    CheckRsxVp();
    CheckGxFifo();
}
