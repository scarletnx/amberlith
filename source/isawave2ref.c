// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "isawave2ref.h"

#include <math.h>
#include <string.h>

static uint32_t F32ToBits(float f) {
    uint32_t u = 0;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static float BitsToF32(uint32_t u) {
    float f = 0.0f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

static uint8_t BeGetByte(IsaVec128 v, uint32_t idx) {
    return (uint8_t)(v.w[idx >> 2] >> (24u - 8u * (idx & 3u)));
}

static void BeSetByte(IsaVec128 *v, uint32_t idx, uint8_t val) {
    const uint32_t sh = 24u - 8u * (idx & 3u);
    v->w[idx >> 2] = (v->w[idx >> 2] & ~(0xFFu << sh)) | ((uint32_t)val << sh);
}

static uint16_t BeGetHalf(IsaVec128 v, uint32_t idx) {
    return (uint16_t)(v.w[idx >> 1] >> (16u - 16u * (idx & 1u)));
}

static void BeSetHalf(IsaVec128 *v, uint32_t idx, uint16_t val) {
    const uint32_t sh = 16u - 16u * (idx & 1u);
    v->w[idx >> 1] = (v->w[idx >> 1] & ~(0xFFFFu << sh)) | ((uint32_t)val << sh);
}

// ============================================================================
// RISC-V RV64I
// ============================================================================

uint32_t IsaRv64EncodeR(IsaRv64Op op, uint32_t rd, uint32_t rs1, uint32_t rs2) {
    uint32_t f7 = 0, f3 = 0;
    switch (op) {
        case ISA_RV64_ADD: f7 = 0x00u; f3 = 0x0u; break;
        case ISA_RV64_SUB: f7 = 0x20u; f3 = 0x0u; break;
        case ISA_RV64_AND: f7 = 0x00u; f3 = 0x7u; break;
        case ISA_RV64_OR:  f7 = 0x00u; f3 = 0x6u; break;
        case ISA_RV64_XOR: f7 = 0x00u; f3 = 0x4u; break;
        case ISA_RV64_SLL: f7 = 0x00u; f3 = 0x1u; break;
        default: return 0u;
    }
    return (f7 << 25) | ((rs2 & 31u) << 20) | ((rs1 & 31u) << 15) | (f3 << 12) |
           ((rd & 31u) << 7) | 0x33u;
}

uint32_t IsaRv64EncodeI(IsaRv64Op op, uint32_t rd, uint32_t rs1, int32_t imm12) {
    const uint32_t uimm = (uint32_t)imm12 & 0xFFFu;
    if (op == ISA_RV64_ADDI) {
        return (uimm << 20) | ((rs1 & 31u) << 15) | ((rd & 31u) << 7) | 0x13u;
    }
    if (op == ISA_RV64_LD) {
        return (uimm << 20) | ((rs1 & 31u) << 15) | (3u << 12) | ((rd & 31u) << 7) | 0x03u;
    }
    return 0u;
}

uint32_t IsaRv64EncodeS(uint32_t rs1, uint32_t rs2, int32_t imm12) {
    const uint32_t uimm = (uint32_t)imm12 & 0xFFFu;
    const uint32_t hi = (uimm >> 5) & 0x7Fu;
    const uint32_t lo = uimm & 0x1Fu;
    return (hi << 25) | ((rs2 & 31u) << 20) | ((rs1 & 31u) << 15) | (3u << 12) | (lo << 7) |
           0x23u;
}

uint32_t IsaRv64EncodeB(uint32_t rs1, uint32_t rs2, int32_t imm13) {
    const uint32_t u = (uint32_t)imm13;
    const uint32_t b12 = (u >> 12) & 1u;
    const uint32_t b11 = (u >> 11) & 1u;
    const uint32_t b10_5 = (u >> 5) & 0x3Fu;
    const uint32_t b4_1 = (u >> 1) & 0xFu;
    return (b12 << 31) | (b10_5 << 25) | ((rs2 & 31u) << 20) | ((rs1 & 31u) << 15) | (1u << 12) |
           (b4_1 << 8) | (b11 << 7) | 0x63u;
}

IsaRv64Op IsaRv64Decode(uint32_t word) {
    const uint32_t opc = word & 0x7Fu;
    const uint32_t f3 = (word >> 12) & 7u;
    const uint32_t f7 = (word >> 25) & 0x7Fu;
    if (opc == 0x33u) {
        if (f3 == 0u && f7 == 0x00u) return ISA_RV64_ADD;
        if (f3 == 0u && f7 == 0x20u) return ISA_RV64_SUB;
        if (f3 == 7u && f7 == 0x00u) return ISA_RV64_AND;
        if (f3 == 6u && f7 == 0x00u) return ISA_RV64_OR;
        if (f3 == 4u && f7 == 0x00u) return ISA_RV64_XOR;
        if (f3 == 1u && f7 == 0x00u) return ISA_RV64_SLL;
    } else if (opc == 0x13u && f3 == 0u) {
        return ISA_RV64_ADDI;
    } else if (opc == 0x03u && f3 == 3u) {
        return ISA_RV64_LD;
    } else if (opc == 0x23u && f3 == 3u) {
        return ISA_RV64_SD;
    } else if (opc == 0x63u && f3 == 1u) {
        return ISA_RV64_BNE;
    }
    return ISA_RV64_ILL;
}

static int64_t SignExt(uint32_t val, uint32_t bits) {
    const uint64_t m = 1ull << (bits - 1u);
    return (int64_t)(((uint64_t)val ^ m) - m);
}

void IsaRv64Step(IsaRv64Cpu *cpu, uint32_t word) {
    const IsaRv64Op op = IsaRv64Decode(word);
    const uint32_t rd = (word >> 7) & 31u;
    const uint32_t rs1 = (word >> 15) & 31u;
    const uint32_t rs2 = (word >> 20) & 31u;
    cpu->npc = cpu->pc + 4u;
    cpu->exc = 0u;
    uint64_t res = 0;
    bool write_rd = false;
    switch (op) {
        case ISA_RV64_ADD: res = cpu->x[rs1] + cpu->x[rs2]; write_rd = true; break;
        case ISA_RV64_SUB: res = cpu->x[rs1] - cpu->x[rs2]; write_rd = true; break;
        case ISA_RV64_AND: res = cpu->x[rs1] & cpu->x[rs2]; write_rd = true; break;
        case ISA_RV64_OR:  res = cpu->x[rs1] | cpu->x[rs2]; write_rd = true; break;
        case ISA_RV64_XOR: res = cpu->x[rs1] ^ cpu->x[rs2]; write_rd = true; break;
        case ISA_RV64_SLL: res = cpu->x[rs1] << (cpu->x[rs2] & 63u); write_rd = true; break;
        case ISA_RV64_ADDI: {
            const int64_t imm = SignExt(word >> 20, 12u);
            res = cpu->x[rs1] + (uint64_t)imm;
            write_rd = true;
            break;
        }
        case ISA_RV64_LD: {
            const int64_t imm = SignExt(word >> 20, 12u);
            const uint64_t addr = cpu->x[rs1] + (uint64_t)imm;
            const uint64_t off = addr - cpu->mem_base;
            if (off + 8u <= sizeof(cpu->mem)) {
                uint64_t v = 0;
                for (uint32_t i = 0; i < 8u; ++i) {
                    v |= (uint64_t)cpu->mem[off + i] << (8u * i);
                }
                res = v;
                write_rd = true;
            }
            break;
        }
        case ISA_RV64_SD: {
            const uint32_t u = ((word >> 25) << 5) | ((word >> 7) & 0x1Fu);
            const int64_t imm = SignExt(u, 12u);
            const uint64_t addr = cpu->x[rs1] + (uint64_t)imm;
            const uint64_t off = addr - cpu->mem_base;
            if (off + 8u <= sizeof(cpu->mem)) {
                const uint64_t v = cpu->x[rs2];
                for (uint32_t i = 0; i < 8u; ++i) {
                    cpu->mem[off + i] = (uint8_t)(v >> (8u * i));
                }
            }
            break;
        }
        case ISA_RV64_BNE: {
            const uint32_t u = (((word >> 31) & 1u) << 12) | (((word >> 7) & 1u) << 11) |
                               (((word >> 25) & 0x3Fu) << 5) | (((word >> 8) & 0xFu) << 1);
            const int64_t imm = SignExt(u, 13u);
            if (cpu->x[rs1] != cpu->x[rs2]) {
                cpu->npc = cpu->pc + (uint64_t)imm;
            }
            break;
        }
        default:
            cpu->exc = 1u;
            break;
    }
    if (write_rd && rd != 0u) {
        cpu->x[rd] = res;
    }
    cpu->x[0] = 0u;
}

// ============================================================================
// PowerPC AltiVec / VMX
// ============================================================================

IsaVec128 IsaVmxAddUbm(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        BeSetByte(&r, i, (uint8_t)(BeGetByte(a, i) + BeGetByte(b, i)));
    }
    return r;
}

IsaVec128 IsaVmxAddUbs(IsaVec128 a, IsaVec128 b, bool *sat) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        uint32_t s = (uint32_t)BeGetByte(a, i) + (uint32_t)BeGetByte(b, i);
        if (s > 255u) {
            s = 255u;
            if (sat) *sat = true;
        }
        BeSetByte(&r, i, (uint8_t)s);
    }
    return r;
}

IsaVec128 IsaVmxSubUbs(IsaVec128 a, IsaVec128 b, bool *sat) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint32_t av = BeGetByte(a, i), bv = BeGetByte(b, i);
        if (av < bv) {
            BeSetByte(&r, i, 0u);
            if (sat) *sat = true;
        } else {
            BeSetByte(&r, i, (uint8_t)(av - bv));
        }
    }
    return r;
}

IsaVec128 IsaVmxAddSbs(IsaVec128 a, IsaVec128 b, bool *sat) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        int32_t s = (int32_t)(int8_t)BeGetByte(a, i) + (int32_t)(int8_t)BeGetByte(b, i);
        if (s > 127) {
            s = 127;
            if (sat) *sat = true;
        } else if (s < -128) {
            s = -128;
            if (sat) *sat = true;
        }
        BeSetByte(&r, i, (uint8_t)(int8_t)s);
    }
    return r;
}

