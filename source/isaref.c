// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "isaref.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

// Portable 64x64 -> 128-bit unsigned multiply without __int128 (works on 32-bit targets and
// under -DCPUREF_NO_INT128).
static void MulU64To128(uint64_t a, uint64_t b, uint64_t *hi_out, uint64_t *lo_out) {
    const uint64_t a_lo = a & 0xFFFFFFFFull;
    const uint64_t a_hi = a >> 32;
    const uint64_t b_lo = b & 0xFFFFFFFFull;
    const uint64_t b_hi = b >> 32;

    const uint64_t p0 = a_lo * b_lo;
    const uint64_t p1 = a_lo * b_hi;
    const uint64_t p2 = a_hi * b_lo;
    const uint64_t p3 = a_hi * b_hi;

    const uint64_t mid = (p0 >> 32) + (p1 & 0xFFFFFFFFull) + (p2 & 0xFFFFFFFFull);
    *lo_out = (p0 & 0xFFFFFFFFull) | (mid << 32);
    *hi_out = p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);
}

// Shift a 128-bit unsigned integer right by @p shift (0..127), ORing any shifted-out bits into
// bit 0 (sticky bit) when @p sticky is true.
static uint64_t Shr128Sticky(uint64_t hi, uint64_t lo, unsigned shift, bool sticky) {
    if (shift == 0u) {
        return lo;
    }
    if (shift >= 128u) {
        return (sticky && (hi != 0u || lo != 0u)) ? 1ull : 0ull;
    }
    if (shift >= 64u) {
        const unsigned s = shift - 64u;
        const uint64_t res = hi >> s;
        const uint64_t lost = (s == 0u ? 0ull : (hi << (64u - s))) | lo;
        return res | ((sticky && lost != 0u) ? 1ull : 0ull);
    }
    const uint64_t res = (hi << (64u - shift)) | (lo >> shift);
    const uint64_t lost = lo << (64u - shift);
    return res | ((sticky && lost != 0u) ? 1ull : 0ull);
}

// ---- AArch64 FP FZ/FZ16 before-rounding underflow ----

static uint64_t A64FzMulGeneric(uint64_t a, uint64_t b, unsigned we, unsigned wm, bool fz, bool dn,
                                uint32_t *fpsr) {
    const unsigned width = 1u + we + wm;
    const uint64_t emax = (1ull << we) - 1ull;
    const int32_t bias = (int32_t)((1ull << (we - 1u)) - 1ull);
    const uint64_t frac_mask = (1ull << wm) - 1ull;
    const uint64_t qnan_bit = 1ull << (wm - 1u);
    const uint64_t def_nan = (emax << wm) | qnan_bit;

    const uint64_t sa = (a >> (width - 1u)) & 1ull;
    const uint64_t sb = (b >> (width - 1u)) & 1ull;
    const uint64_t sign = sa ^ sb;
    uint64_t ea = (a >> wm) & emax;
    uint64_t eb = (b >> wm) & emax;
    uint64_t fa = a & frac_mask;
    uint64_t fb = b & frac_mask;

    const bool a_nan = (ea == emax && fa != 0u);
    const bool b_nan = (eb == emax && fb != 0u);
    if (a_nan || b_nan) {
        const bool a_snan = a_nan && ((fa & qnan_bit) == 0u);
        const bool b_snan = b_nan && ((fb & qnan_bit) == 0u);
        if (a_snan || b_snan) {
            if (fpsr) {
                *fpsr |= ISA_A64_FPSR_IOC;
            }
        }
        if (dn) {
            return def_nan;
        }
        if (a_snan) {
            return a | qnan_bit;
        }
        if (b_snan) {
            return b | qnan_bit;
        }
        return a_nan ? a : b;
    }

    // Flush input subnormals under FZ (raises IDC).
    if (fz && ea == 0u && fa != 0u) {
        fa = 0u;
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IDC;
        }
    }
    if (fz && eb == 0u && fb != 0u) {
        fb = 0u;
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IDC;
        }
    }

    const bool a_inf = (ea == emax);
    const bool b_inf = (eb == emax);
    const bool a_zero = (ea == 0u && fa == 0u);
    const bool b_zero = (eb == 0u && fb == 0u);

    if ((a_inf && b_zero) || (b_inf && a_zero)) {
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IOC;
        }
        return def_nan;
    }
    if (a_inf || b_inf) {
        return (sign << (width - 1u)) | (emax << wm);
    }
    if (a_zero || b_zero) {
        return sign << (width - 1u);
    }

    // Unpack significands to 1.frac with explicit leading 1 at bit wm.
    int32_t exp_a = (ea == 0u) ? (1 - bias) : ((int32_t)ea - bias);
    int32_t exp_b = (eb == 0u) ? (1 - bias) : ((int32_t)eb - bias);
    uint64_t sig_a = (ea == 0u) ? fa : ((1ull << wm) | fa);
    uint64_t sig_b = (eb == 0u) ? fb : ((1ull << wm) | fb);

    while ((sig_a & (1ull << wm)) == 0u) {
        sig_a <<= 1;
        --exp_a;
    }
    while ((sig_b & (1ull << wm)) == 0u) {
        sig_b <<= 1;
        --exp_b;
    }

    // Exact product: sig_a * sig_b in [2^(2*wm), 2^(2*wm+2) - 1].
    uint64_t p_hi = 0u, p_lo = 0u;
    MulU64To128(sig_a, sig_b, &p_hi, &p_lo);
    int32_t exp = exp_a + exp_b;

    // Check if bit (2*wm + 1) is set -> product in [2, 4), shift by 1 and increment exp.
    const unsigned top_bit = 2u * wm + 1u;
    const bool carry =
        (top_bit >= 64u) ? (((p_hi >> (top_bit - 64u)) & 1ull) != 0u)
                         : (((p_lo >> top_bit) & 1ull) != 0u);
    unsigned shift = wm + (carry ? 1u : 0u);
    if (carry) {
        ++exp;
    }

    // Before-rounding tininess check (Armv8 FPProcessException(FPExc_Underflow)):
    // Exact magnitude is strictly less than min_normal = 2^(1 - bias) iff exp < 1 - bias.
    // Under FZ, ANY tiny result before rounding flushes to signed zero and sets UFC (not IXC).
    if (exp < 1 - bias) {
        if (fz) {
            if (fpsr) {
                *fpsr |= ISA_A64_FPSR_UFC;
            }
            return sign << (width - 1u);
        }
        // Subnormal path (FZ=0): shift right to exponent (1 - bias).
        const unsigned sub_shift = (unsigned)((1 - bias) - exp);
        const uint64_t shifted =
            (shift + sub_shift >= 2u)
                ? Shr128Sticky(p_hi, p_lo, shift + sub_shift - 2u, true)
                : (p_lo << (2u - (shift + sub_shift)));
        // shifted has [main_sig | round_bit (bit 1) | sticky_bit (bit 0)]
        uint64_t main_sig = shifted >> 2;
        const bool round_bit = ((shifted >> 1) & 1ull) != 0u;
        const bool sticky_bit = (shifted & 1ull) != 0u;
        if (round_bit || sticky_bit) {
            if (fpsr) {
                *fpsr |= ISA_A64_FPSR_UFC | ISA_A64_FPSR_IXC;
            }
        }
        if (round_bit && (sticky_bit || ((main_sig & 1ull) != 0u))) {
            ++main_sig;
        }
        if (main_sig >= (1ull << wm)) {
            return (sign << (width - 1u)) | (1ull << wm);
        }
        return (sign << (width - 1u)) | main_sig;
    }

    // Normal result: extract [main_sig | round_bit | sticky_bit] (round-to-nearest-even).
    const uint64_t shifted =
        (shift >= 2u) ? Shr128Sticky(p_hi, p_lo, shift - 2u, true) : (p_lo << (2u - shift));
    uint64_t main_sig = shifted >> 2;
    const bool round_bit = ((shifted >> 1) & 1ull) != 0u;
    const bool sticky_bit = (shifted & 1ull) != 0u;
    if (round_bit || sticky_bit) {
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IXC;
        }
    }
    if (round_bit && (sticky_bit || ((main_sig & 1ull) != 0u))) {
        ++main_sig;
        if (main_sig >= (2ull << wm)) {
            main_sig >>= 1;
            ++exp;
        }
    }

    if (exp > bias) {
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_OFC | ISA_A64_FPSR_IXC;
        }
        return (sign << (width - 1u)) | (emax << wm);
    }

    const uint64_t biased = (uint64_t)(exp + bias);
    return (sign << (width - 1u)) | (biased << wm) | (main_sig & frac_mask);
}

