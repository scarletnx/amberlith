// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "spuref.h"

#include <stdio.h>
#include <string.h>

// Each rule below is the pseudocode of its instruction's page in the Synergistic Processor Unit
// Instruction Set Architecture, version 1.2, on bytes: the document numbers a register's bits and
// bytes from the left, so byte 0 is the leftmost, the preferred word is bytes 0 to 3, and bits 24
// to 31 of the preferred word are byte 3.

typedef enum { FORM_A, FORM_AB, FORM_FSMBI, FORM_I7 } Form;

static const char *const NAMES[SPUREF_OP_COUNT] = {
#define X(NAME, mnemonic, FORM, opcode, rows) #mnemonic,
    SPUREF_OPS(X)
#undef X
};

static const uint8_t FORMS[SPUREF_OP_COUNT] = {
#define X(NAME, mnemonic, FORM, opcode, rows) FORM_##FORM,
    SPUREF_OPS(X)
#undef X
};

static const uint16_t ROWS[SPUREF_OP_COUNT] = {
#define X(NAME, mnemonic, FORM, opcode, rows) rows,
    SPUREF_OPS(X)
#undef X
};

static const uint16_t FSMBI_VALUES[] = {
#define X(value) value,
    SPUREF_FSMBI_VALUES(X)
#undef X
};

const char *SpuRefName(uint32_t op) {
    return op < SPUREF_OP_COUNT ? NAMES[op] : "?";
}

uint32_t SpuRefRows(uint32_t first, uint32_t last) {
    uint32_t rows = 0;
    for (uint32_t op = first; op <= last && op < SPUREF_OP_COUNT; ++op) {
        rows += ROWS[op];
    }
    return rows;
}

/// The next byte of a row's operands: a linear congruential step, its top byte.
static uint8_t NextByte(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return (uint8_t)(*state >> 24);
}

/// A register of lanes @p width bytes wide whose last byte is @p rest, lane @p at's @p one; a
/// lane's other bytes say the opposite of its rightmost bit.
static void Lanes(uint8_t out[16], uint32_t width, uint32_t at, uint8_t rest, uint8_t one) {
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint8_t fill = i / width == at ? one : rest;
        // the bytes left of a lane's last say the opposite of its rightmost bit
        out[i] = i % width == width - 1u ? fill : (uint8_t)((fill & 1u) != 0u ? 0x00u : 0xFFu);
    }
}

/// Row @p j of instruction @p op.
static void Row(uint32_t op, uint32_t j, SpuRefRow *row) {
    uint32_t state = (op + 1u) * 0x9E3779B9u ^ (j + 1u) * 0x85EBCA6Bu;
    row->op = op;
    row->immediate = 0;
    for (uint32_t i = 0; i < 16u; ++i) {
        row->a[i] = NextByte(&state);
    }
    for (uint32_t i = 0; i < 16u; ++i) {
        row->b[i] = NextByte(&state);
    }
    switch (op) {
    case SPUREF_FSMB:
        // one bit of the sixteen, then all but one, then what the sequence gives
        if (j < 32u) {
            const uint32_t bit = 1u << (15u - j % 16u);
            const uint32_t mask = j < 16u ? bit : ~bit & 0xFFFFu;
            row->a[2] = (uint8_t)(mask >> 8);
            row->a[3] = (uint8_t)mask;
        }
        break;
    case SPUREF_FSMH:
        row->a[3] = (uint8_t)j;
        break;
    case SPUREF_FSM:
        row->a[3] = (uint8_t)((row->a[3] & 0xF0u) | (j & 0x0Fu));
        break;
    case SPUREF_GBB:
        if (j < 32u) {
            Lanes(row->a, 1u, j % 16u, j < 16u ? 0xFEu : 0x01u, j < 16u ? 0x01u : 0xFEu);
        }
        break;
    case SPUREF_GBH:
        if (j < 16u) {
            Lanes(row->a, 2u, j % 8u, j < 8u ? 0xFEu : 0x01u, j < 8u ? 0x01u : 0xFEu);
        }
        break;
    case SPUREF_GB:
        if (j < 8u) {
            Lanes(row->a, 4u, j % 4u, j < 4u ? 0xFEu : 0x01u, j < 4u ? 0x01u : 0xFEu);
        }
        break;
    case SPUREF_SUMB:
        // every byte at its most, then one register's alone, which shows the halves' places
        if (j < 3u) {
            memset(row->a, j == 2u ? 0x00 : 0xFF, 16);
            memset(row->b, j == 1u ? 0x00 : 0xFF, 16);
        }
        break;
    default:
        if (FORMS[op] == FORM_AB) {
            // a shift's count: every value of the byte it is read from, the rest as it came
            row->b[3] = (uint8_t)j;
        } else {
            row->immediate = j;
        }
        break;
    }
}