IsaVec128 IsaVmxAvgUb(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        BeSetByte(&r, i, (uint8_t)(((uint32_t)BeGetByte(a, i) + (uint32_t)BeGetByte(b, i) + 1u) >> 1));
    }
    return r;
}

IsaVec128 IsaVmxPerm(IsaVec128 a, IsaVec128 b, IsaVec128 ctl) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint32_t sel = BeGetByte(ctl, i) & 31u;
        BeSetByte(&r, i, sel < 16u ? BeGetByte(a, sel) : BeGetByte(b, sel - 16u));
    }
    return r;
}

IsaVec128 IsaVmxSel(IsaVec128 a, IsaVec128 b, IsaVec128 mask) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) {
        r.w[i] = (a.w[i] & ~mask.w[i]) | (b.w[i] & mask.w[i]);
    }
    return r;
}

IsaVec128 IsaVmxMrghb(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 8u; ++i) {
        BeSetByte(&r, 2u * i, BeGetByte(a, i));
        BeSetByte(&r, 2u * i + 1u, BeGetByte(b, i));
    }
    return r;
}

IsaVec128 IsaVmxSldoi(IsaVec128 a, IsaVec128 b, uint32_t shb) {
    IsaVec128 r = {{0}};
    shb &= 15u;
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint32_t src = i + shb;
        BeSetByte(&r, i, src < 16u ? BeGetByte(a, src) : BeGetByte(b, src - 16u));
    }
    return r;
}

IsaVec128 IsaVmxPkuhum(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 8u; ++i) {
        BeSetByte(&r, i, (uint8_t)(BeGetHalf(a, i) & 0xFFu));
        BeSetByte(&r, 8u + i, (uint8_t)(BeGetHalf(b, i) & 0xFFu));
    }
    return r;
}

IsaVec128 IsaVmxPkshss(IsaVec128 a, IsaVec128 b, bool *sat) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        int32_t v = (int32_t)(int16_t)(i < 8u ? BeGetHalf(a, i) : BeGetHalf(b, i - 8u));
        if (v > 127) {
            v = 127;
            if (sat) *sat = true;
        } else if (v < -128) {
            v = -128;
            if (sat) *sat = true;
        }
        BeSetByte(&r, i, (uint8_t)(int8_t)v);
    }
    return r;
}

IsaVec128 IsaVmxUpkhsb(IsaVec128 a) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 8u; ++i) {
        const int16_t v = (int16_t)(int8_t)BeGetByte(a, i);
        BeSetHalf(&r, i, (uint16_t)v);
    }
    return r;
}

static uint32_t VmxFlushDenorm(uint32_t u, bool nj) {
    if (!nj) return u;
    const uint32_t exp = (u >> 23) & 0xFFu;
    const uint32_t frac = u & 0x7FFFFFu;
    if (exp == 0u && frac != 0u) {
        return u & 0x80000000u;
    }
    return u;
}

IsaVec128 IsaVmxAddFp(IsaVec128 a, IsaVec128 b, bool nj) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) {
        const uint32_t au = VmxFlushDenorm(a.w[i], nj);
        const uint32_t bu = VmxFlushDenorm(b.w[i], nj);
        const float res = BitsToF32(au) + BitsToF32(bu);
        uint32_t ru = F32ToBits(res);
        if ((ru & 0x7FFFFFFFu) > 0x7F800000u) ru = 0x7FC00000u;
        r.w[i] = VmxFlushDenorm(ru, nj);
    }
    return r;
}

IsaVec128 IsaVmxMaddFp(IsaVec128 a, IsaVec128 c, IsaVec128 b, bool nj) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) {
        const uint32_t au = VmxFlushDenorm(a.w[i], nj);
        const uint32_t cu = VmxFlushDenorm(c.w[i], nj);
        const uint32_t bu = VmxFlushDenorm(b.w[i], nj);
        const double prod = (double)BitsToF32(au) * (double)BitsToF32(cu);
        const float res = (float)(prod + (double)BitsToF32(bu));
        uint32_t ru = F32ToBits(res);
        if ((ru & 0x7FFFFFFFu) > 0x7F800000u) ru = 0x7FC00000u;
        r.w[i] = VmxFlushDenorm(ru, nj);
    }
    return r;
}

IsaVec128 IsaVmxRoundFp(IsaVec128 a, uint32_t mode) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) {
        const float x = BitsToF32(a.w[i]);
        float y = x;
        if (mode == 0u) { // vrfin: round to nearest even
            const float fl = floorf(x);
            const float d = x - fl;
            if (d > 0.5f) {
                y = fl + 1.0f;
            } else if (d < 0.5f) {
                y = fl;
            } else {
                const int64_t iv = (int64_t)fl;
                y = (iv & 1) ? (fl + 1.0f) : fl;
            }
        } else if (mode == 1u) { // vrfiz: toward zero
            y = truncf(x);
        } else if (mode == 2u) { // vrfip: toward +inf
            y = ceilf(x);
        } else { // vrfim: toward -inf
            y = floorf(x);
        }
        r.w[i] = F32ToBits(y);
    }
    return r;
}

// ============================================================================
// SPU ALU
// ============================================================================

IsaVec128 IsaSpuAddW(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) r.w[i] = a.w[i] + b.w[i];
    return r;
}

IsaVec128 IsaSpuSubFromW(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) r.w[i] = b.w[i] - a.w[i];
    return r;
}

IsaVec128 IsaSpuCarryGen(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) {
        r.w[i] = ((uint64_t)a.w[i] + (uint64_t)b.w[i]) >> 32;
    }
    return r;
}

IsaVec128 IsaSpuBorrowGen(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) r.w[i] = (b.w[i] >= a.w[i]) ? 1u : 0u;
    return r;
}

IsaVec128 IsaSpuMpy(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) {
        const int32_t sa = (int16_t)(a.w[i] & 0xFFFFu);
        const int32_t sb = (int16_t)(b.w[i] & 0xFFFFu);
        r.w[i] = (uint32_t)(sa * sb);
    }
    return r;
}

IsaVec128 IsaSpuMpyhhu(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) {
        r.w[i] = (a.w[i] >> 16) * (b.w[i] >> 16);
    }
    return r;
}

IsaVec128 IsaSpuShufb(IsaVec128 a, IsaVec128 b, IsaVec128 ctl) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint8_t c = BeGetByte(ctl, i);
        uint8_t out = 0;
        if ((c & 0xC0u) == 0x80u) {
            out = 0x00u;
        } else if ((c & 0xE0u) == 0xC0u) {
            out = 0xFFu;
        } else if ((c & 0xE0u) == 0xE0u) {
            out = 0x80u;
        } else {
            const uint32_t idx = c & 0x1Fu;
            out = idx < 16u ? BeGetByte(a, idx) : BeGetByte(b, idx - 16u);
        }
        BeSetByte(&r, i, out);
    }
    return r;
}

IsaVec128 IsaSpuClz(IsaVec128 a) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 4u; ++i) {
        uint32_t x = a.w[i], n = 0;
        while (n < 32u && (x & 0x80000000u) == 0u) {
            x <<= 1;
            ++n;
        }
        r.w[i] = n;
    }
    return r;
}

IsaVec128 IsaSpuCntb(IsaVec128 a) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        uint8_t x = BeGetByte(a, i), n = 0;
        while (x != 0u) {
            n += (uint8_t)(x & 1u);
            x >>= 1;
        }
        BeSetByte(&r, i, n);
    }
    return r;
}

IsaVec128 IsaSpuAbsdb(IsaVec128 a, IsaVec128 b) {
    IsaVec128 r = {{0}};
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint8_t av = BeGetByte(a, i), bv = BeGetByte(b, i);
        BeSetByte(&r, i, av >= bv ? (uint8_t)(av - bv) : (uint8_t)(bv - av));
    }
    return r;
}

IsaVec128 IsaSpuAvgb(IsaVec128 a, IsaVec128 b) {
    return IsaVmxAvgUb(a, b);
}

IsaVec128 IsaSpuRotqbyi(IsaVec128 a, uint32_t n) {
    IsaVec128 r = {{0}};
    n &= 15u;
    for (uint32_t i = 0; i < 16u; ++i) {
        BeSetByte(&r, i, BeGetByte(a, (i + n) & 15u));
    }
    return r;
}

// ============================================================================
// x86-64 AVX / FMA
// ============================================================================

IsaVec256 IsaX86Shufps128(IsaVec256 a, IsaVec256 b, uint8_t imm) {
    IsaVec256 r = a;
    r.w[0] = a.w[imm & 3u];
    r.w[1] = a.w[(imm >> 2) & 3u];
    r.w[2] = b.w[(imm >> 4) & 3u];
    r.w[3] = b.w[(imm >> 6) & 3u];
    return r;
}

IsaVec256 IsaX86Vunpcklps256(IsaVec256 a, IsaVec256 b) {
    IsaVec256 r = {{0}};
    for (uint32_t lane = 0; lane < 2u; ++lane) {
        const uint32_t base = lane * 4u;
        r.w[base + 0u] = a.w[base + 0u];
        r.w[base + 1u] = b.w[base + 0u];
        r.w[base + 2u] = a.w[base + 1u];
        r.w[base + 3u] = b.w[base + 1u];
    }
    return r;
}

IsaVec256 IsaX86Vpalignr256(IsaVec256 a, IsaVec256 b, uint8_t imm) {
    IsaVec256 r = {{0}};
    for (uint32_t lane = 0; lane < 2u; ++lane) {
        uint8_t cat[32];
        for (uint32_t i = 0; i < 16u; ++i) {
            cat[i] = (uint8_t)(b.w[lane * 4u + (i >> 2)] >> (8u * (i & 3u)));
            cat[16u + i] = (uint8_t)(a.w[lane * 4u + (i >> 2)] >> (8u * (i & 3u)));
        }
        for (uint32_t i = 0; i < 16u; ++i) {
            const uint8_t v = (i + imm < 32u) ? cat[i + imm] : 0u;
            r.w[lane * 4u + (i >> 2)] |= (uint32_t)v << (8u * (i & 3u));
        }
    }
    return r;
}

IsaVec256 IsaX86Vpavgb256(IsaVec256 a, IsaVec256 b) {
    IsaVec256 r = {{0}};
    for (uint32_t i = 0; i < 8u; ++i) {
        uint32_t out = 0;
        for (uint32_t k = 0; k < 4u; ++k) {
            const uint32_t ab = (a.w[i] >> (8u * k)) & 0xFFu;
            const uint32_t bb = (b.w[i] >> (8u * k)) & 0xFFu;
            out |= (((ab + bb + 1u) >> 1) & 0xFFu) << (8u * k);
        }
        r.w[i] = out;
    }
    return r;
}