uint16_t IsaRefA64FzMul16(uint16_t a, uint16_t b, uint32_t fpcr, uint32_t *fpsr) {
    const bool fz16 = (fpcr & ISA_A64_FPCR_FZ16) != 0u;
    const bool dn = (fpcr & ISA_A64_FPCR_DN) != 0u;
    return (uint16_t)A64FzMulGeneric(a, b, 5u, 10u, fz16, dn, fpsr);
}

uint32_t IsaRefA64FzMul32(uint32_t a, uint32_t b, uint32_t fpcr, uint32_t *fpsr) {
    const bool fz = (fpcr & ISA_A64_FPCR_FZ) != 0u;
    const bool dn = (fpcr & ISA_A64_FPCR_DN) != 0u;
    return (uint32_t)A64FzMulGeneric(a, b, 8u, 23u, fz, dn, fpsr);
}

uint64_t IsaRefA64FzMul64(uint64_t a, uint64_t b, uint32_t fpcr, uint32_t *fpsr) {
    const bool fz = (fpcr & ISA_A64_FPCR_FZ) != 0u;
    const bool dn = (fpcr & ISA_A64_FPCR_DN) != 0u;
    return A64FzMulGeneric(a, b, 11u, 52u, fz, dn, fpsr);
}

// ---- AArch64 FCMP / FCMPE ----

static uint32_t A64FcmpGeneric(uint64_t a, uint64_t b, unsigned we, unsigned wm, uint32_t fpcr,
                               bool signal_all_nans, uint32_t *fpsr) {
    const unsigned width = 1u + we + wm;
    const uint64_t emax = (1ull << we) - 1ull;
    const uint64_t frac_mask = (1ull << wm) - 1ull;
    const uint64_t qnan_bit = 1ull << (wm - 1u);
    const bool fz = (fpcr & ISA_A64_FPCR_FZ) != 0u;

    uint64_t ea = (a >> wm) & emax;
    uint64_t eb = (b >> wm) & emax;
    uint64_t fa = a & frac_mask;
    uint64_t fb = b & frac_mask;

    const bool a_nan = (ea == emax && fa != 0u);
    const bool b_nan = (eb == emax && fb != 0u);
    if (a_nan || b_nan) {
        const bool a_snan = a_nan && ((fa & qnan_bit) == 0u);
        const bool b_snan = b_nan && ((fb & qnan_bit) == 0u);
        if (signal_all_nans || a_snan || b_snan) {
            if (fpsr) {
                *fpsr |= ISA_A64_FPSR_IOC;
            }
        }
        return 0x3u; // N=0, Z=0, C=1, V=1
    }

    if (fz && ea == 0u && fa != 0u) {
        fa = 0u;
        a &= (1ull << (width - 1u));
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IDC;
        }
    }
    if (fz && eb == 0u && fb != 0u) {
        fb = 0u;
        b &= (1ull << (width - 1u));
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IDC;
        }
    }

    const uint64_t abs_mask = (1ull << (width - 1u)) - 1ull;
    if ((a & abs_mask) == 0u && (b & abs_mask) == 0u) {
        return 0x6u; // +0 == -0: N=0, Z=1, C=1, V=0
    }
    if (a == b) {
        return 0x6u;
    }

    const bool sa = ((a >> (width - 1u)) & 1ull) != 0u;
    const bool sb = ((b >> (width - 1u)) & 1ull) != 0u;
    bool less = false;
    if (sa != sb) {
        less = sa; // negative < positive
    } else if (!sa) {
        less = (a < b);
    } else {
        less = (a > b); // both negative: larger magnitude is smaller
    }
    return less ? 0x8u : 0x2u; // LT=1000, GT=0010
}

uint32_t IsaRefA64Fcmp32(uint32_t a, uint32_t b, uint32_t fpcr, bool signal_all_nans,
                         uint32_t *fpsr) {
    return A64FcmpGeneric(a, b, 8u, 23u, fpcr, signal_all_nans, fpsr);
}

uint32_t IsaRefA64Fcmp64(uint64_t a, uint64_t b, uint32_t fpcr, bool signal_all_nans,
                         uint32_t *fpsr) {
    return A64FcmpGeneric(a, b, 11u, 52u, fpcr, signal_all_nans, fpsr);
}

// ---- AArch64 FRINTX / FRINTI (binary64, integer-only) ----