void SpuRefRowAt(uint32_t first, uint32_t last, uint32_t index, SpuRefRow *row) {
    for (uint32_t op = first; op <= last && op < SPUREF_OP_COUNT; ++op) {
        if (index < ROWS[op]) {
            Row(op, index, row);
            return;
        }
        index -= ROWS[op];
    }
    memset(row, 0, sizeof(*row));
    row->op = SPUREF_OP_COUNT;
}

/// A mask of @p lanes lanes from the rightmost @p lanes bits of @p bits, left to right.
static void Mask(uint32_t bits, uint32_t lanes, uint8_t out[16]) {
    const uint32_t width = 16u / lanes;
    for (uint32_t i = 0; i < 16u; ++i) {
        out[i] = ((bits >> (lanes - 1u - i / width)) & 1u) != 0u ? 0xFFu : 0x00u;
    }
}

/// The rightmost bit of each of @p lanes lanes of @p a, left to right, in the right of the
/// preferred word; nought everywhere else.
static void Gather(const uint8_t a[16], uint32_t lanes, uint8_t out[16]) {
    const uint32_t width = 16u / lanes;
    uint32_t bits = 0;
    for (uint32_t lane = 0; lane < lanes; ++lane) {
        bits = bits << 1 | (a[lane * width + width - 1u] & 1u);
    }
    memset(out, 0, 16);
    out[2] = (uint8_t)(bits >> 8);
    out[3] = (uint8_t)bits;
}

/// @p a shifted left @p count bytes, 0 to 31: nought from 16.
static void LeftBytes(const uint8_t a[16], uint32_t count, uint8_t out[16]) {
    for (uint32_t i = 0; i < 16u; ++i) {
        out[i] = i + count < 16u ? a[i + count] : 0u;
    }
}

/// @p a shifted right @p count bytes, 0 to 31: nought from 16.
static void RightBytes(const uint8_t a[16], uint32_t count, uint8_t out[16]) {
    for (uint32_t i = 0; i < 16u; ++i) {
        out[i] = i >= count ? a[i - count] : 0u;
    }
}

/// @p a rotated left @p count bytes, 0 to 15.
static void RotateBytes(const uint8_t a[16], uint32_t count, uint8_t out[16]) {
    for (uint32_t i = 0; i < 16u; ++i) {
        out[i] = a[(i + count) % 16u];
    }
}

/// @p a moved left @p count bits, 0 to 7, the bits that leave the left end coming back at the
/// right when @p rotate, lost otherwise.
static void LeftBits(const uint8_t a[16], uint32_t count, bool rotate, uint8_t out[16]) {
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint32_t next = i + 1u < 16u ? a[i + 1u] : rotate ? a[0] : 0u;
        out[i] = (uint8_t)(((uint32_t)a[i] << 8 | next) >> (8u - count));
    }
}

/// @p a shifted right @p count bits, 0 to 7.
static void RightBits(const uint8_t a[16], uint32_t count, uint8_t out[16]) {
    for (uint32_t i = 0; i < 16u; ++i) {
        const uint32_t before = i > 0u ? a[i - 1u] : 0u;
        out[i] = (uint8_t)((before << 8 | a[i]) >> count);
    }
}