IsaVec256 IsaX86Vpaddd(IsaVec256 dst, IsaVec256 a, IsaVec256 b, bool vex128) {
    IsaVec256 r = dst;
    for (uint32_t i = 0; i < 4u; ++i) r.w[i] = a.w[i] + b.w[i];
    if (vex128) {
        for (uint32_t i = 4u; i < 8u; ++i) r.w[i] = 0u;
    }
    return r;
}

IsaVec256 IsaX86Vpermd256(IsaVec256 idx, IsaVec256 src) {
    IsaVec256 r = {{0}};
    for (uint32_t i = 0; i < 8u; ++i) r.w[i] = src.w[idx.w[i] & 7u];
    return r;
}

IsaVec256 IsaX86Vperm2i128(IsaVec256 a, IsaVec256 b, uint8_t imm) {
    IsaVec256 r = {{0}};
    for (uint32_t half = 0; half < 2u; ++half) {
        const uint32_t sel = (imm >> (4u * half)) & 0xFu;
        if ((sel & 8u) != 0u) continue;
        const IsaVec256 *src = (sel & 2u) ? &b : &a;
        const uint32_t src_off = (sel & 1u) ? 4u : 0u;
        for (uint32_t k = 0; k < 4u; ++k) r.w[half * 4u + k] = src->w[src_off + k];
    }
    return r;
}

IsaVec128 IsaX86Vpternlogd(IsaVec128 a, IsaVec128 b, IsaVec128 c, uint8_t imm) {
    IsaVec128 r = {{0}};
    for (uint32_t w = 0; w < 4u; ++w) {
        uint32_t out = 0;
        for (uint32_t bit = 0; bit < 32u; ++bit) {
            const uint32_t idx = (((a.w[w] >> bit) & 1u) << 2) |
                                 (((b.w[w] >> bit) & 1u) << 1) | ((c.w[w] >> bit) & 1u);
            if (((imm >> idx) & 1u) != 0u) out |= 1u << bit;
        }
        r.w[w] = out;
    }
    return r;
}

// Exact bit-level binary64 add for finite normal numbers (1.0 +/- 2^-60 etc.),
// rc: 0=RN, 1=RD, 2=RU, 3=RZ.
static uint64_t AddF64Exact(uint64_t a, uint64_t b, uint32_t rc, bool *inexact) {
    const uint32_t sa = (uint32_t)(a >> 63), sb = (uint32_t)(b >> 63);
    int32_t ea = (int32_t)((a >> 52) & 0x7FFu);
    int32_t eb = (int32_t)((b >> 52) & 0x7FFu);
    uint64_t ma = (a & 0xFFFFFFFFFFFFFull) | (1ull << 52);
    uint64_t mb = (b & 0xFFFFFFFFFFFFFull) | (1ull << 52);
    if (ea < eb || (ea == eb && ma < mb)) {
        uint64_t tm = ma; ma = mb; mb = tm;
        int32_t te = ea; ea = eb; eb = te;
        uint32_t ts = sa; (void)ts;
    }
    const uint32_t sign = (ea > (int32_t)((b >> 52) & 0x7FFu) ||
                           (ea == (int32_t)((b >> 52) & 0x7FFu) &&
                            (a & 0xFFFFFFFFFFFFFull) >= (b & 0xFFFFFFFFFFFFFull)))
                              ? sa
                              : sb;
    const int32_t diff = ea - eb;
    bool sticky = false;
    uint64_t grs = 0;
    if (diff == 0) {
        grs = 0;
    } else if (diff <= 55) {
        const uint64_t lost_mask = (1ull << (uint32_t)diff) - 1ull;
        const uint64_t lost = mb & lost_mask;
        mb >>= (uint32_t)diff;
        sticky = (lost != 0u);
        grs = (diff == 1) ? (lost << 2) : ((lost >> (uint32_t)(diff - 2)) << 1) | (sticky ? 1u : 0u);
    } else {
        sticky = (mb != 0u);
        mb = 0;
        grs = sticky ? 1u : 0u;
    }
    uint64_t m = 0;
    int32_t e = ea;
    if (sa == sb) {
        m = ma + mb;
        if (m >= (1ull << 53)) {
            const bool low = (m & 1u) != 0u;
            m >>= 1;
            ++e;
            sticky = sticky || (grs != 0u);
            grs = (low ? 4u : 0u) | (sticky ? 1u : 0u);
        }
    } else {
        if (grs != 0u) {
            m = ma - mb - 1u;
            grs = (8u - (grs & 7u)) & 7u;
            sticky = true;
        } else {
            m = ma - mb;
        }
        if (m == 0u && !sticky) return 0u;
        while (m < (1ull << 52)) {
            m = (m << 1) | ((grs >> 2) & 1u);
            grs = ((grs & 3u) << 1) | (sticky ? 1u : 0u);
            --e;
        }
    }
    const bool is_inexact = (grs != 0u) || sticky;
    if (inexact) *inexact = is_inexact;
    bool inc = false;
    if (is_inexact) {
        if (rc == 0u) { // RN
            inc = (grs > 4u) || (grs == 4u && (m & 1u) != 0u);
        } else if (rc == 1u) { // RD (-inf)
            inc = (sign != 0u);
        } else if (rc == 2u) { // RU (+inf)
            inc = (sign == 0u);
        }
    }
    if (inc) {
        ++m;
        if (m >= (1ull << 53)) {
            m >>= 1;
            ++e;
        }
    }
    return ((uint64_t)sign << 63) | ((uint64_t)(uint32_t)e << 52) | (m & 0xFFFFFFFFFFFFFull);
}

uint64_t IsaX86AddSdRound(uint64_t a, uint64_t b, uint32_t rc, bool sae, uint32_t *mxcsr) {
    bool inexact = false;
    const uint64_t r = AddF64Exact(a, b, rc, &inexact);
    if (!sae && inexact && mxcsr) *mxcsr |= 0x20u; // PE
    return r;
}

uint64_t IsaX86FmaSdRound(uint64_t a, uint64_t b, uint64_t c, uint32_t rc, bool sae,
                          uint32_t *mxcsr) {
    // Exact product for power-of-two / exact inputs (1.0 * -1.0 = -1.0), then exact add with c.
    const uint64_t sign_p = (a ^ b) & (1ull << 63);
    const double da = 0.0; (void)da;
    double fa = 0.0, fb = 0.0;
    memcpy(&fa, &a, sizeof(fa));
    memcpy(&fb, &b, sizeof(fb));
    const double prod = fa * fb;
    uint64_t pbits = 0;
    memcpy(&pbits, &prod, sizeof(pbits));
    pbits = (pbits & 0x7FFFFFFFFFFFFFFFull) | sign_p;
    bool inexact = false;
    const uint64_t r = AddF64Exact(pbits, c, rc, &inexact);
    if (!sae && inexact && mxcsr) *mxcsr |= 0x20u;
    return r;
}

uint32_t IsaX86CvtSi2SsRound(int32_t v, uint32_t rc) {
    if (v == 0) return 0u;
    const uint32_t sign = (v < 0) ? 1u : 0u;
    const uint32_t mag = (v < 0) ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
    uint32_t msb = 31u;
    while (msb > 0u && ((mag >> msb) & 1u) == 0u) --msb;
    uint32_t exp = 127u + msb;
    uint32_t frac = 0;
    if (msb <= 23u) {
        frac = (mag << (23u - msb)) & 0x7FFFFFu;
    } else {
        const uint32_t sh = msb - 23u;
        frac = (mag >> sh) & 0x7FFFFFu;
        const uint32_t rem = mag & ((1u << sh) - 1u);
        const uint32_t half = 1u << (sh - 1u);
        bool inc = false;
        if (rem != 0u) {
            if (rc == 0u) inc = (rem > half) || (rem == half && (frac & 1u) != 0u);
            else if (rc == 1u) inc = (sign != 0u);
            else if (rc == 2u) inc = (sign == 0u);
        }
        if (inc) {
            ++frac;
            if (frac >= 0x800000u) {
                frac = 0u;
                ++exp;
            }
        }
    }
    return (sign << 31) | (exp << 23) | frac;
}

// ============================================================================
// ARMv7-A / Thumb-2
// ============================================================================

IsaArmV7Kind IsaArmV7ClassifyA32(uint32_t word, uint32_t fpscr) {
    const uint32_t cond = word >> 28;
    const uint32_t len = (fpscr >> 16) & 7u;
    if (word == 0xE320F005u) return ISA_ARM_NOP_HINT; // sevl (unallocated hint on v7)
    if ((word & 0x0FF00FFFu) == 0x01900F9Fu && cond != 0xFu) return ISA_ARM_LDREX;
    if ((word & 0x0FF00FF0u) == 0x01800F90u && cond != 0xFu) return ISA_ARM_STREX;
    if (word == 0xEE300A81u) return (len == 0u) ? ISA_ARM_VADD_F32 : ISA_ARM_UNDEF;
    if (word == 0xEEB20A60u) return ISA_ARM_VCVTB_F32_F16;
    if (word == 0xEEE10A10u) return ISA_ARM_VMSR_FPSCR;
    if (word == 0xF2010F12u) return ISA_ARM_VRECPS_F32;
    // SDIV, LDA/LDAEX, VFPv4 VFMA, ARMv8 VCVTB.F64.F16/VSELEQ/VRINTM/VMAXNM/CRC32/AESE/VMULL.P64
    return ISA_ARM_UNDEF;
}

IsaArmV7Kind IsaArmV7ClassifyT32(uint16_t h0, uint16_t h1) {
    if (h0 == 0xF85Fu && (h1 & 0xF000u) == 0x1000u) return ISA_ARM_T32_LDR_LIT;
    if (h0 == 0xF81Fu && (h1 & 0xF000u) == 0x1000u) return ISA_ARM_T32_LDRB_LIT;
    if (h0 == 0xF93Fu && (h1 & 0xF000u) == 0x1000u) return ISA_ARM_T32_LDRSH_LIT;
    if ((h0 == 0xF81Fu || h0 == 0xF93Fu) && (h1 & 0xF000u) == 0xF000u) return ISA_ARM_NOP_HINT;
    return ISA_ARM_UNDEF; // e.g. T32 UDIV 0xFBB1 0xF0F2 undefined on Cortex-A9
}

