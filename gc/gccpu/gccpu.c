// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gccpu.h"

#include <ogc/irq.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "check.h"
#include "report.h"

static const char *const SUITE = "gccpu";

// Where the answers come from: the PowerPC Microprocessor Family: The Programming Environments for
// 32-Bit Microprocessors (PEM) for the integer cases, IBM's PowerPC 750CL RISC Microprocessor
// User's Manual (750CL) for the paired singles, whose extension the Gekko is the first of: section
// 2.1.2.11 (the GQRs), 2.3.4.3 (the quantized loads and stores) and chapter 12 (each instruction).

// A single's and a double's bits, as constants
#define S_0 0x00000000u
#define S_1 0x3f800000u
#define S_1_5 0x3fc00000u
#define S_2 0x40000000u
#define S_3 0x40400000u
#define S_5 0x40a00000u
#define S_7 0x40e00000u
#define S_9 0x41100000u
#define S_10 0x41200000u
#define S_100 0x42c80000u
#define S_INF 0x7f800000u
#define S_NAN 0x7fc00000u
#define S_NEG(x) ((x) | 0x80000000u)

// The pair the cases hand the processor and the one they read back, eight bytes apart from
// anything else so a quantized access never reaches a neighbour
typedef struct {
    alignas(8) uint32_t word[2];
} Pair;

// ---- the instructions, each between a load of its operands and a store of its result ----
//
// The FPRs are the compiler's ("f"), live only inside one statement; the GQRs a case sets are
// GQR2 for a load and GQR3 for a store, put back to nought after, as libogc leaves them all at
// boot. Interrupts stay off around each, so no handler sees a GQR of this suite's.

#define GQR_LOAD 914
#define GQR_STORE 915

static void SetGqr(uint32_t value, bool store) {
    if (store) {
        __asm__ volatile("mtspr 915,%0" : : "r"(value));
    } else {
        __asm__ volatile("mtspr 914,%0" : : "r"(value));
    }
}

/// psq_l through GQR2 (W 0, or W 1 for @p one), the pair stored back as two singles through GQR0
static void QuantLoad(uint32_t gqr, const void *from, bool one, Pair *out) {
    const uint32_t level = IRQ_Disable();
    SetGqr(gqr, false);
    double held;
    if (one) {
        __asm__ volatile("psq_l %0,0(%1),1,2\n\tpsq_st %0,0(%2),0,0"
                         : "=&f"(held)
                         : "b"(from), "b"(out->word)
                         : "memory");
    } else {
        __asm__ volatile("psq_l %0,0(%1),0,2\n\tpsq_st %0,0(%2),0,0"
                         : "=&f"(held)
                         : "b"(from), "b"(out->word)
                         : "memory");
    }
    SetGqr(0u, false);
    IRQ_Restore(level);
}

/// The pair loaded as two singles through GQR0, then psq_st through GQR3 (W 0, or W 1 for @p one)
static void QuantStore(uint32_t gqr, const Pair *in, bool one, void *to) {
    const uint32_t level = IRQ_Disable();
    SetGqr(gqr, true);
    double held;
    if (one) {
        __asm__ volatile("psq_l %0,0(%1),0,0\n\tpsq_st %0,0(%2),1,3"
                         : "=&f"(held)
                         : "b"(in->word), "b"(to)
                         : "memory");
    } else {
        __asm__ volatile("psq_l %0,0(%1),0,0\n\tpsq_st %0,0(%2),0,3"
                         : "=&f"(held)
                         : "b"(in->word), "b"(to)
                         : "memory");
    }
    SetGqr(0u, true);
    IRQ_Restore(level);
}

// frD from frB alone
#define PS_UNARY(name, insn)                                                                       \
    static void name(const Pair *b, Pair *d) {                                                     \
        double x;                                                                                  \
        double y;                                                                                  \
        __asm__ volatile("psq_l %1,0(%2),0,0\n\t" insn " %0,%1\n\tpsq_st %0,0(%3),0,0"             \
                         : "=&f"(x), "=&f"(y)                                                      \
                         : "b"(b->word), "b"(d->word)                                              \
                         : "memory");                                                              \
    }