uint64_t IsaRefA64Frint64(uint64_t bits, uint32_t fpcr, bool exact, uint32_t *fpsr) {
    const uint64_t sign = bits & (1ull << 63);
    const uint64_t exp_bits = (bits >> 52) & 0x7FFull;
    const uint64_t frac = bits & 0x000FFFFFFFFFFFFFull;
    const uint32_t rmode = (fpcr & ISA_A64_FPCR_RMODE_MASK) >> ISA_A64_FPCR_RMODE_SHIFT;
    const bool fz = (fpcr & ISA_A64_FPCR_FZ) != 0u;
    const bool dn = (fpcr & ISA_A64_FPCR_DN) != 0u;

    if (exp_bits == 0x7FFull) {
        if (frac == 0u) {
            return bits; // +/-Inf is exact
        }
        if ((frac & (1ull << 51)) == 0u && fpsr) {
            *fpsr |= ISA_A64_FPSR_IOC;
        }
        return dn ? 0x7FF8000000000000ull : (bits | (1ull << 51));
    }

    if (exp_bits == 0u) {
        if (frac == 0u) {
            return bits; // +/-0 is exact
        }
        if (fz) {
            // Under FZ, input subnormal is flushed to zero before rounding -> integral, IDC only.
            if (fpsr) {
                *fpsr |= ISA_A64_FPSR_IDC;
            }
            return sign;
        }
    }

    const int32_t exp = (int32_t)exp_bits - 1023;
    if (exp >= 52) {
        return bits; // Already an integer
    }

    if (exp < 0) {
        // 0 < |x| < 1
        if (exact && fpsr) {
            *fpsr |= ISA_A64_FPSR_IXC;
        }
        bool round_up = false;
        if (rmode == 0u) { // RN: ties to even (0.5 -> 0)
            round_up = (exp == -1 && frac != 0u);
        } else if (rmode == 1u) { // RP (+Inf)
            round_up = (sign == 0u);
        } else if (rmode == 2u) { // RM (-Inf)
            round_up = (sign != 0u);
        } else { // RZ (toward zero)
            round_up = false;
        }
        return round_up ? (sign | 0x3FF0000000000000ull) : sign;
    }

    const unsigned frac_bits = (unsigned)(52 - exp);
    const uint64_t frac_mask = (1ull << frac_bits) - 1ull;
    const uint64_t rem = frac & frac_mask;
    if (rem == 0u) {
        return bits; // Already an exact integer
    }

    if (exact && fpsr) {
        *fpsr |= ISA_A64_FPSR_IXC;
    }

    const uint64_t half = 1ull << (frac_bits - 1u);
    const uint64_t lsb = 1ull << frac_bits;
    bool round_up = false;
    if (rmode == 0u) { // RN
        round_up = (rem > half) || (rem == half && ((bits & lsb) != 0u));
    } else if (rmode == 1u) { // RP
        round_up = (sign == 0u);
    } else if (rmode == 2u) { // RM
        round_up = (sign != 0u);
    } else { // RZ
        round_up = false;
    }

    uint64_t out = bits & ~frac_mask;
    if (round_up) {
        out += lsb;
    }
    return out;
}

// ---- AArch64 FCVTZS / FCVTZU fixed-point (fbits=64, binary64 -> 64-bit int) ----

uint64_t IsaRefA64FcvtzFixed64(uint64_t bits, bool is_unsigned, uint32_t *fpsr) {
    const bool neg = (bits >> 63) != 0u;
    const uint64_t exp_bits = (bits >> 52) & 0x7FFull;
    const uint64_t frac = bits & 0x000FFFFFFFFFFFFFull;

    if (exp_bits == 0x7FFull) {
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IOC;
        }
        if (frac != 0u) {
            return 0ull; // NaN -> 0 with IOC
        }
        if (is_unsigned) {
            return neg ? 0ull : UINT64_MAX;
        }
        return neg ? (1ull << 63) : 0x7FFFFFFFFFFFFFFFull;
    }

    if (exp_bits == 0u && frac == 0u) {
        return 0ull; // +/-0 exact
    }

    // Scaled value = (-1)^neg * sig * 2^(exp - 52 + 64) = (-1)^neg * sig * 2^(exp + 12).
    // For subnormals: value = (-1)^neg * frac * 2^(-1074 + 64) = (-1)^neg * frac * 2^-1010 -> |v| < 1.
    if (exp_bits == 0u) {
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IXC;
        }
        return 0ull;
    }

    const int32_t exp = (int32_t)exp_bits - 1023;
    const int32_t scaled_exp = exp + 64;
    if (scaled_exp < 0) {
        // 0 < |v * 2^64| < 1 -> truncates to 0 with IXC (even if negative for unsigned: Arm ARM
        // FPToFixed rounds toward zero first, then checks saturation; -0.5 truncates to 0!).
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IXC;
        }
        return 0ull;
    }

    const uint64_t sig = (1ull << 52) | frac;

    if (is_unsigned) {
        if (neg) {
            // |v * 2^64| >= 1 and negative -> strictly < 0 after truncation -> saturates to 0 + IOC
            if (fpsr) {
                *fpsr |= ISA_A64_FPSR_IOC;
            }
            return 0ull;
        }
        if (scaled_exp >= 64) {
            if (fpsr) {
                *fpsr |= ISA_A64_FPSR_IOC;
            }
            return UINT64_MAX;
        }
        if (scaled_exp >= 52) {
            return sig << (unsigned)(scaled_exp - 52);
        }
        const unsigned shift = (unsigned)(52 - scaled_exp);
        if ((sig & ((1ull << shift) - 1ull)) != 0u && fpsr) {
            *fpsr |= ISA_A64_FPSR_IXC;
        }
        return sig >> shift;
    }

    // Signed 64-bit
    if (!neg) {
        if (scaled_exp >= 63) {
            if (fpsr) {
                *fpsr |= ISA_A64_FPSR_IOC;
            }
            return 0x7FFFFFFFFFFFFFFFull;
        }
        if (scaled_exp >= 52) {
            return sig << (unsigned)(scaled_exp - 52);
        }
        const unsigned shift = (unsigned)(52 - scaled_exp);
        if ((sig & ((1ull << shift) - 1ull)) != 0u && fpsr) {
            *fpsr |= ISA_A64_FPSR_IXC;
        }
        return sig >> shift;
    }

    // Negative signed 64-bit: exact -2^63 (scaled_exp == 63 and frac == 0) fits!
    if (scaled_exp > 63 || (scaled_exp == 63 && frac != 0u)) {
        if (fpsr) {
            *fpsr |= ISA_A64_FPSR_IOC;
        }
        return 1ull << 63;
    }
    if (scaled_exp == 63) {
        return 1ull << 63; // exact -2^63, no IOC, no IXC
    }
    uint64_t mag = 0u;
    if (scaled_exp >= 52) {
        mag = sig << (unsigned)(scaled_exp - 52);
    } else {
        const unsigned shift = (unsigned)(52 - scaled_exp);
        if ((sig & ((1ull << shift) - 1ull)) != 0u && fpsr) {
            *fpsr |= ISA_A64_FPSR_IXC;
        }
        mag = sig >> shift;
    }
    return 0ull - mag;
}