uint32_t IsaArmF16ToF32(uint16_t h) {
    const uint32_t sign = ((uint32_t)h >> 15) << 31;
    const uint32_t exp = ((uint32_t)h >> 10) & 0x1Fu;
    const uint32_t frac = (uint32_t)h & 0x3FFu;
    if (exp == 0u) {
        if (frac == 0u) return sign;
        uint32_t e = 127u - 14u;
        uint32_t f = frac;
        while ((f & 0x400u) == 0u) {
            f <<= 1;
            --e;
        }
        return sign | (e << 23) | ((f & 0x3FFu) << 13);
    }
    if (exp == 31u) {
        return sign | (0xFFu << 23) | (frac << 13);
    }
    return sign | ((exp + (127u - 15u)) << 23) | (frac << 13);
}

uint32_t IsaArmV7VrecpsF32(uint32_t a, uint32_t b) {
    // ARMv7 VRECPS rounds the single-precision product before subtracting from 2.0f: volatile, as GCC
    // makes one fused operation of the two where the processor has one (the PS3's, ARM64), which rounds once.
    const volatile float prod = BitsToF32(a) * BitsToF32(b);
    return F32ToBits(2.0f - prod);
}

// ============================================================================
// Z80
// ============================================================================

void IsaZ80Reset(IsaZ80Cpu *cpu) {
    memset(cpu, 0, sizeof(*cpu));
}

static uint8_t Z80Rd(const IsaZ80Cpu *c, uint16_t a) {
    return (a < sizeof(c->mem)) ? c->mem[a] : 0u;
}

static void Z80Wr(IsaZ80Cpu *c, uint16_t a, uint8_t v) {
    if (a < sizeof(c->mem)) c->mem[a] = v;
}

static uint8_t Z80Fetch(IsaZ80Cpu *c) {
    const uint8_t v = Z80Rd(c, c->pc);
    c->pc = (uint16_t)(c->pc + 1u);
    return v;
}

static uint16_t Z80Fetch16(IsaZ80Cpu *c) {
    const uint16_t lo = Z80Fetch(c);
    const uint16_t hi = Z80Fetch(c);
    return (uint16_t)(lo | (hi << 8));
}

static void Z80Push16(IsaZ80Cpu *c, uint16_t v) {
    c->sp = (uint16_t)(c->sp - 1u);
    Z80Wr(c, c->sp, (uint8_t)(v >> 8));
    c->sp = (uint16_t)(c->sp - 1u);
    Z80Wr(c, c->sp, (uint8_t)(v & 0xFFu));
}

static uint16_t Z80Pop16(IsaZ80Cpu *c) {
    const uint16_t lo = Z80Rd(c, c->sp);
    c->sp = (uint16_t)(c->sp + 1u);
    const uint16_t hi = Z80Rd(c, c->sp);
    c->sp = (uint16_t)(c->sp + 1u);
    return (uint16_t)(lo | (hi << 8));
}

static void Z80AddA(IsaZ80Cpu *c, uint8_t val) {
    const uint16_t sum = (uint16_t)c->a + (uint16_t)val;
    const uint8_t res = (uint8_t)sum;
    uint8_t f = 0;
    if (res == 0u) f |= 0x40u;
    if (res & 0x80u) f |= 0x80u;
    if (((c->a & 0xFu) + (val & 0xFu)) > 0xFu) f |= 0x10u;
    if (sum > 0xFFu) f |= 0x01u;
    c->a = res;
    c->f = f;
}

void IsaZ80Step(IsaZ80Cpu *c) {
    if (c->nmi && !c->nmi_prev) {
        c->nmi_prev = 1u;
        c->halt = 0u;
        c->iff2 = c->iff1;
        c->iff1 = 0u;
        Z80Push16(c, c->pc);
        c->pc = 0x0066u;
        c->wz = 0x0066u;
        return;
    }
    if (!c->nmi) c->nmi_prev = 0u;
    if (c->irq && c->iff1 && !c->ei_delay) {
        c->halt = 0u;
        c->iff1 = 0u;
        c->iff2 = 0u;
        Z80Push16(c, c->pc);
        c->pc = 0x0038u;
        c->wz = 0x0038u;
        return;
    }
    if (c->ei_delay) c->ei_delay = 0u;
    if (c->halt) return;

    const uint8_t op = Z80Fetch(c);
    switch (op) {
        case 0x00u: break; // NOP
        case 0x01u: c->c = Z80Fetch(c); c->b = Z80Fetch(c); break; // LD BC, nn
        case 0x02u: { // LD (BC), A
            const uint16_t addr = (uint16_t)((c->b << 8) | c->c);
            Z80Wr(c, addr, c->a);
            c->wz = (uint16_t)((c->a << 8) | ((addr + 1u) & 0xFFu));
            break;
        }
        case 0x06u: c->b = Z80Fetch(c); break; // LD B, n
        case 0x08u: { // EX AF, AF'
            uint8_t t = c->a; c->a = c->a2; c->a2 = t;
            t = c->f; c->f = c->f2; c->f2 = t;
            break;
        }
        case 0x0Au: { // LD A, (BC)
            const uint16_t addr = (uint16_t)((c->b << 8) | c->c);
            c->a = Z80Rd(c, addr);
            c->wz = (uint16_t)(addr + 1u);
            break;
        }
        case 0x10u: { // DJNZ e
            const int8_t e = (int8_t)Z80Fetch(c);
            c->b = (uint8_t)(c->b - 1u);
            if (c->b != 0u) {
                c->pc = (uint16_t)(c->pc + (uint16_t)(int16_t)e);
                c->wz = c->pc;
            }
            break;
        }
        case 0x11u: c->e = Z80Fetch(c); c->d = Z80Fetch(c); break; // LD DE, nn
        case 0x21u: c->l = Z80Fetch(c); c->h = Z80Fetch(c); break; // LD HL, nn
        case 0x27u: { // DAA
            uint8_t corr = 0;
            uint8_t carry = c->f & 1u;
            if ((c->f & 0x10u) || (c->a & 0xFu) > 9u) corr |= 0x06u;
            if (carry || c->a > 0x99u) {
                corr |= 0x60u;
                carry = 1u;
            }
            c->a = (uint8_t)((c->f & 2u) ? (c->a - corr) : (c->a + corr));
            c->f = (uint8_t)((c->a == 0u ? 0x40u : 0u) | (c->a & 0x80u) | carry);
            break;
        }
        case 0x32u: { // LD (nn), A
            const uint16_t addr = Z80Fetch16(c);
            Z80Wr(c, addr, c->a);
            c->wz = (uint16_t)((c->a << 8) | ((addr + 1u) & 0xFFu));
            break;
        }
        case 0x3Au: { // LD A, (nn)
            const uint16_t addr = Z80Fetch16(c);
            c->a = Z80Rd(c, addr);
            c->wz = (uint16_t)(addr + 1u);
            break;
        }
        case 0x3Cu: c->a = (uint8_t)(c->a + 1u); break; // INC A
        case 0x3Eu: c->a = Z80Fetch(c); break; // LD A, n
        case 0x76u: c->halt = 1u; break; // HALT
        case 0x80u: Z80AddA(c, c->b); break; // ADD A, B
        case 0xB7u: c->f = (uint8_t)((c->a == 0u ? 0x40u : 0u) | (c->a & 0x80u)); break; // OR A
        case 0xC6u: Z80AddA(c, Z80Fetch(c)); break; // ADD A, n
        case 0xC9u: c->pc = Z80Pop16(c); c->wz = c->pc; break; // RET
        case 0xD9u: { // EXX
            uint8_t t;
            t = c->b; c->b = c->b2; c->b2 = t; t = c->c; c->c = c->c2; c->c2 = t;
            t = c->d; c->d = c->d2; c->d2 = t; t = c->e; c->e = c->e2; c->e2 = t;
            t = c->h; c->h = c->h2; c->h2 = t; t = c->l; c->l = c->l2; c->l2 = t;
            break;
        }
        case 0xDDu: {
            const uint8_t sub = Z80Fetch(c);
            if (sub == 0x21u) {
                c->ix = Z80Fetch16(c);
            } else if (sub == 0x36u) {
                const int8_t d = (int8_t)Z80Fetch(c);
                const uint8_t n = Z80Fetch(c);
                const uint16_t addr = (uint16_t)(c->ix + (uint16_t)(int16_t)d);
                Z80Wr(c, addr, n);
                c->wz = addr;
            } else if (sub == 0x7Eu) {
                const int8_t d = (int8_t)Z80Fetch(c);
                const uint16_t addr = (uint16_t)(c->ix + (uint16_t)(int16_t)d);
                c->a = Z80Rd(c, addr);
                c->wz = addr;
            } else if (sub == 0xCBu) {
                const int8_t d = (int8_t)Z80Fetch(c);
                const uint8_t cb = Z80Fetch(c);
                const uint16_t addr = (uint16_t)(c->ix + (uint16_t)(int16_t)d);
                uint8_t v = Z80Rd(c, addr);
                if ((cb & 0xC0u) == 0xC0u) { // SET b, (IX+d)
                    v |= (uint8_t)(1u << ((cb >> 3) & 7u));
                } else if ((cb & 0xF8u) == 0x20u) { // SLA (IX+d)[, r]
                    c->f = (v >> 7) & 1u;
                    v = (uint8_t)(v << 1);
                }
                Z80Wr(c, addr, v);
                if ((cb & 7u) == 0u) c->b = v;
                c->wz = addr;
            }
            break;
        }
        case 0xEDu: {
            const uint8_t sub = Z80Fetch(c);
            if (sub == 0x45u) { // RETN
                c->iff1 = c->iff2;
                c->pc = Z80Pop16(c);
                c->wz = c->pc;
            } else if (sub == 0x52u) { // SBC HL, DE
                const uint16_t hl = (uint16_t)((c->h << 8) | c->l);
                const uint16_t de = (uint16_t)((c->d << 8) | c->e);
                const int32_t diff = (int32_t)hl - (int32_t)de - (int32_t)(c->f & 1u);
                c->wz = (uint16_t)(hl + 1u);
                c->h = (uint8_t)((diff >> 8) & 0xFF);
                c->l = (uint8_t)(diff & 0xFF);
                c->f = (uint8_t)((diff < 0 ? 1u : 0u) | 2u | ((diff & 0xFFFF) == 0 ? 0x40u : 0u));
            } else if (sub == 0x56u) { // IM 1
                c->im = 1u;
            } else if (sub == 0xB0u) { // LDIR
                uint16_t hl = (uint16_t)((c->h << 8) | c->l);
                uint16_t de = (uint16_t)((c->d << 8) | c->e);
                uint16_t bc = (uint16_t)((c->b << 8) | c->c);
                Z80Wr(c, de, Z80Rd(c, hl));
                ++hl; ++de; --bc;
                c->h = (uint8_t)(hl >> 8); c->l = (uint8_t)hl;
                c->d = (uint8_t)(de >> 8); c->e = (uint8_t)de;
                c->b = (uint8_t)(bc >> 8); c->c = (uint8_t)bc;
                if (bc != 0u) {
                    c->pc = (uint16_t)(c->pc - 2u);
                    c->wz = (uint16_t)(c->pc + 1u);
                }
            }
            break;
        }
        case 0xFBu: c->iff1 = 1u; c->iff2 = 1u; c->ei_delay = 1u; break; // EI
        default: break;
    }
}