// frD from frA and frB (frA and frC for the multiplies)
#define PS_BINARY(name, insn)                                                                      \
    static void name(const Pair *a, const Pair *b, Pair *d) {                                      \
        double x;                                                                                  \
        double y;                                                                                  \
        double z;                                                                                  \
        __asm__ volatile("psq_l %1,0(%3),0,0\n\tpsq_l %2,0(%4),0,0\n\t" insn                       \
                         " %0,%1,%2\n\tpsq_st %0,0(%5),0,0"                                        \
                         : "=&f"(x), "=&f"(y), "=&f"(z)                                            \
                         : "b"(a->word), "b"(b->word), "b"(d->word)                                \
                         : "memory");                                                              \
    }

// frD from frA, frC and frB, in that order
#define PS_TERNARY(name, insn)                                                                     \
    static void name(const Pair *a, const Pair *c, const Pair *b, Pair *d) {                       \
        double x;                                                                                  \
        double y;                                                                                  \
        double z;                                                                                  \
        double w;                                                                                  \
        __asm__ volatile("psq_l %1,0(%4),0,0\n\tpsq_l %2,0(%5),0,0\n\tpsq_l %3,0(%6),0,0\n\t" insn \
                         " %0,%1,%2,%3\n\tpsq_st %0,0(%7),0,0"                                     \
                         : "=&f"(x), "=&f"(y), "=&f"(z), "=&f"(w)                                  \
                         : "b"(a->word), "b"(c->word), "b"(b->word), "b"(d->word)                  \
                         : "memory");                                                              \
    }

PS_BINARY(PsAdd, "ps_add")
PS_BINARY(PsSub, "ps_sub")
PS_BINARY(PsMul, "ps_mul")
PS_BINARY(PsDiv, "ps_div")
PS_BINARY(PsMerge00, "ps_merge00")
PS_BINARY(PsMerge01, "ps_merge01")
PS_BINARY(PsMerge10, "ps_merge10")
PS_BINARY(PsMerge11, "ps_merge11")
PS_BINARY(PsMuls0, "ps_muls0")
PS_BINARY(PsMuls1, "ps_muls1")
PS_TERNARY(PsSum0, "ps_sum0")
PS_TERNARY(PsSum1, "ps_sum1")
PS_TERNARY(PsMadd, "ps_madd")
PS_TERNARY(PsMsub, "ps_msub")
PS_TERNARY(PsNmadd, "ps_nmadd")
PS_TERNARY(PsMadds0, "ps_madds0")
PS_TERNARY(PsMadds1, "ps_madds1")
PS_TERNARY(PsSel, "ps_sel")
PS_UNARY(PsNeg, "ps_neg")
PS_UNARY(PsAbs, "ps_abs")
PS_UNARY(PsNabs, "ps_nabs")
PS_UNARY(PsMr, "ps_mr")
PS_UNARY(PsRes, "ps_res")
PS_UNARY(PsRsqrte, "ps_rsqrte")

// ---- the verdicts ----

/// Whether @p n words are the ones expected; the first one that is not, or every one, said in @p said
static bool Words(const uint32_t *got, const uint32_t *expected, size_t n, char *said, size_t size) {
    for (size_t i = 0; i < n; ++i) {
        if (got[i] != expected[i]) {
            snprintf(said, size, "word %zu: %08lx where %08lx was expected", i, (unsigned long)got[i],
                     (unsigned long)expected[i]);
            return false;
        }
    }
    size_t at = 0;
    said[0] = '\0';
    for (size_t i = 0; i < n && at < size; ++i) {
        at += (size_t)snprintf(said + at, size - at, i == 0 ? "%08lx" : " %08lx", (unsigned long)got[i]);
    }
    return true;
}

static void CheckWords(const char *name, const uint32_t *got, const uint32_t *expected, size_t n) {
    char said[160];
    const bool passed = Words(got, expected, n, said, sizeof(said));
    CHECK_TRUE(SUITE, name, CHECK_EXACT, passed, "%s", said);
}

static void CheckPair(const char *name, const Pair *got, uint32_t ps0, uint32_t ps1) {
    const uint32_t expected[2] = { ps0, ps1 };
    CheckWords(name, got->word, expected, 2u);
}