// ---- AArch64 LSE Atomics ----

static uint64_t MaskBits(unsigned bits) {
    return (bits >= 64u) ? UINT64_MAX : ((1ull << bits) - 1ull);
}

static int64_t SignExtend(uint64_t val, unsigned bits) {
    const uint64_t m = MaskBits(bits);
    val &= m;
    if (bits < 64u && (val & (1ull << (bits - 1u))) != 0u) {
        val |= ~m;
    }
    return (int64_t)val;
}

uint64_t IsaRefA64LseRmw(IsaA64LseOp op, unsigned bits, uint64_t mem_val, uint64_t operand,
                         uint64_t *new_val) {
    const uint64_t mask = MaskBits(bits);
    const uint64_t old = mem_val & mask;
    const uint64_t src = operand & mask;
    uint64_t res = old;

    switch (op) {
    case ISA_A64_LSE_ADD:
        res = (old + src) & mask;
        break;
    case ISA_A64_LSE_CLR:
        res = (old & ~src) & mask;
        break;
    case ISA_A64_LSE_EOR:
        res = (old ^ src) & mask;
        break;
    case ISA_A64_LSE_SET:
        res = (old | src) & mask;
        break;
    case ISA_A64_LSE_SMAX: {
        const int64_t sa = SignExtend(old, bits);
        const int64_t sb = SignExtend(src, bits);
        res = (sa > sb) ? old : src;
        break;
    }
    case ISA_A64_LSE_SMIN: {
        const int64_t sa = SignExtend(old, bits);
        const int64_t sb = SignExtend(src, bits);
        res = (sa < sb) ? old : src;
        break;
    }
    case ISA_A64_LSE_UMAX:
        res = (old > src) ? old : src;
        break;
    case ISA_A64_LSE_UMIN:
        res = (old < src) ? old : src;
        break;
    case ISA_A64_LSE_SWP:
        res = src;
        break;
    }

    if (new_val) {
        *new_val = res;
    }
    return old;
}

uint64_t IsaRefA64LseCas(unsigned bits, uint64_t mem_val, uint64_t expected, uint64_t desired,
                         uint64_t *new_val) {
    const uint64_t mask = MaskBits(bits);
    const uint64_t old = mem_val & mask;
    const uint64_t exp = expected & mask;
    const uint64_t des = desired & mask;
    if (new_val) {
        *new_val = (old == exp) ? des : old;
    }
    return old;
}

void IsaRefA64LseCasp(unsigned lane_bits, uint64_t mem_lo, uint64_t mem_hi, uint64_t exp_lo,
                      uint64_t exp_hi, uint64_t des_lo, uint64_t des_hi, uint64_t *old_lo,
                      uint64_t *old_hi, uint64_t *new_lo, uint64_t *new_hi) {
    const uint64_t mask = MaskBits(lane_bits);
    const uint64_t o_lo = mem_lo & mask;
    const uint64_t o_hi = mem_hi & mask;
    const bool eq = (o_lo == (exp_lo & mask)) && (o_hi == (exp_hi & mask));
    if (old_lo) {
        *old_lo = o_lo;
    }
    if (old_hi) {
        *old_hi = o_hi;
    }
    if (new_lo) {
        *new_lo = eq ? (des_lo & mask) : o_lo;
    }
    if (new_hi) {
        *new_hi = eq ? (des_hi & mask) : o_hi;
    }
}

bool IsaRefJudgeAtomicPair(uint64_t final_lo, uint64_t final_hi, uint64_t expected_updates,
                           uint32_t torn_count, char *out, size_t out_size) {
    if (torn_count != 0u) {
        snprintf(out, out_size, "observed %u torn 128-bit pair reads (hi != ~lo)", (unsigned)torn_count);
        return false;
    }
    if (final_hi != ~final_lo) {
        snprintf(out, out_size, "final 128-bit pair torn: lo=0x%016llx hi=0x%016llx",
                 (unsigned long long)final_lo, (unsigned long long)final_hi);
        return false;
    }
    if (final_lo != expected_updates) {
        snprintf(out, out_size, "lost updates: final lo=%llu, expected %llu",
                 (unsigned long long)final_lo, (unsigned long long)expected_updates);
        return false;
    }
    snprintf(out, out_size, "pair intact across %llu updates (hi == ~lo, 0 torn)",
             (unsigned long long)final_lo);
    return true;
}

// ---- x86-64: SSE MIN/MAX, COMISD/UCOMISD, CVTTSD2SI ----

static uint64_t X86MinMaxGeneric(uint64_t a, uint64_t b, unsigned we, unsigned wm, bool is_max,
                                 uint32_t mxcsr, uint32_t *mxcsr_flags) {
    const unsigned width = 1u + we + wm;
    const uint64_t emax = (1ull << we) - 1ull;
    const uint64_t frac_mask = (1ull << wm) - 1ull;
    const bool daz = (mxcsr & ISA_X86_MXCSR_DAZ) != 0u;

    uint64_t ea = (a >> wm) & emax;
    uint64_t eb = (b >> wm) & emax;
    uint64_t fa = a & frac_mask;
    uint64_t fb = b & frac_mask;

    const bool a_nan = (ea == emax && fa != 0u);
    const bool b_nan = (eb == emax && fb != 0u);
    if (a_nan || b_nan) {
        if (mxcsr_flags) {
            *mxcsr_flags |= ISA_X86_MXCSR_IE;
        }
        return b; // x86 always returns second operand b on NaN
    }

    if (daz && ea == 0u && fa != 0u) {
        a &= (1ull << (width - 1u));
        fa = 0u;
    }
    if (daz && eb == 0u && fb != 0u) {
        b &= (1ull << (width - 1u));
        fb = 0u;
    }
    if (!daz && ((ea == 0u && fa != 0u) || (eb == 0u && fb != 0u))) {
        if (mxcsr_flags) {
            *mxcsr_flags |= ISA_X86_MXCSR_DE;
        }
    }

    const uint64_t abs_mask = (1ull << (width - 1u)) - 1ull;
    if ((a & abs_mask) == 0u && (b & abs_mask) == 0u) {
        return b; // x86 returns second operand b when both are zeros (+0 / -0)
    }

    const bool sa = ((a >> (width - 1u)) & 1ull) != 0u;
    const bool sb = ((b >> (width - 1u)) & 1ull) != 0u;
    bool a_less = false;
    if (sa != sb) {
        a_less = sa;
    } else if (!sa) {
        a_less = (a < b);
    } else {
        a_less = (a > b);
    }
    if (is_max) {
        return a_less ? b : a;
    }
    return a_less ? a : b;
}