void SpuRefResult(const SpuRefRow *row, uint8_t out[16]) {
    const uint8_t *const a = row->a;
    // a shift's count is read from the preferred word of RB, its rightmost byte, or from I7
    const uint32_t rb = row->b[3];
    const uint32_t i7 = row->immediate & 0x7Fu;
    switch (row->op) {
    case SPUREF_FSMB:
        Mask((uint32_t)a[2] << 8 | a[3], 16u, out);
        break;
    case SPUREF_FSMH:
        Mask(a[3], 8u, out);
        break;
    case SPUREF_FSM:
        Mask(a[3] & 0x0Fu, 4u, out);
        break;
    case SPUREF_GBB:
        Gather(a, 16u, out);
        break;
    case SPUREF_GBH:
        Gather(a, 8u, out);
        break;
    case SPUREF_GB:
        Gather(a, 4u, out);
        break;
    case SPUREF_SUMB:
        // each word: RB's four bytes summed in the left half, RA's in the right
        for (uint32_t word = 0; word < 16u; word += 4u) {
            const uint32_t sum_b = (uint32_t)row->b[word] + row->b[word + 1u] + row->b[word + 2u] +
                                   row->b[word + 3u];
            const uint32_t sum_a = (uint32_t)a[word] + a[word + 1u] + a[word + 2u] + a[word + 3u];
            out[word] = (uint8_t)(sum_b >> 8);
            out[word + 1u] = (uint8_t)sum_b;
            out[word + 2u] = (uint8_t)(sum_a >> 8);
            out[word + 3u] = (uint8_t)sum_a;
        }
        break;
    case SPUREF_FSMBI:
        Mask(FSMBI_VALUES[row->immediate % (sizeof(FSMBI_VALUES) / sizeof(FSMBI_VALUES[0]))], 16u,
             out);
        break;
    case SPUREF_SHLQBI:
        // bits 29 to 31 of RB
        LeftBits(a, rb & 7u, false, out);
        break;
    case SPUREF_SHLQBY:
        // bits 27 to 31
        LeftBytes(a, rb & 0x1Fu, out);
        break;
    case SPUREF_SHLQBYBI:
        // bits 24 to 28
        LeftBytes(a, rb >> 3, out);
        break;
    case SPUREF_ROTQBI:
        LeftBits(a, rb & 7u, true, out);
        break;
    case SPUREF_ROTQBY:
        // bits 28 to 31
        RotateBytes(a, rb & 0x0Fu, out);
        break;
    case SPUREF_ROTQBYBI:
        // bits 25 to 28
        RotateBytes(a, (rb >> 3) & 0x0Fu, out);
        break;
    case SPUREF_ROTQMBI:
        // nought less bits 29 to 31, modulo 8, to the right
        RightBits(a, (0u - (rb & 7u)) & 7u, out);
        break;
    case SPUREF_ROTQMBY:
        // nought less bits 27 to 31, modulo 32
        RightBytes(a, (0u - (rb & 0x1Fu)) & 0x1Fu, out);
        break;
    case SPUREF_ROTQMBYBI:
        // nought less bits 24 to 28, modulo 32
        RightBytes(a, (0u - (rb >> 3)) & 0x1Fu, out);
        break;
    case SPUREF_SHLQBII:
        LeftBits(a, i7 & 7u, false, out);
        break;
    case SPUREF_SHLQBYI:
        LeftBytes(a, i7 & 0x1Fu, out);
        break;
    case SPUREF_ROTQBII:
        LeftBits(a, i7 & 7u, true, out);
        break;
    case SPUREF_ROTQBYI:
        RotateBytes(a, i7 & 0x0Fu, out);
        break;
    case SPUREF_ROTQMBII:
        RightBits(a, (0u - i7) & 7u, out);
        break;
    case SPUREF_ROTQMBYI:
        RightBytes(a, (0u - i7) & 0x1Fu, out);
        break;
    default:
        memset(out, 0, 16);
        break;
    }
}

/// Sixteen bytes as 32 hex digits.
static const char *Hex(const uint8_t bytes[16], char out[33]) {
    static const char DIGITS[] = "0123456789abcdef";
    for (uint32_t i = 0; i < 16u; ++i) {
        out[i * 2u] = DIGITS[bytes[i] >> 4];
        out[i * 2u + 1u] = DIGITS[bytes[i] & 0x0Fu];
    }
    out[32] = '\0';
    return out;
}