// ---- the quantized loads (750CL 2.3.4.3: F = I x 2^-S, S the GQR's LD_SCALE as a signed 6-bit
// number; LD_TYPE 4 u8, 5 u16, 6 s8, 7 s16, 0 a single unconverted) ----

static uint32_t LoadGqr(uint32_t type, int32_t scale) {
    return ((uint32_t)scale & 0x3fu) << 24 | type << 16;
}

static uint32_t StoreGqr(uint32_t type, int32_t scale) {
    return ((uint32_t)scale & 0x3fu) << 8 | type;
}

static void LoadUnsignedBytes(void) {
    static const char *const NAME =
        "psq_l of the unsigned bytes 3 and 200 with LD_SCALE 1 loads 1.5 and 100.0";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(8) static const uint8_t memory[8] = { 3u, 200u };
    Pair got = {0};
    QuantLoad(LoadGqr(4u, 1), memory, false, &got);
    CheckPair(NAME, &got, S_1_5, S_100);
}

static void LoadSignedBytes(void) {
    static const char *const NAME =
        "psq_l of the signed bytes -2 and 127 with LD_SCALE -2 loads -8.0 and 508.0";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(8) static const uint8_t memory[8] = { 0xfeu, 0x7fu };
    Pair got = {0};
    QuantLoad(LoadGqr(6u, -2), memory, false, &got);
    // 508.0: 0x43fe0000
    CheckPair(NAME, &got, S_NEG(0x41000000u), 0x43fe0000u);
}

static void LoadUnsignedHalves(void) {
    static const char *const NAME =
        "psq_l of the unsigned halfwords 65535 and 32 with LD_SCALE 4 loads 4095.9375 and 2.0";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(8) static const uint16_t memory[4] = { 0xffffu, 32u };
    Pair got = {0};
    QuantLoad(LoadGqr(5u, 4), memory, false, &got);
    // 4095.9375 is 65535 x 2^-4: 1.111111111111111b x 2^11, 0x457fff00
    CheckPair(NAME, &got, 0x457fff00u, S_2);
}

static void LoadSignedHalves(void) {
    static const char *const NAME =
        "psq_l of the signed halfwords -32768 and 32767 with LD_SCALE 0 loads them exactly";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(8) static const uint16_t memory[4] = { 0x8000u, 0x7fffu };
    Pair got = {0};
    QuantLoad(LoadGqr(7u, 0), memory, false, &got);
    // -32768.0 0xc7000000, 32767.0 0x46fffe00
    CheckPair(NAME, &got, 0xc7000000u, 0x46fffe00u);
}

static void LoadOne(void) {
    static const char *const NAME =
        "psq_l with W 1 loads one value and puts 1.0 in the second half";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(8) static const uint16_t memory[4] = { 0xfffbu, 0x1234u };
    Pair got = {0};
    QuantLoad(LoadGqr(7u, 0), memory, true, &got);
    CheckPair(NAME, &got, S_NEG(S_5), S_1);
}

static void LoadSingles(void) {
    static const char *const NAME =
        "psq_l of type 0 loads two singles unconverted whatever LD_SCALE says, -0.0 and an infinity "
        "among them";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    alignas(8) static const uint32_t memory[2] = { S_NEG(S_0), S_INF };
    Pair got = {0};
    QuantLoad(LoadGqr(0u, 5), memory, false, &got);
    CheckPair(NAME, &got, S_NEG(S_0), S_INF);
}

// ---- the quantized stores (750CL 2.3.4.3: I = F x 2^S rounded toward zero, an overflow at the
// type's end, an infinity or a NaN at the end its sign gives; a single denormal of type 0 stored
// as 0.0) ----

static void StoreTowardZero(void) {
    static const char *const NAME =
        "psq_st of 2.75 and -2.75 to signed bytes rounds toward zero: 2 and -2";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const Pair in = { { 0x40300000u, S_NEG(0x40300000u) } };
    alignas(8) uint8_t memory[8] = {0};
    QuantStore(StoreGqr(6u, 0), &in, false, memory);
    const uint32_t got[2] = { memory[0], memory[1] };
    const uint32_t expected[2] = { 2u, 0xfeu };
    CheckWords(NAME, got, expected, 2u);
}