// ============================================================================
// 6502 / 2A03 / 65C02 / W65C816S
// ============================================================================

void Isa6502Init(Isa6502Cpu *cpu, Isa6502Model model, uint16_t a, uint16_t x, uint16_t y,
                 uint8_t p) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->model = model;
    cpu->a = a;
    cpu->x = x;
    cpu->y = y;
    cpu->p = p;
    cpu->s = 0x01FDu;
    cpu->pc = 0x0200u;
    cpu->emu = 1u;
}

static uint8_t M65Rd(const Isa6502Cpu *c, uint32_t addr) {
    return (addr < sizeof(c->mem)) ? c->mem[addr] : 0u;
}

static void M65Wr(Isa6502Cpu *c, uint32_t addr, uint8_t v) {
    if (addr < sizeof(c->mem)) c->mem[addr] = v;
}

static uint8_t M65Fetch(Isa6502Cpu *c) {
    const uint32_t addr = ((uint32_t)c->pbr << 16) | c->pc;
    c->pc = (uint16_t)(c->pc + 1u);
    return M65Rd(c, addr);
}

static void M65Push(Isa6502Cpu *c, uint8_t v) {
    M65Wr(c, c->emu ? (0x0100u | (c->s & 0xFFu)) : c->s, v);
    if (c->emu) {
        c->s = (uint16_t)(0x0100u | ((c->s - 1u) & 0xFFu));
    } else {
        c->s = (uint16_t)(c->s - 1u);
    }
}

static uint8_t M65Pop(Isa6502Cpu *c) {
    if (c->emu) {
        c->s = (uint16_t)(0x0100u | ((c->s + 1u) & 0xFFu));
        return M65Rd(c, 0x0100u | (c->s & 0xFFu));
    }
    c->s = (uint16_t)(c->s + 1u);
    return M65Rd(c, c->s);
}

static void M65SetNZ8(Isa6502Cpu *c, uint8_t v) {
    c->p = (uint8_t)((c->p & ~0x82u) | (v == 0u ? 0x02u : 0u) | (v & 0x80u));
}

static void M65SetNZ16(Isa6502Cpu *c, uint16_t v) {
    c->p = (uint8_t)((c->p & ~0x82u) | (v == 0u ? 0x02u : 0u) | ((v & 0x8000u) ? 0x80u : 0u));
}

static void M65Adc8(Isa6502Cpu *c, uint8_t val) {
    const uint8_t a = (uint8_t)(c->a & 0xFFu);
    const uint8_t cin = c->p & 1u;
    const uint16_t bin = (uint16_t)a + (uint16_t)val + (uint16_t)cin;
    if ((c->p & 0x08u) && c->model != ISA_6502_2A03) {
        uint32_t lo = (a & 0xFu) + (val & 0xFu) + cin;
        uint32_t hi = (a & 0xF0u) + (val & 0xF0u);
        if (lo > 9u) { lo += 6u; }
        hi += (lo & 0x10u);
        const uint8_t pre_hi = (uint8_t)((hi & 0xF0u) | (lo & 0xFu));
        const bool vflag = (~(a ^ val) & (a ^ pre_hi) & 0x80u) != 0u;
        uint8_t carry = 0;
        if (hi > 0x90u) { hi += 0x60u; carry = 1u; }
        const uint8_t res = (uint8_t)((hi & 0xF0u) | (lo & 0xFu));
        c->a = (uint16_t)((c->a & 0xFF00u) | res);
        c->p = (uint8_t)((c->p & ~0xC3u) | carry | (vflag ? 0x40u : 0u));
        if (c->model == ISA_6502_NMOS) {
            if ((bin & 0xFFu) == 0u) c->p |= 0x02u;
            if (pre_hi & 0x80u) c->p |= 0x80u;
        } else {
            M65SetNZ8(c, res);
        }
    } else {
        const uint8_t res = (uint8_t)bin;
        const bool vflag = (~(a ^ val) & (a ^ res) & 0x80u) != 0u;
        c->a = (uint16_t)((c->a & 0xFF00u) | res);
        c->p = (uint8_t)((c->p & ~0xC3u) | (bin > 0xFFu ? 1u : 0u) | (vflag ? 0x40u : 0u));
        M65SetNZ8(c, res);
    }
}

static void M65Adc16(Isa6502Cpu *c, uint16_t val) {
    const uint16_t a = c->a;
    const uint32_t cin = c->p & 1u;
    if (c->p & 0x08u) {
        uint32_t res = 0, carry = cin;
        for (uint32_t nib = 0; nib < 4u; ++nib) {
            uint32_t s = ((a >> (4u * nib)) & 0xFu) + ((val >> (4u * nib)) & 0xFu) + carry;
            if (s > 9u) { s += 6u; carry = 1u; } else { carry = 0u; }
            res |= (s & 0xFu) << (4u * nib);
        }
        c->a = (uint16_t)res;
        c->p = (uint8_t)((c->p & ~0x01u) | carry);
        M65SetNZ16(c, c->a);
    } else {
        const uint32_t sum = (uint32_t)a + (uint32_t)val + cin;
        const uint16_t res = (uint16_t)sum;
        const bool vflag = (~(a ^ val) & (a ^ res) & 0x8000u) != 0u;
        c->a = res;
        c->p = (uint8_t)((c->p & ~0x41u) | (sum > 0xFFFFu ? 1u : 0u) | (vflag ? 0x40u : 0u));
        M65SetNZ16(c, res);
    }
}