bool SpuRefJudgeRows(uint32_t first, uint32_t last, const uint8_t *results, char *out,
                     size_t out_size) {
    const uint32_t rows = SpuRefRows(first, last);
    uint32_t wrong = 0;
    uint32_t first_wrong = 0;
    for (uint32_t index = 0; index < rows; ++index) {
        SpuRefRow row;
        uint8_t expected[16];
        SpuRefRowAt(first, last, index, &row);
        SpuRefResult(&row, expected);
        if (memcmp(results + (size_t)index * 16u, expected, 16) != 0) {
            first_wrong = wrong == 0u ? index : first_wrong;
            ++wrong;
        }
    }
    if (wrong == 0u) {
        snprintf(out, out_size, "%u rows, %s to %s, each the instruction set's answer",
                 (unsigned)rows, SpuRefName(first), SpuRefName(last));
        return true;
    }
    SpuRefRow row;
    uint8_t expected[16];
    SpuRefRowAt(first, last, first_wrong, &row);
    SpuRefResult(&row, expected);
    char a[33];
    char b[33];
    char got[33];
    char want[33];
    char operands[96];
    switch (FORMS[row.op]) {
    case FORM_A:
        snprintf(operands, sizeof(operands), "%s", Hex(row.a, a));
        break;
    case FORM_AB:
        snprintf(operands, sizeof(operands), "%s and %s", Hex(row.a, a), Hex(row.b, b));
        break;
    case FORM_FSMBI:
        snprintf(operands, sizeof(operands), "0x%04x", (unsigned)FSMBI_VALUES[row.immediate]);
        break;
    default:
        snprintf(operands, sizeof(operands), "%s by %u", Hex(row.a, a), (unsigned)row.immediate);
        break;
    }
    snprintf(out, out_size,
             "row %u, %s of %s, came back %s, and the instruction set gives %s; %u of %u rows "
             "differ",
             (unsigned)first_wrong, SpuRefName(row.op), operands,
             Hex(results + (size_t)first_wrong * 16u, got), Hex(expected, want), (unsigned)wrong,
             (unsigned)rows);
    return false;
}

static const char *const BRANCH_NAMES[SPUREF_BRANCH_COUNT] = {
#define X(NAME, mnemonic, FORM) #mnemonic,
    SPUREF_BRANCHES(X)
#undef X
};

static const uint32_t CONDITIONS[SPUREF_CONDITION_COUNT] = {
#define X(word0, word1, word2, word3) word0,
    SPUREF_CONDITIONS(X)
#undef X
};

static const uint32_t TARGET_BITS[SPUREF_BI_TARGETS] = {
#define X(bits) bits,
    SPUREF_TARGET_BITS(X)
#undef X
};

bool SpuRefBranchTaken(uint32_t branch, uint32_t word) {
    enum {
#define X(NAME, mnemonic, FORM) BRANCH_##NAME,
        SPUREF_BRANCHES(X)
#undef X
    };
    switch (branch) {
    case BRANCH_BIZ:
        return word == 0u;
    case BRANCH_BINZ:
        return word != 0u;
    case BRANCH_BIHZ:
    case BRANCH_BRHZ:
        return (word & 0xFFFFu) == 0u;
    default:
        return (word & 0xFFFFu) != 0u;
    }
}

bool SpuRefJudgeBranches(const uint32_t *words, char *out, size_t out_size) {
    for (uint32_t i = 0; i < SPUREF_BI_TARGETS; ++i) {
        if (words[i] != 1u) {
            snprintf(out, out_size,
                     "bi to its target with the bits 0x%08x set did not land there (the SPU "
                     "reads neither the rightmost two bits nor those past its local store)",
                     (unsigned)TARGET_BITS[i]);
            return false;
        }
    }
    const uint32_t *const links = words + SPUREF_BI_TARGETS;
    for (uint32_t i = 0; i < SPUREF_BISL_TARGETS; ++i) {
        const uint32_t *const link = links + i * SPUREF_BISL_WORDS;
        const bool landed = link[5] == 1u;
        if (!landed || link[0] != link[4] || link[1] != 0u || link[2] != 0u || link[3] != 0u) {
            snprintf(out, out_size,
                     "bisl to its target with the bits 0x%08x set %s and left the link register "
                     "%08x %08x %08x %08x, where the next instruction is at 0x%05x and the other "
                     "three words are nought",
                     (unsigned)TARGET_BITS[i], landed ? "landed there" : "did not land there",
                     (unsigned)link[0], (unsigned)link[1], (unsigned)link[2], (unsigned)link[3],
                     (unsigned)link[4]);
            return false;
        }
    }
    const uint32_t *const taken = links + SPUREF_BISL_TARGETS * SPUREF_BISL_WORDS;
    for (uint32_t branch = 0; branch < SPUREF_BRANCH_COUNT; ++branch) {
        for (uint32_t k = 0; k < SPUREF_CONDITION_COUNT; ++k) {
            const bool was = ((taken[branch] >> k) & 1u) != 0u;
            if (was != SpuRefBranchTaken(branch, CONDITIONS[k]) || taken[branch] >> 8 != 0u) {
                snprintf(out, out_size,
                         "%s with a register whose preferred word is 0x%08x was %s (the eight "
                         "conditions' bits came back 0x%x)",
                         BRANCH_NAMES[branch], (unsigned)CONDITIONS[k], was ? "taken" : "not taken",
                         (unsigned)taken[branch]);
                return false;
            }
        }
    }
    snprintf(out, out_size,
             "%u bi and %u bisl landed, the links right, and %u conditional branches took the %u "
             "conditions by their rules",
             SPUREF_BI_TARGETS, SPUREF_BISL_TARGETS, SPUREF_BRANCH_COUNT, SPUREF_CONDITION_COUNT);
    return true;
}