static void StoreTable(void) {
    static const char *const NAME =
        "psq_st of 100.0 with ST_SCALE 2 stores 255, 400, 127 and 400 as u8, u16, s8 and s16, the "
        "750CL manual's table 2-48";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const Pair in = { { S_100, S_100 } };
    alignas(8) uint8_t bytes[8] = {0};
    alignas(8) uint16_t halves[4] = {0};
    alignas(8) int8_t sbytes[8] = {0};
    alignas(8) int16_t shalves[4] = {0};
    QuantStore(StoreGqr(4u, 2), &in, false, bytes);
    QuantStore(StoreGqr(5u, 2), &in, false, halves);
    QuantStore(StoreGqr(6u, 2), &in, false, sbytes);
    QuantStore(StoreGqr(7u, 2), &in, false, shalves);
    const uint32_t got[8] = { bytes[0],          bytes[1],          halves[0],          halves[1],
                              (uint32_t)sbytes[0], (uint32_t)sbytes[1], (uint32_t)shalves[0],
                              (uint32_t)shalves[1] };
    const uint32_t expected[8] = { 255u, 255u, 400u, 400u, 127u, 127u, 400u, 400u };
    CheckWords(NAME, got, expected, 8u);
}

static void StoreNegativeUnsigned(void) {
    static const char *const NAME =
        "psq_st of -1.0 and -300.0 to unsigned bytes and halfwords stores 0";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const Pair in = { { S_NEG(S_1), S_NEG(0x43960000u) } };
    alignas(8) uint8_t bytes[8] = { 9u, 9u };
    alignas(8) uint16_t halves[4] = { 9u, 9u };
    QuantStore(StoreGqr(4u, 0), &in, false, bytes);
    QuantStore(StoreGqr(5u, 0), &in, false, halves);
    const uint32_t got[4] = { bytes[0], bytes[1], halves[0], halves[1] };
    const uint32_t expected[4] = { 0u, 0u, 0u, 0u };
    CheckWords(NAME, got, expected, 4u);
}

static void StoreInfinitiesAndNans(void) {
    static const char *const NAME =
        "psq_st of +inf and -inf to s16 stores 32767 and -32768, of a NaN with each sign to u8 "
        "255 and 0";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const Pair infinities = { { S_INF, S_NEG(S_INF) } };
    const Pair nans = { { S_NAN, S_NEG(S_NAN) } };
    alignas(8) int16_t shalves[4] = {0};
    alignas(8) uint8_t bytes[8] = { 9u, 9u };
    QuantStore(StoreGqr(7u, 0), &infinities, false, shalves);
    QuantStore(StoreGqr(4u, 0), &nans, false, bytes);
    const uint32_t got[4] = { (uint32_t)shalves[0], (uint32_t)shalves[1], bytes[0], bytes[1] };
    const uint32_t expected[4] = { 32767u, (uint32_t)-32768, 255u, 0u };
    CheckWords(NAME, got, expected, 4u);
}

static void StoreDenormal(void) {
    static const char *const NAME =
        "psq_st of type 0 stores a single denormal as 0.0 and a normal single unchanged";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // The denormal reaches the FPR through a type-0 load, which passes it unconverted
    alignas(8) static const uint32_t memory[2] = { 0x00000001u, S_1 };
    Pair held = {0};
    QuantLoad(LoadGqr(0u, 0), memory, false, &held);
    alignas(8) uint32_t out[2] = { 0x55555555u, 0x55555555u };
    QuantStore(StoreGqr(0u, 0), &held, false, out);
    CheckPair(NAME, (const Pair *)out, S_0, S_1);
}

static void StoreOne(void) {
    static const char *const NAME = "psq_st with W 1 stores the first value alone";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const Pair in = { { S_7, S_9 } };
    alignas(8) uint16_t halves[4] = { 0xaaaau, 0xaaaau };
    QuantStore(StoreGqr(7u, 0), &in, true, halves);
    const uint32_t got[2] = { halves[0], halves[1] };
    const uint32_t expected[2] = { 7u, 0xaaaau };
    CheckWords(NAME, got, expected, 2u);
}

// ---- the single loads and stores in paired-single mode (750CL 2.3.4.3) ----