void Isa6502Step(Isa6502Cpu *c) {
    const bool m16 = (c->model == ISA_6502_65C816 && !c->emu && (c->p & 0x20u) == 0u);
    const bool x16 = (c->model == ISA_6502_65C816 && !c->emu && (c->p & 0x10u) == 0u);
    const uint8_t op = M65Fetch(c);
    switch (op) {
        case 0x00u: { // BRK
            const uint16_t ret = (uint16_t)(c->pc + 1u);
            M65Push(c, (uint8_t)(ret >> 8));
            M65Push(c, (uint8_t)(ret & 0xFFu));
            M65Push(c, (uint8_t)(c->p | 0x30u));
            c->p |= 0x04u;
            if (c->model == ISA_6502_65C02) c->p &= (uint8_t)~0x08u;
            c->pc = (uint16_t)(M65Rd(c, 0xFFFEu) | ((uint16_t)M65Rd(c, 0xFFFFu) << 8));
            break;
        }
        case 0x04u: { // TSB zp (65C02)
            const uint8_t zp = M65Fetch(c);
            const uint8_t v = M65Rd(c, zp);
            c->p = (uint8_t)((c->p & ~0x02u) | (((v & (uint8_t)c->a) == 0u) ? 0x02u : 0u));
            M65Wr(c, zp, (uint8_t)(v | (uint8_t)c->a));
            break;
        }
        case 0x18u: c->p &= (uint8_t)~0x01u; break; // CLC
        case 0x22u: { // JSL long (65C816)
            const uint16_t lo = M65Fetch(c);
            const uint16_t hi = M65Fetch(c);
            const uint8_t bank = M65Fetch(c);
            const uint16_t ret = (uint16_t)(c->pc - 1u);
            M65Push(c, c->pbr);
            M65Push(c, (uint8_t)(ret >> 8));
            M65Push(c, (uint8_t)(ret & 0xFFu));
            c->pbr = bank;
            c->pc = (uint16_t)(lo | (hi << 8));
            break;
        }
        case 0x2Bu: { // PLD (65C816)
            const uint16_t lo = M65Pop(c);
            const uint16_t hi = M65Pop(c);
            c->d = (uint16_t)(lo | (hi << 8));
            M65SetNZ16(c, c->d);
            break;
        }
        case 0x54u: { // MVN dst, src (65C816)
            const uint8_t dst_b = M65Fetch(c);
            const uint8_t src_b = M65Fetch(c);
            c->dbr = dst_b;
            const uint8_t byte = M65Rd(c, ((uint32_t)src_b << 16) | c->x);
            M65Wr(c, ((uint32_t)dst_b << 16) | c->y, byte);
            c->x = (uint16_t)(c->x + 1u);
            c->y = (uint16_t)(c->y + 1u);
            c->a = (uint16_t)(c->a - 1u);
            if (c->a != 0xFFFFu) c->pc = (uint16_t)(c->pc - 3u);
            break;
        }
        case 0x64u: M65Wr(c, M65Fetch(c), 0u); break; // STZ zp (65C02)
        case 0x69u: { // ADC #imm
            if (m16) {
                const uint16_t lo = M65Fetch(c), hi = M65Fetch(c);
                M65Adc16(c, (uint16_t)(lo | (hi << 8)));
            } else {
                M65Adc8(c, M65Fetch(c));
            }
            break;
        }
        case 0x6Bu: { // RTL (65C816)
            const uint16_t lo = M65Pop(c);
            const uint16_t hi = M65Pop(c);
            c->pbr = M65Pop(c);
            c->pc = (uint16_t)((lo | (hi << 8)) + 1u);
            break;
        }
        case 0x6Cu: { // JMP (abs)
            const uint16_t lo = M65Fetch(c), hi = M65Fetch(c);
            const uint16_t ptr = (uint16_t)(lo | (hi << 8));
            const uint16_t ptr_hi = (c->model == ISA_6502_NMOS)
                                        ? (uint16_t)((ptr & 0xFF00u) | ((ptr + 1u) & 0xFFu))
                                        : (uint16_t)(ptr + 1u);
            c->pc = (uint16_t)(M65Rd(c, ptr) | ((uint16_t)M65Rd(c, ptr_hi) << 8));
            break;
        }
        case 0x7Au: { // PLY (65C02)
            const uint8_t v = M65Pop(c);
            c->y = v;
            M65SetNZ8(c, v);
            break;
        }
        case 0x7Bu: c->a = c->d; M65SetNZ16(c, c->a); break; // TDC (65C816)
        case 0x89u: { // BIT #imm (65C02: only Z affected)
            const uint8_t imm = M65Fetch(c);
            c->p = (uint8_t)((c->p & ~0x02u) | (((imm & (uint8_t)c->a) == 0u) ? 0x02u : 0u));
            break;
        }
        case 0xA0u: { // LDY #imm
            const uint16_t lo = M65Fetch(c);
            c->y = x16 ? (uint16_t)(lo | ((uint16_t)M65Fetch(c) << 8)) : lo;
            if (x16) M65SetNZ16(c, c->y); else M65SetNZ8(c, (uint8_t)c->y);
            break;
        }
        case 0xA2u: { // LDX #imm
            const uint16_t lo = M65Fetch(c);
            c->x = x16 ? (uint16_t)(lo | ((uint16_t)M65Fetch(c) << 8)) : lo;
            if (x16) M65SetNZ16(c, c->x); else M65SetNZ8(c, (uint8_t)c->x);
            break;
        }
        case 0xA5u: { // LDA zp
            const uint8_t v = M65Rd(c, M65Fetch(c));
            c->a = (uint16_t)((c->a & 0xFF00u) | v);
            M65SetNZ8(c, v);
            break;
        }
        case 0xA7u: { // LAX zp (NMOS undocumented)
            const uint8_t v = M65Rd(c, M65Fetch(c));
            c->a = v; c->x = v;
            M65SetNZ8(c, v);
            break;
        }
        case 0xA9u: { // LDA #imm
            const uint16_t lo = M65Fetch(c);
            if (m16) {
                c->a = (uint16_t)(lo | ((uint16_t)M65Fetch(c) << 8));
                M65SetNZ16(c, c->a);
            } else {
                c->a = (uint16_t)((c->a & 0xFF00u) | lo);
                M65SetNZ8(c, (uint8_t)lo);
            }
            break;
        }
        case 0xAFu: { // LDA long (65C816)
            const uint32_t lo = M65Fetch(c), hi = M65Fetch(c), bank = M65Fetch(c);
            const uint32_t addr = (bank << 16) | (hi << 8) | lo;
            if (m16) {
                c->a = (uint16_t)(M65Rd(c, addr) | ((uint16_t)M65Rd(c, addr + 1u) << 8));
                M65SetNZ16(c, c->a);
            } else {
                const uint8_t v = M65Rd(c, addr);
                c->a = (uint16_t)((c->a & 0xFF00u) | v);
                M65SetNZ8(c, v);
            }
            break;
        }
        case 0xC2u: c->p &= (uint8_t)~M65Fetch(c); break; // REP #imm (65C816)
        case 0xC7u: { // DCP zp (NMOS undocumented)
            const uint8_t zp = M65Fetch(c);
            const uint8_t v = (uint8_t)(M65Rd(c, zp) - 1u);
            M65Wr(c, zp, v);
            const uint8_t diff = (uint8_t)((c->a & 0xFFu) - v);
            c->p = (uint8_t)((c->p & ~0x01u) | (((c->a & 0xFFu) >= v) ? 1u : 0u));
            M65SetNZ8(c, diff);
            break;
        }
        case 0xCBu: { // SBX #imm (NMOS undocumented)
            const uint8_t imm = M65Fetch(c);
            const uint8_t ax = (uint8_t)((c->a & c->x) & 0xFFu);
            const uint8_t res = (uint8_t)(ax - imm);
            c->x = res;
            c->p = (uint8_t)((c->p & ~0x01u) | (ax >= imm ? 1u : 0u));
            M65SetNZ8(c, res);
            break;
        }
        case 0xDAu: M65Push(c, (uint8_t)c->x); break; // PHX (65C02)
        case 0xEBu: { // XBA (65C816)
            c->a = (uint16_t)((c->a >> 8) | ((c->a & 0xFFu) << 8));
            M65SetNZ8(c, (uint8_t)(c->a & 0xFFu));
            break;
        }
        case 0xF4u: { // PEA abs (65C816)
            const uint8_t lo = M65Fetch(c), hi = M65Fetch(c);
            M65Push(c, hi);
            M65Push(c, lo);
            break;
        }
        case 0xF8u: c->p |= 0x08u; break; // SED
        case 0xFBu: { // XCE (65C816)
            const uint8_t old_c = c->p & 1u;
            c->p = (uint8_t)((c->p & ~1u) | (c->emu & 1u));
            c->emu = old_c;
            break;
        }
        default: break;
    }
}

// ============================================================================
// MC6809
// ============================================================================

void Isa6809Reset(Isa6809Cpu *cpu, uint16_t pc) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->pc = pc;
}

static uint8_t M68Rd8(const Isa6809Cpu *c, uint16_t a) {
    return (a < sizeof(c->mem)) ? c->mem[a] : 0u;
}

static uint16_t M68Rd16(const Isa6809Cpu *c, uint16_t a) {
    return (uint16_t)(((uint16_t)M68Rd8(c, a) << 8) | M68Rd8(c, (uint16_t)(a + 1u)));
}

static void M68Wr8(Isa6809Cpu *c, uint16_t a, uint8_t v) {
    if (a < sizeof(c->mem)) c->mem[a] = v;
}

static void M68Wr16(Isa6809Cpu *c, uint16_t a, uint16_t v) {
    M68Wr8(c, a, (uint8_t)(v >> 8));
    M68Wr8(c, (uint16_t)(a + 1u), (uint8_t)(v & 0xFFu));
}

static uint8_t M68Fetch8(Isa6809Cpu *c) {
    const uint8_t v = M68Rd8(c, c->pc);
    c->pc = (uint16_t)(c->pc + 1u);
    return v;
}

static uint16_t M68Fetch16(Isa6809Cpu *c) {
    const uint16_t hi = M68Fetch8(c), lo = M68Fetch8(c);
    return (uint16_t)((hi << 8) | lo);
}

static uint16_t M68GetReg(const Isa6809Cpu *c, uint8_t code) {
    switch (code) {
        case 0u: return (uint16_t)(((uint16_t)c->a << 8) | c->b);
        case 1u: return c->x;
        case 2u: return c->y;
        case 3u: return c->u;
        case 4u: return c->s;
        case 5u: return c->pc;
        case 8u: return c->a;
        case 9u: return c->b;
        case 10u: return c->cc;
        case 11u: return c->dp;
        default: return 0xFFFFu;
    }
}

static void M68SetReg(Isa6809Cpu *c, uint8_t code, uint16_t v) {
    switch (code) {
        case 0u: c->a = (uint8_t)(v >> 8); c->b = (uint8_t)v; break;
        case 1u: c->x = v; break;
        case 2u: c->y = v; break;
        case 3u: c->u = v; break;
        case 4u: c->s = v; break;
        case 5u: c->pc = v; break;
        case 8u: c->a = (uint8_t)v; break;
        case 9u: c->b = (uint8_t)v; break;
        case 10u: c->cc = (uint8_t)v; break;
        case 11u: c->dp = (uint8_t)v; break;
        default: break;
    }
}

static uint16_t M68IdxEa(Isa6809Cpu *c) {
    const uint8_t pb = M68Fetch8(c);
    if ((pb & 0x80u) == 0u) {
        int16_t off = (int16_t)(pb & 0x1Fu);
        if (off & 0x10) off |= (int16_t)~0x1F;
        return (uint16_t)(c->x + (uint16_t)off);
    }
    if (pb == 0x80u) { const uint16_t ea = c->x; c->x = (uint16_t)(c->x + 1u); return ea; }
    if (pb == 0x84u) return c->x;
    if (pb == 0x9Fu) return M68Rd16(c, M68Fetch16(c));
    return 0u;
}