uint32_t IsaRefX86MinMax32(uint32_t a, uint32_t b, bool is_max, uint32_t mxcsr,
                           uint32_t *mxcsr_flags) {
    return (uint32_t)X86MinMaxGeneric(a, b, 8u, 23u, is_max, mxcsr, mxcsr_flags);
}

uint64_t IsaRefX86MinMax64(uint64_t a, uint64_t b, bool is_max, uint32_t mxcsr,
                           uint32_t *mxcsr_flags) {
    return X86MinMaxGeneric(a, b, 11u, 52u, is_max, mxcsr, mxcsr_flags);
}

uint32_t IsaRefX86Comisd(uint64_t a, uint64_t b, bool ordered, uint32_t mxcsr,
                         uint32_t *mxcsr_flags) {
    const bool daz = (mxcsr & ISA_X86_MXCSR_DAZ) != 0u;
    uint64_t ea = (a >> 52) & 0x7FFull;
    uint64_t eb = (b >> 52) & 0x7FFull;
    uint64_t fa = a & 0x000FFFFFFFFFFFFFull;
    uint64_t fb = b & 0x000FFFFFFFFFFFFFull;

    const bool a_nan = (ea == 0x7FFull && fa != 0u);
    const bool b_nan = (eb == 0x7FFull && fb != 0u);
    if (a_nan || b_nan) {
        const bool a_snan = a_nan && ((fa & (1ull << 51)) == 0u);
        const bool b_snan = b_nan && ((fb & (1ull << 51)) == 0u);
        if (ordered || a_snan || b_snan) {
            if (mxcsr_flags) {
                *mxcsr_flags |= ISA_X86_MXCSR_IE;
            }
        }
        return 7u; // ZF=1, PF=1, CF=1
    }

    if (daz && ea == 0u && fa != 0u) {
        a &= (1ull << 63);
        fa = 0u;
    }
    if (daz && eb == 0u && fb != 0u) {
        b &= (1ull << 63);
        fb = 0u;
    }
    if (!daz && ((ea == 0u && fa != 0u) || (eb == 0u && fb != 0u))) {
        if (mxcsr_flags) {
            *mxcsr_flags |= ISA_X86_MXCSR_DE;
        }
    }

    const uint64_t abs_mask = (1ull << 63) - 1ull;
    if (((a & abs_mask) == 0u && (b & abs_mask) == 0u) || a == b) {
        return 4u; // ZF=1, PF=0, CF=0
    }
    const bool sa = (a >> 63) != 0u;
    const bool sb = (b >> 63) != 0u;
    bool a_less = false;
    if (sa != sb) {
        a_less = sa;
    } else if (!sa) {
        a_less = (a < b);
    } else {
        a_less = (a > b);
    }
    return a_less ? 1u : 0u; // LT: CF=1; GT: 0
}

uint64_t IsaRefX86Cvttsd2si(uint64_t bits, bool is_64, uint32_t *mxcsr_flags) {
    const uint64_t indef = is_64 ? (1ull << 63) : 0x80000000ull;
    const unsigned max_pos_exp = is_64 ? 62u : 30u;
    const unsigned min_neg_exp = is_64 ? 63u : 31u;

    const bool neg = (bits >> 63) != 0u;
    const uint64_t exp_bits = (bits >> 52) & 0x7FFull;
    const uint64_t frac = bits & 0x000FFFFFFFFFFFFFull;

    if (exp_bits == 0x7FFull) {
        if (mxcsr_flags) {
            *mxcsr_flags |= ISA_X86_MXCSR_IE;
        }
        return indef;
    }
    if (exp_bits == 0u && frac == 0u) {
        return 0ull;
    }

    const int32_t exp = (int32_t)exp_bits - 1023;
    if (exp < 0) {
        if (mxcsr_flags) {
            *mxcsr_flags |= ISA_X86_MXCSR_PE;
        }
        return 0ull;
    }

    if (!neg) {
        if ((unsigned)exp > max_pos_exp) {
            if (mxcsr_flags) {
                *mxcsr_flags |= ISA_X86_MXCSR_IE;
            }
            return indef;
        }
    } else {
        if ((unsigned)exp > min_neg_exp || ((unsigned)exp == min_neg_exp && frac != 0u)) {
            if (mxcsr_flags) {
                *mxcsr_flags |= ISA_X86_MXCSR_IE;
            }
            return indef;
        }
        if ((unsigned)exp == min_neg_exp) {
            return indef; // exact INT32_MIN / INT64_MIN, no IE, no PE
        }
    }

    const uint64_t sig = (1ull << 52) | frac;
    uint64_t mag = 0u;
    if (exp >= 52) {
        mag = sig << (unsigned)(exp - 52);
    } else {
        const unsigned shift = (unsigned)(52 - exp);
        if ((sig & ((1ull << shift) - 1ull)) != 0u && mxcsr_flags) {
            *mxcsr_flags |= ISA_X86_MXCSR_PE;
        }
        mag = sig >> shift;
    }
    const uint64_t res = neg ? (0ull - mag) : mag;
    return is_64 ? res : (res & 0xFFFFFFFFull);
}

// ---- ARM32: ARMv6 DSP saturating arithmetic & sticky Q ----

static int64_t A32ShiftOperand(uint32_t rn, unsigned shift, bool asr) {
    if (shift == 0u) {
        return (int64_t)(int32_t)rn;
    }
    if (!asr) {
        // LSL #shift (1..31) on signed 32-bit value widened to 64-bit before saturation.
        return (int64_t)(int32_t)rn * (int64_t)(1ull << shift);
    }
    if (shift >= 32u) {
        return ((rn & 0x80000000u) != 0u) ? -1 : 0;
    }
    // Portable arithmetic right shift
    const uint32_t u = rn >> shift;
    if ((rn & 0x80000000u) != 0u) {
        return (int64_t)(int32_t)(u | (~0u << (32u - shift)));
    }
    return (int64_t)(int32_t)u;
}

uint32_t IsaRefA32Ssat(uint32_t rn, unsigned sat_bits, unsigned shift, bool asr, bool *q_flag) {
    const int64_t v = A32ShiftOperand(rn, shift, asr);
    const int64_t max_v = (int64_t)((1ull << (sat_bits - 1u)) - 1ull);
    const int64_t min_v = -max_v - 1;
    if (v > max_v) {
        if (q_flag) {
            *q_flag = true;
        }
        return (uint32_t)(int32_t)max_v;
    }
    if (v < min_v) {
        if (q_flag) {
            *q_flag = true;
        }
        return (uint32_t)(int32_t)min_v;
    }
    return (uint32_t)(int32_t)v;
}