static void SingleLoadBoth(void) {
    static const char *const NAME = "lfs in paired-single mode loads its single into both halves";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    static const uint32_t value = 0x3fa00000u; // 1.25
    Pair got = {0};
    double held;
    __asm__ volatile("lfs %0,0(%1)\n\tpsq_st %0,0(%2),0,0"
                     : "=&f"(held)
                     : "b"(&value), "b"(got.word)
                     : "memory");
    CheckPair(NAME, &got, 0x3fa00000u, 0x3fa00000u);
}

static void SingleStoreFirst(void) {
    static const char *const NAME = "stfs stores the first half of a pair, and four bytes only";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const Pair in = { { S_3, S_5 } };
    alignas(8) uint32_t out[2] = { 0x55555555u, 0x55555555u };
    double held;
    __asm__ volatile("psq_l %0,0(%1),0,0\n\tstfs %0,0(%2)"
                     : "=&f"(held)
                     : "b"(in.word), "b"(out)
                     : "memory");
    CheckPair(NAME, (const Pair *)out, S_3, 0x55555555u);
}

// ---- the paired arithmetic and moves (750CL chapter 12) ----

static void Arithmetic(void) {
    static const char *const NAME =
        "ps_add, ps_sub, ps_mul and ps_div work on both halves, each rounded to a single";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // a (1.5, 1.0), b (2.25, 2^-24): 1 + 2^-24 lies halfway between two singles and rounds to
    // even, 1.0; 1 - 2^-24 is a single, 0x3f7fffff; 1.5 / 2.25 = 2/3 rounds to 0x3f2aaaab
    const Pair a = { { S_1_5, S_1 } };
    const Pair b = { { 0x40100000u, 0x33800000u } };
    Pair sum = {0};
    Pair difference = {0};
    Pair product = {0};
    Pair quotient = {0};
    PsAdd(&a, &b, &sum);
    PsSub(&a, &b, &difference);
    PsMul(&a, &b, &product);
    PsDiv(&a, &b, &quotient);
    const uint32_t got[8] = { sum.word[0],     sum.word[1],     difference.word[0], difference.word[1],
                              product.word[0], product.word[1], quotient.word[0],   quotient.word[1] };
    // 3.75, 1.0; -0.75, 1 - 2^-24; 3.375, 2^-24; 2/3, 2^24
    const uint32_t expected[8] = { 0x40700000u, S_1,         S_NEG(0x3f400000u), 0x3f7fffffu,
                                   0x40580000u, 0x33800000u, 0x3f2aaaabu,        0x4b800000u };
    CheckWords(NAME, got, expected, 8u);
}

static void Merges(void) {
    static const char *const NAME = "ps_merge00, 01, 10 and 11 pair the halves their names give";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // a (1, 2), b (3, 5)
    const Pair a = { { S_1, S_2 } };
    const Pair b = { { S_3, S_5 } };
    Pair m00 = {0};
    Pair m01 = {0};
    Pair m10 = {0};
    Pair m11 = {0};
    PsMerge00(&a, &b, &m00);
    PsMerge01(&a, &b, &m01);
    PsMerge10(&a, &b, &m10);
    PsMerge11(&a, &b, &m11);
    const uint32_t got[8] = { m00.word[0], m00.word[1], m01.word[0], m01.word[1],
                              m10.word[0], m10.word[1], m11.word[0], m11.word[1] };
    const uint32_t expected[8] = { S_1, S_3, S_1, S_5, S_2, S_3, S_2, S_5 };
    CheckWords(NAME, got, expected, 8u);
}

static void Sums(void) {
    static const char *const NAME =
        "ps_sum0 and ps_sum1 add A's first half to B's second, beside a half of C";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // a (1, 2), c (7, 9), b (3, 5): sum0 (1 + 5, 9), sum1 (7, 1 + 5)
    const Pair a = { { S_1, S_2 } };
    const Pair c = { { S_7, S_9 } };
    const Pair b = { { S_3, S_5 } };
    Pair sum0 = {0};
    Pair sum1 = {0};
    PsSum0(&a, &c, &b, &sum0);
    PsSum1(&a, &c, &b, &sum1);
    const uint32_t got[4] = { sum0.word[0], sum0.word[1], sum1.word[0], sum1.word[1] };
    const uint32_t expected[4] = { 0x40c00000u, S_9, S_7, 0x40c00000u };
    CheckWords(NAME, got, expected, 4u);
}