void Isa6809Step(Isa6809Cpu *c) {
    const uint8_t op = M68Fetch8(c);
    switch (op) {
        case 0x12u: break; // NOP
        case 0x19u: { // DAA
            uint8_t corr = 0, carry = c->cc & 1u;
            if ((c->cc & 0x20u) || (c->a & 0xFu) > 9u) corr |= 0x06u;
            if (carry || (c->a & 0xF0u) > 0x90u || ((c->a & 0xF0u) > 0x80u && (c->a & 0xFu) > 9u)) {
                corr |= 0x60u;
                carry = 1u;
            }
            c->a = (uint8_t)(c->a + corr);
            c->cc = (uint8_t)((c->cc & ~0x0Du) | carry | (c->a == 0u ? 4u : 0u) |
                              ((c->a & 0x80u) ? 8u : 0u));
            break;
        }
        case 0x1Du: c->a = (c->b & 0x80u) ? 0xFFu : 0x00u; break; // SEX
        case 0x1Eu: { // EXG
            const uint8_t pb = M68Fetch8(c);
            const uint16_t v1 = M68GetReg(c, (uint8_t)(pb >> 4));
            const uint16_t v2 = M68GetReg(c, (uint8_t)(pb & 0xFu));
            M68SetReg(c, (uint8_t)(pb >> 4), v2);
            M68SetReg(c, (uint8_t)(pb & 0xFu), v1);
            break;
        }
        case 0x1Fu: { // TFR
            const uint8_t pb = M68Fetch8(c);
            M68SetReg(c, (uint8_t)(pb & 0xFu), M68GetReg(c, (uint8_t)(pb >> 4)));
            break;
        }
        case 0x30u: c->x = M68IdxEa(c); break; // LEAX
        case 0x34u: { // PSHS
            const uint8_t m = M68Fetch8(c);
            if (m & 0x04u) { c->s = (uint16_t)(c->s - 1u); M68Wr8(c, c->s, c->b); }
            if (m & 0x02u) { c->s = (uint16_t)(c->s - 1u); M68Wr8(c, c->s, c->a); }
            break;
        }
        case 0x35u: { // PULS
            const uint8_t m = M68Fetch8(c);
            if (m & 0x02u) { c->a = M68Rd8(c, c->s); c->s = (uint16_t)(c->s + 1u); }
            if (m & 0x04u) { c->b = M68Rd8(c, c->s); c->s = (uint16_t)(c->s + 1u); }
            break;
        }
        case 0x39u: c->pc = M68Rd16(c, c->s); c->s = (uint16_t)(c->s + 2u); break; // RTS
        case 0x3Au: c->x = (uint16_t)(c->x + c->b); break; // ABX
        case 0x3Du: { // MUL
            const uint16_t p = (uint16_t)((uint16_t)c->a * (uint16_t)c->b);
            c->a = (uint8_t)(p >> 8);
            c->b = (uint8_t)p;
            c->cc = (uint8_t)((c->cc & ~0x05u) | (p == 0u ? 4u : 0u) | ((p & 0x80u) ? 1u : 0u));
            break;
        }
        case 0x83u: { // SUBD #imm16
            const uint16_t d = (uint16_t)(((uint16_t)c->a << 8) | c->b) - M68Fetch16(c);
            c->a = (uint8_t)(d >> 8); c->b = (uint8_t)d;
            break;
        }
        case 0x86u: c->a = M68Fetch8(c); break; // LDA #imm
        case 0x8Bu: { // ADDA #imm
            const uint8_t v = M68Fetch8(c);
            const uint16_t s = (uint16_t)c->a + (uint16_t)v;
            c->cc = (uint8_t)((((c->a & 0xFu) + (v & 0xFu)) > 0xFu ? 0x20u : 0u) |
                              (s > 0xFFu ? 1u : 0u));
            c->a = (uint8_t)s;
            break;
        }
        case 0x8Du: { // BSR rel8
            const int8_t rel = (int8_t)M68Fetch8(c);
            c->s = (uint16_t)(c->s - 2u);
            M68Wr16(c, c->s, c->pc);
            c->pc = (uint16_t)(c->pc + (uint16_t)(int16_t)rel);
            break;
        }
        case 0x8Eu: c->x = M68Fetch16(c); break; // LDX #imm16
        case 0x97u: M68Wr8(c, (uint16_t)(((uint16_t)c->dp << 8) | M68Fetch8(c)), c->a); break;
        case 0xA6u: c->a = M68Rd8(c, M68IdxEa(c)); break; // LDA idx
        case 0xC3u: { // ADDD #imm16
            const uint16_t d = (uint16_t)(((uint16_t)c->a << 8) | c->b) + M68Fetch16(c);
            c->a = (uint8_t)(d >> 8); c->b = (uint8_t)d;
            break;
        }
        case 0xC6u: c->b = M68Fetch8(c); break; // LDB #imm
        case 0xCCu: { const uint16_t d = M68Fetch16(c); c->a = (uint8_t)(d >> 8); c->b = (uint8_t)d; break; }
        case 0xD7u: M68Wr8(c, (uint16_t)(((uint16_t)c->dp << 8) | M68Fetch8(c)), c->b); break;
        case 0xE6u: c->b = M68Rd8(c, M68IdxEa(c)); break; // LDB idx
        default: break;
    }
}

// ============================================================================
// GPU: SM53 & SM86
// ============================================================================

uint64_t IsaSm53EncodeCtrl(uint32_t op_hi, uint32_t pred, bool pred_not, uint32_t cc_test,
                           uint32_t target24, uint32_t ra, bool has_guard, bool has_cc) {
    uint64_t w = (uint64_t)op_hi << 32;
    if (has_guard) {
        w |= ((uint64_t)(pred & 7u) << 16) | ((uint64_t)(pred_not ? 1u : 0u) << 19);
    }
    if (has_cc) {
        w |= (uint64_t)(cc_test & 0x1Fu);
    }
    w |= ((uint64_t)(target24 & 0xFFFFFFu) << 20);
    w |= ((uint64_t)(ra & 0xFFu) << 8);
    return w;
}

bool IsaSm53IpaValid(uint32_t mode, uint32_t rb, uint32_t rc) {
    // mode 0 (pass): rb and rc unused -> must be 255; mode 1 (multiply): rc unused -> 255;
    // mode 2 (constant/indexed): rb used -> must not be 255.
    if (mode == 0u) return rb == 255u && rc == 255u;
    if (mode == 1u) return rc == 255u;
    if (mode == 2u) return rb != 255u;
    return false;
}

bool IsaSm86WarpStep(uint64_t lo, uint64_t hi, uint32_t active_mask, uint32_t *pc,
                     uint32_t *warp_exc, uint32_t *lane_exc_out) {
    (void)hi;
    const uint32_t op12 = (uint32_t)(lo & 0xFFFu);
    const uint32_t pred = (uint32_t)((lo >> 12) & 7u);
    const bool pnot = ((lo >> 15) & 1u) != 0u;
    // PT is pred 7 (always true); @!PT executes in no lane and advances PC by 16.
    if (pred == 7u && pnot) {
        *pc += 16u;
        return true;
    }
    if (op12 == 0x000u) {
        for (uint32_t lane = 0; lane < 32u; ++lane) {
            if ((active_mask & (1u << lane)) != 0u) {
                *warp_exc = 1u;
                lane_exc_out[lane] = 1u;
                return false;
            }
        }
    }
    *pc += 16u;
    return true;
}

// ============================================================================
// GPU: GCN & RDNA
// ============================================================================

uint32_t IsaGcnEvalOp(uint32_t op, uint32_t a, uint32_t b) {
    switch (op) {
        case 0u: { // s_absdiff_i32: 32-bit wrapping signed difference, then abs
            const int32_t d = (int32_t)(a - b);
            return (d < 0 && d != (int32_t)0x80000000u) ? (uint32_t)(-d) : (uint32_t)d;
        }
        case 1u: { // s_bcnt0_i32_b32
            uint32_t x = ~a, n = 0;
            while (x) { n += x & 1u; x >>= 1; }
            return n;
        }
        case 2u: { // s_bcnt1_i32_b32
            uint32_t x = a, n = 0;
            while (x) { n += x & 1u; x >>= 1; }
            return n;
        }
        case 3u: { // s_ff0_i32_b32
            for (uint32_t i = 0; i < 32u; ++i) if (((a >> i) & 1u) == 0u) return i;
            return 0xFFFFFFFFu;
        }
        case 4u: { // s_ff1_i32_b32 / v_ffbl_b32
            for (uint32_t i = 0; i < 32u; ++i) if (((a >> i) & 1u) != 0u) return i;
            return 0xFFFFFFFFu;
        }
        case 5u: { // s_flbit_i32_b32 / v_ffbh_u32
            for (uint32_t i = 0; i < 32u; ++i) if (((a >> (31u - i)) & 1u) != 0u) return i;
            return 0xFFFFFFFFu;
        }
        case 6u: { // s_flbit_i32 / v_ffbh_i32 (count leading copies of sign bit - 1, or -1 if all same)
            const uint32_t sign = (a >> 31) & 1u;
            for (uint32_t i = 1u; i < 32u; ++i) {
                if (((a >> (31u - i)) & 1u) != sign) return i;
            }
            return 0xFFFFFFFFu;
        }
        case 7u: { // s_abs_i32
            const int32_t sa = (int32_t)a;
            return (sa < 0 && a != 0x80000000u) ? (uint32_t)(-sa) : a;
        }
        case 8u: return F32ToBits(1.0f / BitsToF32(a)); // v_rcp_f32
        case 9u: { // v_rsq_f32
            const float x = BitsToF32(a);
            if (x < 0.0f) return 0xFFC00000u;
            return F32ToBits(1.0f / sqrtf(x));
        }
        case 10u: { // v_sqrt_f32
            const float x = BitsToF32(a);
            if (x < 0.0f) return 0xFFC00000u;
            return F32ToBits(sqrtf(x));
        }
        default: return 0u;
    }
}

IsaRdnaDecodeInfo IsaRdnaDecode(const uint8_t *bytes, size_t len) {
    IsaRdnaDecodeInfo info = {0u, 0u};
    if (len < 4u) return info;
    const uint32_t w0 = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
                        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    const uint32_t top2 = w0 >> 30;
    const uint32_t top4 = w0 >> 28;
    const uint32_t top6 = w0 >> 26;
    const uint32_t top7 = w0 >> 25;
    const uint32_t top9 = w0 >> 23;
    if (top2 == 2u) {
        if (top9 == 0x17Du) { // SOP1
            const uint32_t ssrc0 = w0 & 0xFFu;
            info.enc_class = 1u;
            info.dwords = (ssrc0 == 0xFFu) ? 2u : 1u;
        } else if (top9 == 0x17Eu) { // SOPC
            const uint32_t ssrc0 = w0 & 0xFFu, ssrc1 = (w0 >> 8) & 0xFFu;
            info.enc_class = 2u;
            info.dwords = (ssrc0 == 0xFFu || ssrc1 == 0xFFu) ? 2u : 1u;
        } else if (top9 == 0x17Fu) { // SOPP
            info.enc_class = 3u;
            info.dwords = 1u;
        } else if (top4 == 0xBu) { // SOPK
            const uint32_t op = (w0 >> 23) & 0x1Fu;
            info.enc_class = 4u;
            info.dwords = (op == 0x15u) ? 2u : 1u; // s_setreg_imm32_b32 (gfx10)
        } else { // SOP2
            const uint32_t ssrc0 = w0 & 0xFFu, ssrc1 = (w0 >> 8) & 0xFFu;
            info.enc_class = 5u;
            info.dwords = (ssrc0 == 0xFFu || ssrc1 == 0xFFu) ? 2u : 1u;
        }
    } else if (top7 == 0x3Fu) { // VOP1
        const uint32_t src0 = w0 & 0x1FFu;
        info.enc_class = 6u;
        info.dwords = (src0 == 0xFFu || src0 == 0xFAu || src0 == 0xE9u || src0 == 0xF9u) ? 2u : 1u;
    } else if (top7 == 0x3Eu) { // VOPC
        const uint32_t src0 = w0 & 0x1FFu;
        info.enc_class = 7u;
        info.dwords = (src0 == 0xFFu || src0 == 0xFAu || src0 == 0xE9u || src0 == 0xF9u) ? 2u : 1u;
    } else if ((w0 >> 31) == 0u) { // VOP2
        const uint32_t op = (w0 >> 25) & 0x3Fu;
        const uint32_t src0 = w0 & 0x1FFu;
        info.enc_class = 8u;
        const bool has_k = (op == 0x2Cu || op == 0x2Du); // v_fmamk / v_fmaak
        info.dwords = (has_k || src0 == 0xFFu || src0 == 0xFAu || src0 == 0xE9u || src0 == 0xF9u)
                          ? 2u
                          : 1u;
    } else if (top6 == 0x35u || top6 == 0x33u) { // VOP3 / VOP3P
        info.enc_class = (top6 == 0x33u) ? 10u : 9u;
        info.dwords = 2u;
        if (len >= 8u) {
            const uint32_t w1 = (uint32_t)bytes[4] | ((uint32_t)bytes[5] << 8) |
                                ((uint32_t)bytes[6] << 16) | ((uint32_t)bytes[7] << 24);
            const uint32_t s0 = w1 & 0x1FFu, s1 = (w1 >> 9) & 0x1FFu, s2 = (w1 >> 18) & 0x1FFu;
            if (s0 == 0xFFu || s1 == 0xFFu || s2 == 0xFFu) info.dwords = 3u;
        }
    } else if (top6 == 0x36u) { // VINTRP
        info.enc_class = 11u;
        info.dwords = 2u;
    } else if (top6 == 0x3Cu) { // MIMG (NSA adds extra dwords)
        const uint32_t dwords_extra = (w0 >> 1) & 3u;
        info.enc_class = 12u;
        info.dwords = 2u + dwords_extra;
    } else if (top6 == 0x3Eu) { // EXP
        info.enc_class = 13u;
        info.dwords = 2u;
    } else if (top6 == 0x37u) { // FLAT / GLOBAL
        info.enc_class = 14u;
        info.dwords = 2u;
    }
    return info;
}