uint32_t IsaRefA32Usat(uint32_t rn, unsigned sat_bits, unsigned shift, bool asr, bool *q_flag) {
    const int64_t v = A32ShiftOperand(rn, shift, asr);
    const int64_t max_v = (sat_bits >= 32u) ? (int64_t)0xFFFFFFFFull
                                            : (int64_t)((1ull << sat_bits) - 1ull);
    if (v > max_v) {
        if (q_flag) {
            *q_flag = true;
        }
        return (uint32_t)max_v;
    }
    if (v < 0) {
        if (q_flag) {
            *q_flag = true;
        }
        return 0u;
    }
    return (uint32_t)v;
}

uint32_t IsaRefA32Ssat16(uint32_t rn, unsigned sat_bits, bool *q_flag) {
    const int32_t lo = (int16_t)(rn & 0xFFFFu);
    const int32_t hi = (int16_t)((rn >> 16) & 0xFFFFu);
    const int32_t max_v = (int32_t)((1u << (sat_bits - 1u)) - 1u);
    const int32_t min_v = -max_v - 1;
    int32_t rlo = lo, rhi = hi;
    if (rlo > max_v) {
        rlo = max_v;
        if (q_flag) {
            *q_flag = true;
        }
    } else if (rlo < min_v) {
        rlo = min_v;
        if (q_flag) {
            *q_flag = true;
        }
    }
    if (rhi > max_v) {
        rhi = max_v;
        if (q_flag) {
            *q_flag = true;
        }
    } else if (rhi < min_v) {
        rhi = min_v;
        if (q_flag) {
            *q_flag = true;
        }
    }
    return ((uint32_t)(uint16_t)rhi << 16) | (uint16_t)rlo;
}

uint32_t IsaRefA32Usat16(uint32_t rn, unsigned sat_bits, bool *q_flag) {
    const int32_t lo = (int16_t)(rn & 0xFFFFu);
    const int32_t hi = (int16_t)((rn >> 16) & 0xFFFFu);
    const int32_t max_v = (int32_t)((1u << sat_bits) - 1u);
    int32_t rlo = lo, rhi = hi;
    if (rlo > max_v) {
        rlo = max_v;
        if (q_flag) {
            *q_flag = true;
        }
    } else if (rlo < 0) {
        rlo = 0;
        if (q_flag) {
            *q_flag = true;
        }
    }
    if (rhi > max_v) {
        rhi = max_v;
        if (q_flag) {
            *q_flag = true;
        }
    } else if (rhi < 0) {
        rhi = 0;
        if (q_flag) {
            *q_flag = true;
        }
    }
    return ((uint32_t)(uint16_t)rhi << 16) | (uint16_t)rlo;
}

static int32_t A32Sat32(int64_t v, bool *q_flag) {
    if (v > INT32_MAX) {
        if (q_flag) {
            *q_flag = true;
        }
        return INT32_MAX;
    }
    if (v < INT32_MIN) {
        if (q_flag) {
            *q_flag = true;
        }
        return INT32_MIN;
    }
    return (int32_t)v;
}

uint32_t IsaRefA32Qdadd(uint32_t rm, uint32_t rn, bool *q_flag) {
    const int32_t doubled = A32Sat32((int64_t)(int32_t)rn * 2, q_flag);
    return (uint32_t)A32Sat32((int64_t)(int32_t)rm + (int64_t)doubled, q_flag);
}

uint32_t IsaRefA32Qdsub(uint32_t rm, uint32_t rn, bool *q_flag) {
    const int32_t doubled = A32Sat32((int64_t)(int32_t)rn * 2, q_flag);
    return (uint32_t)A32Sat32((int64_t)(int32_t)rm - (int64_t)doubled, q_flag);
}

uint32_t IsaRefA32Usada8(uint32_t rn, uint32_t rm, uint32_t acc) {
    uint32_t sum = acc;
    for (unsigned i = 0u; i < 4u; ++i) {
        const uint32_t a = (rn >> (i * 8u)) & 0xFFu;
        const uint32_t b = (rm >> (i * 8u)) & 0xFFu;
        sum += (a >= b) ? (a - b) : (b - a);
    }
    return sum;
}

// ---- PowerPC fixed-point ----

uint64_t IsaRefPpcAddo64(uint64_t a, uint64_t b, bool *ov, bool *so) {
    const uint64_t r = a + b;
    const bool overflow = (((~(a ^ b)) & (a ^ r)) >> 63) != 0u;
    if (ov) {
        *ov = overflow;
    }
    if (overflow && so) {
        *so = true;
    }
    return r;
}

uint64_t IsaRefPpcNego64(uint64_t a, bool *ov, bool *so) {
    const bool overflow = (a == (1ull << 63));
    if (ov) {
        *ov = overflow;
    }
    if (overflow && so) {
        *so = true;
    }
    return 0ull - a;
}

uint64_t IsaRefPpcAddc64(uint64_t a, uint64_t b, bool *ca) {
    const uint64_t r = a + b;
    if (ca) {
        *ca = (r < a);
    }
    return r;
}

uint64_t IsaRefPpcAdde64(uint64_t a, uint64_t b, bool *ca) {
    const uint64_t cin = (ca && *ca) ? 1ull : 0ull;
    const uint64_t t = a + b;
    const uint64_t r = t + cin;
    if (ca) {
        *ca = (t < a) || (r < t);
    }
    return r;
}

uint64_t IsaRefPpcSubfc64(uint64_t a, uint64_t b, bool *ca) {
    // subfc RT, RA, RB: RT = ~RA + RB + 1; CA = carry out
    const uint64_t na = ~a;
    const uint64_t t = na + b;
    const uint64_t r = t + 1ull;
    if (ca) {
        *ca = (t < na) || (r < t);
    }
    return r;
}

uint64_t IsaRefPpcSubfe64(uint64_t a, uint64_t b, bool *ca) {
    const uint64_t cin = (ca && *ca) ? 1ull : 0ull;
    const uint64_t na = ~a;
    const uint64_t t = na + b;
    const uint64_t r = t + cin;
    if (ca) {
        *ca = (t < na) || (r < t);
    }
    return r;
}

uint32_t IsaRefPpcRlwinm(uint32_t rs, unsigned sh, unsigned mb, unsigned me) {
    sh &= 31u;
    const uint32_t rot = (sh == 0u) ? rs : ((rs << sh) | (rs >> (32u - sh)));
    // PowerPC bit 0 is MSB (bit 31 in little-endian numbering).
    const uint32_t m_start = (mb == 0u) ? 0xFFFFFFFFu : (0xFFFFFFFFu >> mb);
    const uint32_t m_end = (me == 31u) ? 0xFFFFFFFFu : ~(0xFFFFFFFFu >> (me + 1u));
    const uint32_t mask = (mb <= me) ? (m_start & m_end) : (m_start | m_end);
    return rot & mask;
}