static void Multiplies(void) {
    static const char *const NAME =
        "ps_muls0, ps_muls1, ps_madd, ps_msub, ps_nmadd, ps_madds0 and ps_madds1 on both halves";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // a (2, 3), c (5, 7), b (1, 1): muls0 (10, 15), muls1 (14, 21), madd (11, 22), msub (9, 20),
    // nmadd (-11, -22), madds0 (11, 16), madds1 (15, 22)
    const Pair a = { { S_2, S_3 } };
    const Pair c = { { S_5, S_7 } };
    const Pair b = { { S_1, S_1 } };
    Pair r[7] = {0};
    PsMuls0(&a, &c, &r[0]);
    PsMuls1(&a, &c, &r[1]);
    PsMadd(&a, &c, &b, &r[2]);
    PsMsub(&a, &c, &b, &r[3]);
    PsNmadd(&a, &c, &b, &r[4]);
    PsMadds0(&a, &c, &b, &r[5]);
    PsMadds1(&a, &c, &b, &r[6]);
    uint32_t got[14];
    for (size_t i = 0; i < 7u; ++i) {
        got[2u * i] = r[i].word[0];
        got[2u * i + 1u] = r[i].word[1];
    }
    const uint32_t expected[14] = { S_10,        0x41700000u, 0x41600000u,        0x41a80000u,
                                    0x41300000u, 0x41b00000u, S_9,                0x41a00000u,
                                    S_NEG(0x41300000u), S_NEG(0x41b00000u), 0x41300000u,
                                    0x41800000u, 0x41700000u, 0x41b00000u };
    CheckWords(NAME, got, expected, 14u);
}

static void Select(void) {
    static const char *const NAME =
        "ps_sel takes C's half where A's is at least nought, -0.0 included, else B's";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // a (-1, -0.0), c (10, 5), b (3, 7): (3, 5), -0.0 compared equal to nought
    const Pair a = { { S_NEG(S_1), S_NEG(S_0) } };
    const Pair c = { { S_10, S_5 } };
    const Pair b = { { S_3, S_7 } };
    Pair got = {0};
    PsSel(&a, &c, &b, &got);
    CheckPair(NAME, &got, S_3, S_5);
}

static void Signs(void) {
    static const char *const NAME = "ps_neg, ps_abs, ps_nabs and ps_mr set both halves' signs";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    const Pair b = { { S_NEG(S_1_5), S_2 } };
    Pair r[4] = {0};
    PsNeg(&b, &r[0]);
    PsAbs(&b, &r[1]);
    PsNabs(&b, &r[2]);
    PsMr(&b, &r[3]);
    const uint32_t got[8] = { r[0].word[0], r[0].word[1], r[1].word[0], r[1].word[1],
                              r[2].word[0], r[2].word[1], r[3].word[0], r[3].word[1] };
    const uint32_t expected[8] = { S_1_5, S_NEG(S_2), S_1_5, S_2,
                                   S_NEG(S_1_5), S_NEG(S_2), S_NEG(S_1_5), S_2 };
    CheckWords(NAME, got, expected, 8u);
}

static void Compares(void) {
    static const char *const NAME =
        "ps_cmpu0 compares the first halves and ps_cmpo1 the second, each into its CR field";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    // a (1, 5), b (2, 3): first halves less (CR1 0b1000), second greater (CR2 0b0100)
    const Pair a = { { S_1, S_5 } };
    const Pair b = { { S_2, S_3 } };
    uint32_t cr;
    double x;
    double y;
    __asm__ volatile("psq_l %1,0(%3),0,0\n\tpsq_l %2,0(%4),0,0\n\tps_cmpu0 cr1,%1,%2\n\t"
                     "ps_cmpo1 cr2,%1,%2\n\tmfcr %0"
                     : "=&r"(cr), "=&f"(x), "=&f"(y)
                     : "b"(a.word), "b"(b.word)
                     : "cr1", "cr2");
    const uint32_t got[2] = { (cr >> 24) & 0xfu, (cr >> 20) & 0xfu };
    const uint32_t expected[2] = { 0x8u, 0x4u };
    CheckWords(NAME, got, expected, 2u);
}