// ============================================================================
// GPU: R700
// ============================================================================

int32_t IsaR700DecodeCf(uint32_t word1) {
    const uint32_t alu_op = (word1 >> 26) & 0xFu;
    if (alu_op >= 8u && alu_op <= 14u) return 100 + (int32_t)alu_op; // CF_ALU_WORD1 (7 opcodes)
    const uint32_t cf_inst = (word1 >> 23) & 0x7Fu;
    if (cf_inst == 25u) return -1; // reserved in CF_WORD1
    if (cf_inst <= 26u) return (int32_t)cf_inst;
    return -1;
}

int32_t IsaR700DecodeAlu(uint32_t word1, bool *is_op3) {
    const uint32_t op3 = (word1 >> 13) & 0x1Fu;
    if (op3 >= 4u) {
        if (is_op3) *is_op3 = true;
        return 200 + (int32_t)op3;
    }
    if (is_op3) *is_op3 = false;
    return (int32_t)((word1 >> 7) & 0x7FFu);
}

int32_t IsaR700DecodeFetch(uint32_t word0, bool is_vtx) {
    const uint32_t inst = word0 & 0x1Fu;
    if (!is_vtx) {
        return (inst <= 29u) ? (int32_t)inst : -1;
    }
    if (inst == 0u || inst == 1u) return (int32_t)inst; // VTX_INST_FETCH / _SEMANTIC
    if (inst == 2u) { // VTX_INST_MEM
        const uint32_t mem_op = (word0 >> 8) & 7u;
        if (mem_op == 0u) return 300; // MEM_OP_RD_SCRATCH
        if (mem_op == 4u) return 304; // MEM_DSW_WORD0
        if (mem_op == 5u) return 305; // MEM_DSR_WORD0
        return -1;
    }
    return -1;
}

// ============================================================================
// GPU: PICA200
// ============================================================================

int32_t IsaPicaDecodeOp(uint32_t word) {
    const uint32_t op = (word >> 26) & 0x3Fu;
    if ((op >= 0x10u && op <= 0x11u) || (op >= 0x14u && op <= 0x17u) ||
        (op >= 0x1Cu && op <= 0x1Fu)) {
        return -1;
    }
    return (int32_t)op;
}

uint32_t IsaPicaF24ToF32(uint32_t v) {
    const uint32_t sign = (v >> 23) & 1u;
    const uint32_t exp = (v >> 16) & 0x7Fu;
    const uint32_t mant = v & 0xFFFFu;
    if (exp == 0u) {
        if (mant == 0u) return sign << 31;
        uint32_t e = 64u;
        uint32_t m = mant;
        while ((m & 0x10000u) == 0u) {
            m <<= 1;
            --e;
        }
        return (sign << 31) | ((e + 1u) << 23) | ((m & 0xFFFFu) << 7);
    }
    if (exp == 0x7Fu) {
        return (sign << 31) | (0xFFu << 23) | (mant << 7);
    }
    return (sign << 31) | ((exp + 64u) << 23) | (mant << 7);
}

uint32_t IsaPicaF32ToF24(uint32_t v) {
    const uint32_t sign = (v >> 31) & 1u;
    const uint32_t exp = (v >> 23) & 0xFFu;
    const uint32_t mant = v & 0x7FFFFFu;
    if (exp == 0u) return sign << 23;
    if (exp == 0xFFu) return (sign << 23) | (0x7Fu << 16) | (mant >> 7);
    if (exp <= 64u) return sign << 23;
    const uint32_t e24 = exp - 64u;
    if (e24 >= 0x7Fu) return (sign << 23) | (0x7Fu << 16);
    return (sign << 23) | (e24 << 16) | (mant >> 7);
}

uint32_t IsaPicaF20ToF32(uint32_t v) {
    return IsaPicaF24ToF32((v & 0xFFFFFu) << 4);
}

uint32_t IsaPicaMulF32(uint32_t a, uint32_t b) {
    // PICA rule: 0 * anything = +0 (even inf or NaN); NaN otherwise preserved.
    const bool az = (a & 0x7FFFFFFFu) == 0u;
    const bool bz = (b & 0x7FFFFFFFu) == 0u;
    if (az || bz) return 0u;
    return F32ToBits(BitsToF32(a) * BitsToF32(b));
}

uint32_t IsaPicaMinF32(uint32_t a, uint32_t b) {
    const float fa = BitsToF32(a), fb = BitsToF32(b);
    return (fa < fb) ? a : b; // comparison false on NaN -> returns second operand b
}

uint32_t IsaPicaMaxF32(uint32_t a, uint32_t b) {
    const float fa = BitsToF32(a), fb = BitsToF32(b);
    return (fa > fb) ? a : b; // comparison false on NaN -> returns second operand b
}

// ============================================================================
// GPU: RSX FP & VP
// ============================================================================

uint32_t IsaRsxFpFetchWord(uint32_t stored) {
    return (stored >> 16) | (stored << 16);
}

static uint16_t F32ToF16Simple(float f) {
    const uint32_t u = F32ToBits(f);
    const uint32_t sign = (u >> 16) & 0x8000u;
    const uint32_t exp = (u >> 23) & 0xFFu;
    const uint32_t frac = u & 0x7FFFFFu;
    if (exp == 0u) return (uint16_t)sign;
    return (uint16_t)(sign | ((exp - 112u) << 10) | (frac >> 13));
}

uint32_t IsaRsxPackFp16Pair(float lo, float hi) {
    return (uint32_t)F32ToF16Simple(lo) | ((uint32_t)F32ToF16Simple(hi) << 16);
}

void IsaRsxFpRunLoopIfe(float *r0_out, float *r1_out) {
    // Mirrors rsx/fp.lisp structured LOOP (count=3, add 2.0) + MOV.cc(-R0) + IFE.lt -> R1=1.0
    float r0 = 0.0f;
    for (uint32_t i = 0; i < 3u; ++i) r0 += 2.0f;
    const float cc = -r0;
    const float r1 = (cc < 0.0f) ? 1.0f : 2.0f;
    *r0_out = r0;
    *r1_out = r1;
}

void IsaRsxVpRunCallLoop(float *o0_out) {
    // Mirrors rsx/vp.lisp: R0=3.0; CAL sub (R1=10.0; RET); loop { R0 -= 1.0 } while (R0 > 0); o0=R0+R1
    float r0 = 3.0f;
    const float r1 = 10.0f;
    do {
        r0 -= 1.0f;
    } while (r0 > 0.0f);
    *o0_out = r0 + r1;
}

float IsaRsxVpAddrStackIndex(const float *consts, uint32_t init_a0, uint32_t temp_a0) {
    // Mirrors rsx/vp.lisp: A0.x = init_a0; PSH A0.x; A0.x = temp_a0; POP A0.x; return c[A0.x + 1]
    uint32_t stack[4] = {0};
    uint32_t sp = 0;
    uint32_t a0 = init_a0;
    stack[sp++] = a0;
    a0 = temp_a0;
    a0 = stack[--sp];
    return consts[a0 + 1u];
}

// ============================================================================
// GPU: GX FIFO
// ============================================================================

void IsaGxInit(IsaGxState *g) {
    memset(g, 0, sizeof(*g));
    g->bp_mask = 0xFFFFFFu;
}

void IsaGxBpLoad(IsaGxState *g, uint8_t reg, uint32_t val24) {
    val24 &= 0xFFFFFFu;
    if (reg == 0xFEu) {
        g->bp_mask = val24;
        return;
    }
    const uint32_t mask = g->bp_mask;
    g->bp_mask = 0xFFFFFFu;
    if (reg == 0x40u) {
        g->bp40_before_flush = g->bp[0x40u];
        ++g->flushes;
    }
    if (reg >= 0xE0u && reg <= 0xE7u && (val24 & 0x800000u) != 0u) {
        g->kreg[reg - 0xE0u] = val24;
        return;
    }
    g->bp[reg] = (g->bp[reg] & ~mask) | (val24 & mask);
    if (reg == 0x45u && (val24 & 2u) != 0u) {
        ++g->finish;
    } else if (reg == 0x47u) {
        g->token = (uint16_t)(val24 & 0xFFFFu);
    } else if (reg == 0x48u) {
        g->token = (uint16_t)(val24 & 0xFFFFu);
        ++g->token_int;
    }
}