uint32_t IsaRefPpcSraw(uint32_t rs, unsigned sh, bool *ca) {
    const bool neg = (rs & 0x80000000u) != 0u;
    if (sh == 0u) {
        if (ca) {
            *ca = false;
        }
        return rs;
    }
    if (sh >= 32u) {
        if (ca) {
            *ca = neg;
        }
        return neg ? 0xFFFFFFFFu : 0u;
    }
    const uint32_t lost = rs & ((1u << sh) - 1u);
    if (ca) {
        *ca = neg && (lost != 0u);
    }
    const uint32_t u = rs >> sh;
    return neg ? (u | (~0u << (32u - sh))) : u;
}

uint64_t IsaRefPpcSrad(uint64_t rs, unsigned sh, bool *ca) {
    const bool neg = (rs >> 63) != 0u;
    if (sh == 0u) {
        if (ca) {
            *ca = false;
        }
        return rs;
    }
    if (sh >= 64u) {
        if (ca) {
            *ca = neg;
        }
        return neg ? UINT64_MAX : 0ull;
    }
    const uint64_t lost = rs & ((1ull << sh) - 1ull);
    if (ca) {
        *ca = neg && (lost != 0u);
    }
    const uint64_t u = rs >> sh;
    return neg ? (u | (~0ull << (64u - sh))) : u;
}

uint32_t IsaRefPpcCntlzw(uint32_t v) {
    uint32_t n = 0u;
    while (n < 32u && ((v & (0x80000000u >> n)) == 0u)) {
        ++n;
    }
    return n;
}

uint64_t IsaRefPpcCntlzd(uint64_t v) {
    uint64_t n = 0u;
    while (n < 64u && ((v & ((1ull << 63) >> n)) == 0u)) {
        ++n;
    }
    return n;
}

// ---- MIPS / R5900 MMI 128-bit SIMD ----

IsaU128 IsaRefMipsPaddsw(IsaU128 a, IsaU128 b) {
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        const int64_t s = (int64_t)(int32_t)a.w[i] + (int64_t)(int32_t)b.w[i];
        if (s > INT32_MAX) {
            r.w[i] = (uint32_t)INT32_MAX;
        } else if (s < INT32_MIN) {
            r.w[i] = (uint32_t)INT32_MIN;
        } else {
            r.w[i] = (uint32_t)(int32_t)s;
        }
    }
    return r;
}

IsaU128 IsaRefMipsPsubsw(IsaU128 a, IsaU128 b) {
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        const int64_t s = (int64_t)(int32_t)a.w[i] - (int64_t)(int32_t)b.w[i];
        if (s > INT32_MAX) {
            r.w[i] = (uint32_t)INT32_MAX;
        } else if (s < INT32_MIN) {
            r.w[i] = (uint32_t)INT32_MIN;
        } else {
            r.w[i] = (uint32_t)(int32_t)s;
        }
    }
    return r;
}

IsaU128 IsaRefMipsPadduw(IsaU128 a, IsaU128 b) {
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        const uint64_t s = (uint64_t)a.w[i] + (uint64_t)b.w[i];
        r.w[i] = (s > 0xFFFFFFFFull) ? 0xFFFFFFFFu : (uint32_t)s;
    }
    return r;
}

IsaU128 IsaRefMipsPsubuw(IsaU128 a, IsaU128 b) {
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        r.w[i] = (a.w[i] >= b.w[i]) ? (a.w[i] - b.w[i]) : 0u;
    }
    return r;
}

IsaU128 IsaRefMipsPabsw(IsaU128 a) {
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        const int32_t v = (int32_t)a.w[i];
        if (v == INT32_MIN) {
            r.w[i] = (uint32_t)INT32_MAX;
        } else {
            r.w[i] = (uint32_t)(v < 0 ? -v : v);
        }
    }
    return r;
}

IsaU128 IsaRefMipsPabsh(IsaU128 a) {
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        uint32_t out = 0u;
        for (unsigned h = 0u; h < 2u; ++h) {
            const int16_t v = (int16_t)((a.w[i] >> (h * 16u)) & 0xFFFFu);
            const uint16_t av = (v == INT16_MIN) ? (uint16_t)INT16_MAX : (uint16_t)(v < 0 ? -v : v);
            out |= (uint32_t)av << (h * 16u);
        }
        r.w[i] = out;
    }
    return r;
}

IsaU128 IsaRefMipsPext5(IsaU128 a) {
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        const uint32_t p = a.w[i] & 0xFFFFu;
        const uint32_t r5 = (p & 0x1Fu) << 3;
        const uint32_t g5 = ((p >> 5) & 0x1Fu) << 11;
        const uint32_t b5 = ((p >> 10) & 0x1Fu) << 19;
        const uint32_t a1 = ((p >> 15) & 0x1u) << 31;
        r.w[i] = a1 | b5 | g5 | r5;
    }
    return r;
}

IsaU128 IsaRefMipsPpac5(IsaU128 a) {
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        const uint32_t p = a.w[i];
        const uint32_t r5 = (p >> 3) & 0x1Fu;
        const uint32_t g5 = ((p >> 11) & 0x1Fu) << 5;
        const uint32_t b5 = ((p >> 19) & 0x1Fu) << 10;
        const uint32_t a1 = ((p >> 31) & 0x1u) << 15;
        r.w[i] = a1 | b5 | g5 | r5;
    }
    return r;
}

IsaU128 IsaRefMipsQfsrv(IsaU128 rs, IsaU128 rt, unsigned sa_bytes) {
    uint8_t buf[32];
    for (unsigned i = 0u; i < 4u; ++i) {
        buf[i * 4u + 0u] = (uint8_t)(rt.w[i] & 0xFFu);
        buf[i * 4u + 1u] = (uint8_t)((rt.w[i] >> 8) & 0xFFu);
        buf[i * 4u + 2u] = (uint8_t)((rt.w[i] >> 16) & 0xFFu);
        buf[i * 4u + 3u] = (uint8_t)((rt.w[i] >> 24) & 0xFFu);
        buf[16u + i * 4u + 0u] = (uint8_t)(rs.w[i] & 0xFFu);
        buf[16u + i * 4u + 1u] = (uint8_t)((rs.w[i] >> 8) & 0xFFu);
        buf[16u + i * 4u + 2u] = (uint8_t)((rs.w[i] >> 16) & 0xFFu);
        buf[16u + i * 4u + 3u] = (uint8_t)((rs.w[i] >> 24) & 0xFFu);
    }
    const unsigned off = sa_bytes & 15u;
    IsaU128 r = { { 0u, 0u, 0u, 0u } };
    for (unsigned i = 0u; i < 4u; ++i) {
        r.w[i] = (uint32_t)buf[off + i * 4u + 0u] | ((uint32_t)buf[off + i * 4u + 1u] << 8) |
                 ((uint32_t)buf[off + i * 4u + 2u] << 16) |
                 ((uint32_t)buf[off + i * 4u + 3u] << 24);
    }
    return r;
}