// ---- the estimates: each within one part in 4096 of the exact value (750CL chapter 12, fres and
// frsqrte; ps_res and ps_rsqrte per half). Each bound is the nearest representable value inside
// it, worked out in exact rational arithmetic. ----

static void Estimates(void) {
    static const char *const NAME =
        "fres, frsqrte, ps_res and ps_rsqrte come within one part in 4096 of the exact values";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    static const uint32_t three = S_3;
    static const uint32_t nine = S_9;
    uint32_t reciprocal;
    uint64_t root;
    double x;
    double y;
    __asm__ volatile("lfs %1,0(%2)\n\tfres %0,%1\n\tstfs %0,0(%3)"
                     : "=&f"(x), "=&f"(y)
                     : "b"(&three), "b"(&reciprocal)
                     : "memory");
    __asm__ volatile("lfs %1,0(%2)\n\tfrsqrte %0,%1\n\tstfd %0,0(%3)"
                     : "=&f"(x), "=&f"(y)
                     : "b"(&nine), "b"(&root)
                     : "memory");
    // ps_res of (3, 5), ps_rsqrte of (9, 4)
    const Pair res_in = { { S_3, S_5 } };
    const Pair rsqrte_in = { { S_9, 0x40800000u } };
    Pair res = {0};
    Pair rsqrte = {0};
    PsRes(&res_in, &res);
    PsRsqrte(&rsqrte_in, &rsqrte);
    // 1/3: singles 0x3eaaa000 to 0x3eaab555, doubles 0x3fd5540000000000 to 0x3fd556aaaaaaaaaa;
    // 1/5: 0x3e4cc000 to 0x3e4cd999; 1/2: 0x3efff000 to 0x3f000800
    char said[200];
    const bool fres_in = reciprocal >= 0x3eaaa000u && reciprocal <= 0x3eaab555u;
    const bool frsqrte_in = root >= 0x3fd5540000000000ull && root <= 0x3fd556aaaaaaaaaaull;
    const bool res0_in = res.word[0] >= 0x3eaaa000u && res.word[0] <= 0x3eaab555u;
    const bool res1_in = res.word[1] >= 0x3e4cc000u && res.word[1] <= 0x3e4cd999u;
    const bool rsqrte0_in = rsqrte.word[0] >= 0x3eaaa000u && rsqrte.word[0] <= 0x3eaab555u;
    const bool rsqrte1_in = rsqrte.word[1] >= 0x3efff000u && rsqrte.word[1] <= 0x3f000800u;
    snprintf(said, sizeof(said),
             "fres(3) %08lx%s, frsqrte(9) %016llx%s, ps_res(3, 5) %08lx%s %08lx%s, ps_rsqrte(9, 4) "
             "%08lx%s %08lx%s",
             (unsigned long)reciprocal, fres_in ? "" : " (out)", (unsigned long long)root,
             frsqrte_in ? "" : " (out)", (unsigned long)res.word[0], res0_in ? "" : " (out)",
             (unsigned long)res.word[1], res1_in ? "" : " (out)", (unsigned long)rsqrte.word[0],
             rsqrte0_in ? "" : " (out)", (unsigned long)rsqrte.word[1], rsqrte1_in ? "" : " (out)");
    CHECK_TRUE(SUITE, NAME, CHECK_BOUND,
               fres_in && frsqrte_in && res0_in && res1_in && rsqrte0_in && rsqrte1_in, "%s", said);
}

// ---- the 32-bit integer unit (PEM chapter 8; XER's SO bit 0, OV bit 1, CA bit 2) ----

#define XER_SO 0x80000000u
#define XER_OV 0x40000000u
#define XER_CA 0x20000000u

static void Carries(void) {
    static const char *const NAME =
        "addc of 0xffffffff and 1 gives 0 and sets XER[CA]; subfc of 1 from 0 gives 0xffffffff and "
        "clears it";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    uint32_t sum;
    uint32_t sum_xer;
    uint32_t difference;
    uint32_t difference_xer;
    __asm__ volatile("mtxer %4\n\taddc %0,%5,%6\n\tmfxer %1\n\tsubfc %2,%6,%4\n\tmfxer %3"
                     : "=&r"(sum), "=&r"(sum_xer), "=&r"(difference), "=&r"(difference_xer)
                     : "r"(0u), "r"(0xffffffffu), "r"(1u)
                     : "xer");
    const uint32_t got[4] = { sum, sum_xer & XER_CA, difference, difference_xer & XER_CA };
    const uint32_t expected[4] = { 0u, XER_CA, 0xffffffffu, 0u };
    CheckWords(NAME, got, expected, 4u);
}