const char *SpuRefBranchStep(uint32_t step, char *out, size_t out_size) {
    if (step < SPUREF_BI_TARGETS) {
        snprintf(out, out_size, "bi to its target with the bits 0x%08x set",
                 (unsigned)TARGET_BITS[step]);
    } else if (step < SPUREF_BI_TARGETS + SPUREF_BISL_TARGETS) {
        snprintf(out, out_size, "bisl to its target with the bits 0x%08x set",
                 (unsigned)TARGET_BITS[step - SPUREF_BI_TARGETS]);
    } else if (step < SPUREF_BRANCH_STEPS) {
        const uint32_t at = step - SPUREF_BI_TARGETS - SPUREF_BISL_TARGETS;
        snprintf(out, out_size, "%s with a register whose preferred word is 0x%08x",
                 BRANCH_NAMES[at / SPUREF_CONDITION_COUNT],
                 (unsigned)CONDITIONS[at % SPUREF_CONDITION_COUNT]);
    } else {
        snprintf(out, out_size, "nothing: every branch was done");
    }
    return out;
}

bool SpuRefJudgeHalts(uint32_t passed, char *out, size_t out_size) {
    static const struct {
        uint8_t form;
        uint32_t a;
        uint32_t b;
    } HALTS[SPUREF_HALT_COUNT] = {
#define X(FORM, ra, rb) { SPUREF_HALT_##FORM, ra, rb },
        SPUREF_HALTS(X)
#undef X
    };
    // each form's mnemonic and, for one with an immediate, the immediate
    static const struct {
        const char *name;
        bool immediate;
        int32_t value;
    } FORMS_SAID[SPUREF_HALT_FORM_COUNT] = {
        { "heq", false, 0 },  { "hgt", false, 0 },   { "hlgt", false, 0 },
        { "heqi", true, -1 }, { "heqi", true, 511 }, { "hgti", true, -1 },
        { "hgti", true, 0 },  { "hlgti", true, -1 }, { "hlgti", true, 1 },
    };
    if (passed == SPUREF_HALT_COUNT) {
        snprintf(out, out_size, "went past all %u halt instructions, none of whose conditions held",
                 SPUREF_HALT_COUNT);
        return true;
    }
    if (passed > SPUREF_HALT_COUNT) {
        snprintf(out, out_size, "said it went past %u halt instructions, of %u", (unsigned)passed,
                 SPUREF_HALT_COUNT);
        return false;
    }
    char operand[24];
    if (FORMS_SAID[HALTS[passed].form].immediate) {
        snprintf(operand, sizeof(operand), "%d", (int)FORMS_SAID[HALTS[passed].form].value);
    } else {
        snprintf(operand, sizeof(operand), "0x%08x", (unsigned)HALTS[passed].b);
    }
    snprintf(out, out_size,
             "went past %u of %u halt instructions and no further: %s of 0x%08x and %s, whose "
             "condition does not hold, was the next",
             (unsigned)passed, SPUREF_HALT_COUNT, FORMS_SAID[HALTS[passed].form].name,
             (unsigned)HALTS[passed].a, operand);
    return false;
}