uint32_t IsaRefMipsPlzcwWord(uint32_t word) {
    const uint32_t sign = word >> 31;
    uint32_t count = 0u;
    for (unsigned i = 1u; i < 32u; ++i) {
        if (((word >> (31u - i)) & 1u) == sign) {
            ++count;
        } else {
            break;
        }
    }
    return count;
}

// ---- SH-4 FPU: FSRRA special cases + FIPR ----

bool IsaRefSh4FsrraSpecial(uint32_t x, bool dn, uint32_t *out, uint32_t *cause) {
    const uint32_t sign = x >> 31;
    const uint32_t exp = (x >> 23) & 0xFFu;
    const uint32_t frac = x & 0x7FFFFFu;

    if (exp == 0xFFu) {
        if (frac != 0u) {
            // SH-4 canonical qNaN is 0x7FBFFFFF; quiet NaN (bit 22 set) raises V, signaling
            // NaN in SH-4 FSRRA lookup table produces 0x7FBFFFFF with cause 0 (or V for qNaN).
            if (out) {
                *out = 0x7FBFFFFFu;
            }
            if (cause) {
                *cause = ((frac & 0x400000u) != 0u) ? ISA_SH4_CAUSE_V : 0u;
            }
            return true;
        }
        if (sign != 0u) {
            if (out) {
                *out = 0x7FBFFFFFu;
            }
            if (cause) {
                *cause = ISA_SH4_CAUSE_V;
            }
            return true;
        }
        // +Inf -> +0
        if (out) {
            *out = 0u;
        }
        if (cause) {
            *cause = 0u;
        }
        return true;
    }

    if (exp == 0u && frac != 0u) {
        if (!dn) {
            // DN=0: FPU error (E=0x20), destination register unchanged.
            if (out) {
                *out = x;
            }
            if (cause) {
                *cause = ISA_SH4_CAUSE_E;
            }
            return true;
        }
        // DN=1: denormal flushed to +0 -> +Inf with DZ.
        if (out) {
            *out = 0x7F800000u;
        }
        if (cause) {
            *cause = ISA_SH4_CAUSE_Z;
        }
        return true;
    }

    if (exp == 0u && frac == 0u) {
        // +/-0 -> +/-Inf with DZ.
        if (out) {
            *out = (sign << 31) | 0x7F800000u;
        }
        if (cause) {
            *cause = ISA_SH4_CAUSE_Z;
        }
        return true;
    }

    if (sign != 0u) {
        // Negative finite -> canonical qNaN with V.
        if (out) {
            *out = 0x7FBFFFFFu;
        }
        if (cause) {
            *cause = ISA_SH4_CAUSE_V;
        }
        return true;
    }

    return false;
}

static float BitsToFloat(uint32_t u) {
    float f = 0.0f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

static uint32_t FloatToBits(float f) {
    uint32_t u = 0u;
    memcpy(&u, &f, sizeof(u));
    return u;
}

uint32_t IsaRefSh4Fipr(const uint32_t a[4], const uint32_t b[4], bool dn, uint32_t *cause) {
    double sum = 0.0;
    for (unsigned i = 0u; i < 4u; ++i) {
        uint32_t ua = a[i];
        uint32_t ub = b[i];
        const uint32_t ea = (ua >> 23) & 0xFFu;
        const uint32_t eb = (ub >> 23) & 0xFFu;
        const uint32_t fa = ua & 0x7FFFFFu;
        const uint32_t fb = ub & 0x7FFFFFu;
        if ((ea == 0xFFu && fa != 0u) || (eb == 0xFFu && fb != 0u)) {
            if (cause) {
                *cause = ISA_SH4_CAUSE_V;
            }
            return 0x7FBFFFFFu;
        }
        if (dn) {
            if (ea == 0u && fa != 0u) {
                ua &= 0x80000000u;
            }
            if (eb == 0u && fb != 0u) {
                ub &= 0x80000000u;
            }
        }
        const float fa_v = BitsToFloat(ua);
        const float fb_v = BitsToFloat(ub);
        const double prod = (double)fa_v * (double)fb_v;
        if (prod != prod) {
            if (cause) {
                *cause = ISA_SH4_CAUSE_V;
            }
            return 0x7FBFFFFFu;
        }
        sum += prod;
    }
    if (sum != sum) {
        if (cause) {
            *cause = ISA_SH4_CAUSE_V;
        }
        return 0x7FBFFFFFu;
    }
    const uint32_t res = FloatToBits((float)sum);
    const uint32_t eres = (res >> 23) & 0xFFu;
    if (cause) {
        *cause = (eres == 0xFFu) ? 0u : ISA_SH4_CAUSE_I;
    }
    return res;
}

// ---- Motorola 68000: ASL.{B,W,L} bit-by-bit CCR ----

uint32_t IsaRefM68kAsl(unsigned width, uint32_t value, unsigned count, unsigned x_in,
                       uint32_t *ccr_out) {
    const uint32_t mask = (width == 32u) ? 0xFFFFFFFFu : ((1u << width) - 1u);
    const unsigned msb_shift = width - 1u;
    uint32_t cur = value & mask;
    uint32_t prev_msb = (cur >> msb_shift) & 1u;
    uint32_t v = 0u;
    uint32_t c = 0u;

    for (unsigned i = 0u; i < count; ++i) {
        c = (cur >> msb_shift) & 1u;
        cur = (cur << 1) & mask;
        const uint32_t msb = (cur >> msb_shift) & 1u;
        if (msb != prev_msb) {
            v = 1u;
            prev_msb = msb;
        }
    }

    const uint32_t x_out = (count == 0u) ? (x_in & 1u) : c;
    const uint32_t n_out = (cur >> msb_shift) & 1u;
    const uint32_t z_out = (cur == 0u) ? 1u : 0u;
    const uint32_t v_out = (count == 0u) ? 0u : v;
    const uint32_t c_out = (count == 0u) ? 0u : c;

    if (ccr_out) {
        *ccr_out = (x_out << 4) | (n_out << 3) | (z_out << 2) | (v_out << 1) | c_out;
    }
    return cur;
}