static void Overflow(void) {
    static const char *const NAME =
        "addo. of 0x7fffffff and 1 sets XER[OV] and [SO], and CR0 to less than and SO";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    uint32_t sum;
    uint32_t xer;
    uint32_t cr;
    __asm__ volatile("mtxer %3\n\taddo. %0,%4,%5\n\tmfxer %1\n\tmfcr %2\n\tmtxer %3"
                     : "=&r"(sum), "=&r"(xer), "=&r"(cr)
                     : "r"(0u), "r"(0x7fffffffu), "r"(1u)
                     : "xer", "cr0");
    const uint32_t got[3] = { sum, xer & (XER_SO | XER_OV | XER_CA), cr >> 28 };
    const uint32_t expected[3] = { 0x80000000u, XER_SO | XER_OV, 0x9u };
    CheckWords(NAME, got, expected, 3u);
}

static void Orders(void) {
    static const char *const NAME =
        "cmpw puts 0x80000000 below 1 and cmplw above it; mulhw and mulhwu of 0x80000000 by 2 give "
        "0xffffffff and 1";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    uint32_t cr;
    uint32_t high_signed;
    uint32_t high_unsigned;
    __asm__ volatile("mtxer %3\n\tcmpw cr1,%4,%5\n\tcmplw cr2,%4,%5\n\tmfcr %0\n\t"
                     "mulhw %1,%4,%6\n\tmulhwu %2,%4,%6"
                     : "=&r"(cr), "=&r"(high_signed), "=&r"(high_unsigned)
                     : "r"(0u), "r"(0x80000000u), "r"(1u), "r"(2u)
                     : "xer", "cr1", "cr2");
    const uint32_t got[4] = { (cr >> 24) & 0xfu, (cr >> 20) & 0xfu, high_signed, high_unsigned };
    const uint32_t expected[4] = { 0x8u, 0x4u, 0xffffffffu, 1u };
    CheckWords(NAME, got, expected, 4u);
}

static void Shifts(void) {
    static const char *const NAME =
        "rlwinm with MB 28 and ME 3 keeps a mask that wraps, 0xf000000f; srawi sets XER[CA] only "
        "when a negative value loses ones";
    if (!ReportStart(SUITE, NAME)) {
        return;
    }
    uint32_t mask;
    uint32_t odd;
    uint32_t odd_xer;
    uint32_t even;
    uint32_t even_xer;
    __asm__ volatile("rlwinm %0,%6,0,28,3\n\tmtxer %5\n\tsrawi %1,%7,1\n\tmfxer %2\n\t"
                     "mtxer %5\n\tsrawi %3,%8,1\n\tmfxer %4"
                     : "=&r"(mask), "=&r"(odd), "=&r"(odd_xer), "=&r"(even), "=&r"(even_xer)
                     : "r"(0u), "r"(0xffffffffu), "r"((uint32_t)-5), "r"((uint32_t)-4)
                     : "xer");
    const uint32_t got[5] = { mask, odd, odd_xer & XER_CA, even, even_xer & XER_CA };
    // -5 >> 1 is -3 with a one lost; -4 >> 1 is -2 with none
    const uint32_t expected[5] = { 0xf000000fu, (uint32_t)-3, XER_CA, (uint32_t)-2, 0u };
    CheckWords(NAME, got, expected, 5u);
}

void RunGcCpu(void) {
    LoadUnsignedBytes();
    LoadSignedBytes();
    LoadUnsignedHalves();
    LoadSignedHalves();
    LoadOne();
    LoadSingles();
    StoreTowardZero();
    StoreTable();
    StoreNegativeUnsigned();
    StoreInfinitiesAndNans();
    StoreDenormal();
    StoreOne();
    SingleLoadBoth();
    SingleStoreFirst();
    Arithmetic();
    Merges();
    Sums();
    Multiplies();
    Select();
    Signs();
    Compares();
    Estimates();
    Carries();
    Overflow();
    Orders();
    Shifts();
}
