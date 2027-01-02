// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "compref.h"

#include <stdbool.h>
#include <string.h>

#include "cryptoref.h"

static uint16_t RdLe16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t RdLe32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t RdBe32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

// ---- Adler-32 (RFC 1950) --------------------------------------------------------------------

uint32_t CompAdler32(uint32_t init, const uint8_t *data, size_t len) {
    uint32_t s1 = init & 0xFFFFu;
    uint32_t s2 = (init >> 16) & 0xFFFFu;
    size_t i = 0;
    while (i < len) {
        size_t chunk = len - i;
        if (chunk > 5552u) {
            chunk = 5552u;
        }
        for (size_t k = 0; k < chunk; ++k) {
            s1 += data[i + k];
            s2 += s1;
        }
        s1 %= 65521u;
        s2 %= 65521u;
        i += chunk;
    }
    return (s2 << 16) | s1;
}

// ---- DEFLATE / zlib (RFC 1950 / RFC 1951) ---------------------------------------------------

typedef struct {
    const uint8_t *src;
    size_t len;
    size_t pos;
    uint32_t bitbuf;
    uint32_t bitcnt;
} DeflateBits;

static bool DbNeed(DeflateBits *b, uint32_t n) {
    while (b->bitcnt < n) {
        if (b->pos >= b->len) {
            return false;
        }
        b->bitbuf |= (uint32_t)b->src[b->pos++] << b->bitcnt;
        b->bitcnt += 8u;
    }
    return true;
}

static bool DbRead(DeflateBits *b, uint32_t n, uint32_t *out) {
    if (n == 0u) {
        *out = 0u;
        return true;
    }
    if (!DbNeed(b, n)) {
        return false;
    }
    *out = b->bitbuf & ((1u << n) - 1u);
    b->bitbuf >>= n;
    b->bitcnt -= n;
    return true;
}

typedef struct {
    uint16_t count[16];
    uint16_t symbol[288];
} HuffTable;

static bool HuffBuild(HuffTable *h, const uint8_t *lens, uint32_t nsym) {
    memset(h->count, 0, sizeof(h->count));
    for (uint32_t i = 0; i < nsym; ++i) {
        if (lens[i] > 15u) {
            return false;
        }
        h->count[lens[i]]++;
    }
    if (h->count[0] == nsym) {
        return true;
    }
    int32_t left = 1;
    for (uint32_t bits = 1; bits <= 15u; ++bits) {
        left <<= 1;
        left -= (int32_t)h->count[bits];
        if (left < 0) {
            return false;
        }
    }
    uint16_t offs[16];
    offs[1] = 0;
    for (uint32_t bits = 1; bits < 15u; ++bits) {
        offs[bits + 1u] = (uint16_t)(offs[bits] + h->count[bits]);
    }
    for (uint32_t sym = 0; sym < nsym; ++sym) {
        if (lens[sym] != 0u) {
            h->symbol[offs[lens[sym]]++] = (uint16_t)sym;
        }
    }
    return true;
}

static bool HuffDecode(DeflateBits *b, const HuffTable *h, uint32_t *sym) {
    uint32_t code = 0, first = 0, idx = 0;
    for (uint32_t len = 1; len <= 15u; ++len) {
        uint32_t bit = 0;
        if (!DbRead(b, 1u, &bit)) {
            return false;
        }
        code |= bit;
        const uint32_t count = h->count[len];
        if (code < first + count) {
            *sym = h->symbol[idx + (code - first)];
            return true;
        }
        idx += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return false;
}

static const uint16_t LEN_BASE[29] = {
    3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258,
};
static const uint8_t LEN_EXTRA[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
};
static const uint16_t DIST_BASE[30] = {
    1,    2,    3,    4,    5,    7,    9,    13,    17,    25,    33,    49,    65,    97,    129,
    193,  257,  385,  513,  769,  1025, 1537, 2049,  3073,  4097,  6145,  8193,  12289, 16385, 24577,
};
static const uint8_t DIST_EXTRA[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13,
};

static int32_t InflateHuff(DeflateBits *b, const HuffTable *lit, const HuffTable *dist,
                           uint8_t *dst, size_t dst_cap, size_t *out_pos) {
    for (;;) {
        uint32_t sym = 0;
        if (!HuffDecode(b, lit, &sym)) {
            return COMP_E_FORMAT;
        }
        if (sym < 256u) {
            if (*out_pos >= dst_cap) {
                return COMP_E_SPACE;
            }
            dst[(*out_pos)++] = (uint8_t)sym;
        } else if (sym == 256u) {
            return COMP_OK;
        } else {
            const uint32_t li = sym - 257u;
            if (li >= 29u) {
                return COMP_E_FORMAT;
            }
            uint32_t extra = 0;
            if (!DbRead(b, LEN_EXTRA[li], &extra)) {
                return COMP_E_FORMAT;
            }
            const uint32_t mlen = LEN_BASE[li] + extra;
            uint32_t dsym = 0;
            if (!HuffDecode(b, dist, &dsym) || dsym >= 30u) {
                return COMP_E_FORMAT;
            }
            uint32_t dextra = 0;
            if (!DbRead(b, DIST_EXTRA[dsym], &dextra)) {
                return COMP_E_FORMAT;
            }
            const uint32_t mdist = DIST_BASE[dsym] + dextra;
            if (mdist == 0u || mdist > *out_pos) {
                return COMP_E_FORMAT;
            }
            if (*out_pos + mlen > dst_cap) {
                return COMP_E_SPACE;
            }
            for (uint32_t k = 0; k < mlen; ++k) {
                dst[*out_pos] = dst[*out_pos - mdist];
                (*out_pos)++;
            }
        }
    }
}

int32_t CompZlibInflate(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (src_len < 6u) {
        return COMP_E_FORMAT;
    }
    const uint8_t cmf = src[0];
    const uint8_t flg = src[1];
    if ((cmf & 0x0Fu) != 8u || ((cmf >> 4) > 7u)) {
        return COMP_E_FORMAT;
    }
    if ((((uint32_t)cmf * 256u + flg) % 31u) != 0u) {
        return COMP_E_FORMAT;
    }
    if ((flg & 0x20u) != 0u) {
        return COMP_E_DICT;
    }

    DeflateBits b = {src + 2, src_len - 6u, 0, 0, 0};
    size_t out_pos = 0;
    uint32_t bfinal = 0;
    do {
        uint32_t btype = 0;
        if (!DbRead(&b, 1u, &bfinal) || !DbRead(&b, 2u, &btype)) {
            return COMP_E_FORMAT;
        }
        if (btype == 0u) {
            b.bitbuf = 0;
            b.bitcnt = 0;
            if (b.pos + 4u > b.len) {
                return COMP_E_FORMAT;
            }
            const uint16_t len = RdLe16(b.src + b.pos);
            const uint16_t nlen = RdLe16(b.src + b.pos + 2u);
            b.pos += 4u;
            if ((uint16_t)(len ^ 0xFFFFu) != nlen || b.pos + len > b.len) {
                return COMP_E_FORMAT;
            }
            if (out_pos + len > dst_cap) {
                return COMP_E_SPACE;
            }
            if (len > 0u) {
                memcpy(dst + out_pos, b.src + b.pos, len);
                b.pos += len;
                out_pos += len;
            }
        } else if (btype == 1u) {
            uint8_t lit_lens[288], dist_lens[32];
            for (int i = 0; i < 144; ++i) {
                lit_lens[i] = 8u;
            }
            for (int i = 144; i < 256; ++i) {
                lit_lens[i] = 9u;
            }
            for (int i = 256; i < 280; ++i) {
                lit_lens[i] = 7u;
            }
            for (int i = 280; i < 288; ++i) {
                lit_lens[i] = 8u;
            }
            memset(dist_lens, 5, sizeof(dist_lens));
            HuffTable lit, dist;
            HuffBuild(&lit, lit_lens, 288u);
            HuffBuild(&dist, dist_lens, 32u);
            const int32_t rc = InflateHuff(&b, &lit, &dist, dst, dst_cap, &out_pos);
            if (rc != COMP_OK) {
                return rc;
            }
        } else if (btype == 2u) {
            static const uint8_t CL_ORDER[19] = {
                16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
            };
            uint32_t hlit = 0, hdist = 0, hclen = 0;
            if (!DbRead(&b, 5u, &hlit) || !DbRead(&b, 5u, &hdist) || !DbRead(&b, 4u, &hclen)) {
                return COMP_E_FORMAT;
            }
            hlit += 257u;
            hdist += 1u;
            hclen += 4u;
            if (hlit > 286u || hdist > 30u) {
                return COMP_E_FORMAT;
            }
            uint8_t cl_lens[19];
            memset(cl_lens, 0, sizeof(cl_lens));
            for (uint32_t i = 0; i < hclen; ++i) {
                uint32_t v = 0;
                if (!DbRead(&b, 3u, &v)) {
                    return COMP_E_FORMAT;
                }
                cl_lens[CL_ORDER[i]] = (uint8_t)v;
            }
            HuffTable cl_tab;
            if (!HuffBuild(&cl_tab, cl_lens, 19u)) {
                return COMP_E_FORMAT;
            }
            uint8_t all_lens[320];
            uint32_t idx = 0;
            while (idx < hlit + hdist) {
                uint32_t sym = 0;
                if (!HuffDecode(&b, &cl_tab, &sym)) {
                    return COMP_E_FORMAT;
                }
                if (sym < 16u) {
                    all_lens[idx++] = (uint8_t)sym;
                } else {
                    uint32_t rep = 0, val = 0;
                    if (sym == 16u) {
                        if (idx == 0u || !DbRead(&b, 2u, &rep)) {
                            return COMP_E_FORMAT;
                        }
                        rep += 3u;
                        val = all_lens[idx - 1u];
                    } else if (sym == 17u) {
                        if (!DbRead(&b, 3u, &rep)) {
                            return COMP_E_FORMAT;
                        }
                        rep += 3u;
                    } else {
                        if (!DbRead(&b, 7u, &rep)) {
                            return COMP_E_FORMAT;
                        }
                        rep += 11u;
                    }
                    if (idx + rep > hlit + hdist) {
                        return COMP_E_FORMAT;
                    }
                    for (uint32_t r = 0; r < rep; ++r) {
                        all_lens[idx++] = (uint8_t)val;
                    }
                }
            }
            HuffTable lit, dist;
            if (!HuffBuild(&lit, all_lens, hlit) || !HuffBuild(&dist, all_lens + hlit, hdist)) {
                return COMP_E_FORMAT;
            }
            const int32_t rc = InflateHuff(&b, &lit, &dist, dst, dst_cap, &out_pos);
            if (rc != COMP_OK) {
                return rc;
            }
        } else {
            return COMP_E_FORMAT;
        }
    } while (bfinal == 0u);

    const uint32_t want_adler = RdBe32(src + src_len - 4u);
    const uint32_t got_adler = CompAdler32(1u, dst, out_pos);
    if (got_adler != want_adler) {
        return COMP_E_CHECK;
    }
    return (int32_t)out_pos;
}

typedef struct {
    uint8_t *dst;
    size_t cap;
    size_t pos;
    uint32_t bitbuf;
    uint32_t bitcnt;
    bool overflow;
} DeflateWriter;

static void DwPut(DeflateWriter *w, uint32_t val, uint32_t n) {
    w->bitbuf |= (val << w->bitcnt);
    w->bitcnt += n;
    while (w->bitcnt >= 8u) {
        if (w->pos >= w->cap) {
            w->overflow = true;
            w->bitcnt = 0;
            w->bitbuf = 0;
            return;
        }
        w->dst[w->pos++] = (uint8_t)(w->bitbuf & 0xFFu);
        w->bitbuf >>= 8;
        w->bitcnt -= 8u;
    }
}

static uint32_t BitRev(uint32_t v, uint32_t n) {
    uint32_t r = 0;
    for (uint32_t i = 0; i < n; ++i) {
        r = (r << 1) | ((v >> i) & 1u);
    }
    return r;
}

static void DwPutFixedLit(DeflateWriter *w, uint32_t sym) {
    if (sym <= 143u) {
        DwPut(w, BitRev(0x30u + sym, 8u), 8u);
    } else if (sym <= 255u) {
        DwPut(w, BitRev(0x190u + (sym - 144u), 9u), 9u);
    } else if (sym <= 279u) {
        DwPut(w, BitRev(sym - 256u, 7u), 7u);
    } else {
        DwPut(w, BitRev(0xC0u + (sym - 280u), 8u), 8u);
    }
}

size_t CompZlibDeflate(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (dst_cap < 8u) {
        return 0u;
    }
    dst[0] = 0x78u;
    dst[1] = 0x9Cu;
    DeflateWriter w = {dst + 2, dst_cap - 6u, 0, 0, 0, false};
    // Final fixed-Huffman block
    DwPut(&w, 1u, 1u);
    DwPut(&w, 1u, 2u);

    static int32_t head[4096];
    for (size_t i = 0; i < 4096u; ++i) {
        head[i] = -1;
    }

    size_t pos = 0;
    while (pos < src_len && !w.overflow) {
        uint32_t best_len = 0, best_dist = 0;
        if (pos + 3u <= src_len) {
            const uint32_t h =
                (((uint32_t)src[pos] << 4) ^ ((uint32_t)src[pos + 1] << 2) ^ src[pos + 2]) & 4095u;
            const int32_t prev = head[h];
            head[h] = (int32_t)pos;
            if (prev >= 0 && (pos - (size_t)prev) <= 32768u) {
                const size_t dist = pos - (size_t)prev;
                size_t mlen = 0;
                const size_t limit = (src_len - pos) < 258u ? (src_len - pos) : 258u;
                while (mlen < limit && src[(size_t)prev + mlen] == src[pos + mlen]) {
                    ++mlen;
                }
                if (mlen >= 3u) {
                    best_len = (uint32_t)mlen;
                    best_dist = (uint32_t)dist;
                }
            }
        }
        if (best_len >= 3u) {
            uint32_t li = 0;
            while (li + 1u < 29u && best_len >= LEN_BASE[li + 1u]) {
                ++li;
            }
            DwPutFixedLit(&w, 257u + li);
            if (LEN_EXTRA[li] > 0u) {
                DwPut(&w, best_len - LEN_BASE[li], LEN_EXTRA[li]);
            }
            uint32_t di = 0;
            while (di + 1u < 30u && best_dist >= DIST_BASE[di + 1u]) {
                ++di;
            }
            DwPut(&w, BitRev(di, 5u), 5u);
            if (DIST_EXTRA[di] > 0u) {
                DwPut(&w, best_dist - DIST_BASE[di], DIST_EXTRA[di]);
            }
            pos += best_len;
        } else {
            DwPutFixedLit(&w, src[pos++]);
        }
    }
    DwPutFixedLit(&w, 256u);
    if (w.bitcnt > 0u) {
        DwPut(&w, 0u, 8u - w.bitcnt);
    }
    if (w.overflow) {
        return 0u;
    }
    const uint32_t adler = CompAdler32(1u, src, src_len);
    const size_t out_end = 2u + w.pos;
    dst[out_end] = (uint8_t)(adler >> 24);
    dst[out_end + 1u] = (uint8_t)(adler >> 16);
    dst[out_end + 2u] = (uint8_t)(adler >> 8);
    dst[out_end + 3u] = (uint8_t)adler;
    return out_end + 4u;
}

// ---- LZ4 Block & Yaz0 -----------------------------------------------------------------------

int32_t CompLz4Decompress(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    size_t sp = 0, dp = 0;
    while (sp < src_len) {
        const uint8_t tok = src[sp++];
        size_t lit_len = (size_t)(tok >> 4);
        if (lit_len == 15u) {
            uint8_t b;
            do {
                if (sp >= src_len) {
                    return COMP_E_FORMAT;
                }
                b = src[sp++];
                lit_len += b;
            } while (b == 255u);
        }
        if (sp + lit_len > src_len) {
            return COMP_E_FORMAT;
        }
        if (dp + lit_len > dst_cap) {
            return COMP_E_SPACE;
        }
        if (lit_len > 0u) {
            memcpy(dst + dp, src + sp, lit_len);
            sp += lit_len;
            dp += lit_len;
        }
        if (sp == src_len) {
            break;
        }
        if (sp + 2u > src_len) {
            return COMP_E_FORMAT;
        }
        const uint16_t off = RdLe16(src + sp);
        sp += 2u;
        if (off == 0u || off > dp) {
            return COMP_E_FORMAT;
        }
        size_t mlen = (size_t)(tok & 0x0Fu) + 4u;
        if ((tok & 0x0Fu) == 15u) {
            uint8_t b;
            do {
                if (sp >= src_len) {
                    return COMP_E_FORMAT;
                }
                b = src[sp++];
                mlen += b;
            } while (b == 255u);
        }
        if (dp + mlen > dst_cap) {
            return COMP_E_SPACE;
        }
        for (size_t k = 0; k < mlen; ++k) {
            dst[dp] = dst[dp - off];
            ++dp;
        }
    }
    return (int32_t)dp;
}

int32_t CompYaz0Decompress(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (src_len < 16u || memcmp(src, "Yaz0", 4u) != 0) {
        return COMP_E_FORMAT;
    }
    const uint32_t out_size = RdBe32(src + 4u);
    if (out_size > dst_cap) {
        return COMP_E_SPACE;
    }
    size_t sp = 16u, dp = 0;
    uint8_t flags = 0;
    uint32_t valid = 0;
    while (dp < out_size) {
        if (valid == 0u) {
            if (sp >= src_len) {
                return COMP_E_FORMAT;
            }
            flags = src[sp++];
            valid = 8u;
        }
        if ((flags & 0x80u) != 0u) {
            if (sp >= src_len) {
                return COMP_E_FORMAT;
            }
            dst[dp++] = src[sp++];
        } else {
            if (sp + 2u > src_len) {
                return COMP_E_FORMAT;
            }
            const uint8_t b1 = src[sp++];
            const uint8_t b2 = src[sp++];
            const uint32_t dist = (((uint32_t)(b1 & 0x0Fu) << 8) | b2) + 1u;
            uint32_t len = (uint32_t)(b1 >> 4);
            if (len == 0u) {
                if (sp >= src_len) {
                    return COMP_E_FORMAT;
                }
                len = (uint32_t)src[sp++] + 0x12u;
            } else {
                len += 2u;
            }
            if (dist > dp || dp + len > out_size) {
                return COMP_E_FORMAT;
            }
            for (uint32_t k = 0; k < len; ++k) {
                dst[dp] = dst[dp - dist];
                ++dp;
            }
        }
        flags <<= 1;
        --valid;
    }
    return (int32_t)dp;
}

// ---- Zstandard (RFC 8878) -------------------------------------------------------------------

typedef struct {
    uint8_t sym;
    uint8_t nbits;
    uint16_t base;
} FseEntry;

typedef struct {
    uint8_t log;
    bool valid;
    FseEntry tab[512];
} FseTable;

static const int16_t ZSTD_LL_DEF[36] = {
    4, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 3, 2, 1, 1, 1, 1, 1, -1, -1, -1, -1,
};
static const int16_t ZSTD_OF_DEF[29] = {
    1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1,
};
static const int16_t ZSTD_ML_DEF[53] = {
    1, 4, 3, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, -1,
};

static const uint32_t ZSTD_LL_BASE[36] = {
    0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 18,
    20, 22, 24, 28, 32, 40, 48, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536,
};
static const uint8_t ZSTD_LL_BITS[36] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
    1, 1, 2, 2, 3, 3, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
};
static const uint32_t ZSTD_ML_BASE[53] = {
    3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
    25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 37, 39, 41, 43, 47, 51, 59, 67, 83, 99, 131,
    259, 515, 1027, 2051, 4099, 8195, 16387, 32771, 65539,
};
static const uint8_t ZSTD_ML_BITS[53] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 4, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
};

static bool FseBuildFromNorm(FseTable *t, const int16_t *norm, uint32_t nsym, uint8_t log) {
    if (log > 9u) {
        return false;
    }
    const uint32_t size = 1u << log;
    const uint32_t mask = size - 1u;
    const uint32_t step = (size >> 1) + (size >> 3) + 3u;
    uint16_t next[64];
    uint32_t high = size;
    for (uint32_t s = 0; s < nsym; ++s) {
        if (norm[s] == -1) {
            t->tab[--high].sym = (uint8_t)s;
            next[s] = 1u;
        } else if (norm[s] > 0) {
            next[s] = (uint16_t)norm[s];
        } else {
            next[s] = 0u;
        }
    }
    uint32_t pos = 0;
    for (uint32_t s = 0; s < nsym; ++s) {
        for (int16_t k = 0; k < norm[s]; ++k) {
            t->tab[pos].sym = (uint8_t)s;
            do {
                pos = (pos + step) & mask;
            } while (pos >= high);
        }
    }
    for (uint32_t i = 0; i < size; ++i) {
        const uint8_t sym = t->tab[i].sym;
        uint32_t st = next[sym]++;
        uint8_t nb = 0;
        while ((st << nb) < size) {
            ++nb;
        }
        t->tab[i].nbits = nb;
        t->tab[i].base = (uint16_t)((st << nb) - size);
    }
    t->log = log;
    t->valid = true;
    return true;
}

static void FseBuildRle(FseTable *t, uint8_t sym) {
    t->log = 0;
    t->valid = true;
    t->tab[0].sym = sym;
    t->tab[0].nbits = 0;
    t->tab[0].base = 0;
}

static bool FseReadTable(FseTable *t, const uint8_t *src, size_t len, size_t *pos, uint8_t max_log,
                         uint32_t max_sym) {
    if (*pos >= len) {
        return false;
    }
    uint64_t bitbuf = 0;
    uint32_t bitcnt = 0;
    size_t p = *pos;
    // Refill helper inline
    while (bitcnt <= 56u && p < len) {
        bitbuf |= (uint64_t)src[p++] << bitcnt;
        bitcnt += 8u;
    }
    if (bitcnt < 4u) {
        return false;
    }
    const uint8_t log = (uint8_t)((bitbuf & 0xFu) + 5u);
    bitbuf >>= 4;
    bitcnt -= 4u;
    if (log > max_log) {
        return false;
    }
    int16_t norm[64];
    memset(norm, 0, sizeof(norm));
    int32_t rem = (1 << log) + 1;
    uint32_t sym = 0;
    while (rem > 1 && sym <= max_sym) {
        while (bitcnt <= 56u && p < len) {
            bitbuf |= (uint64_t)src[p++] << bitcnt;
            bitcnt += 8u;
        }
        uint32_t bits = 0;
        {
            uint32_t v = (uint32_t)rem;
            while (v > 0u) {
                ++bits;
                v >>= 1;
            }
        }
        const uint32_t max_val = (1u << bits) - 1u;
        const uint32_t thresh = max_val - (uint32_t)rem;
        if (bitcnt < bits - 1u) {
            return false;
        }
        uint32_t small = (uint32_t)(bitbuf & ((1u << (bits - 1u)) - 1u));
        uint32_t val;
        if (small < thresh) {
            val = small;
            bitbuf >>= (bits - 1u);
            bitcnt -= (bits - 1u);
        } else {
            if (bitcnt < bits) {
                return false;
            }
            val = (uint32_t)(bitbuf & max_val);
            if (val >= (1u << (bits - 1u))) {
                val -= thresh;
            }
            bitbuf >>= bits;
            bitcnt -= bits;
        }
        const int16_t cnt = (int16_t)val - 1;
        norm[sym++] = cnt;
        rem -= (cnt < 0) ? 1 : cnt;
        if (cnt == 0) {
            for (;;) {
                while (bitcnt <= 56u && p < len) {
                    bitbuf |= (uint64_t)src[p++] << bitcnt;
                    bitcnt += 8u;
                }
                if (bitcnt < 2u) {
                    return false;
                }
                const uint32_t rep = (uint32_t)(bitbuf & 3u);
                bitbuf >>= 2;
                bitcnt -= 2u;
                sym += rep;
                if (rep != 3u) {
                    break;
                }
            }
        }
    }
    if (rem != 1) {
        return false;
    }
    const size_t unused_bytes = bitcnt / 8u;
    *pos = p - unused_bytes;
    return FseBuildFromNorm(t, norm, sym, log);
}

typedef struct {
    const uint8_t *buf;
    size_t bit_pos; // counts down from total bits to 0
} RevBits;

static bool RevBitsInit(RevBits *r, const uint8_t *buf, size_t len) {
    if (len == 0u || buf[len - 1u] == 0u) {
        return false;
    }
    uint8_t last = buf[len - 1u];
    uint32_t msb = 7u;
    while (((last >> msb) & 1u) == 0u) {
        --msb;
    }
    r->buf = buf;
    r->bit_pos = (len - 1u) * 8u + msb;
    return true;
}

static bool RevBitsRead(RevBits *r, uint32_t n, uint32_t *out) {
    if (n == 0u) {
        *out = 0u;
        return true;
    }
    if (n > r->bit_pos) {
        return false;
    }
    uint32_t v = 0;
    for (uint32_t i = 0; i < n; ++i) {
        --r->bit_pos;
        const uint32_t byte_i = (uint32_t)(r->bit_pos >> 3);
        const uint32_t bit_i = (uint32_t)(r->bit_pos & 7u);
        v = (v << 1) | ((r->buf[byte_i] >> bit_i) & 1u);
    }
    *out = v;
    return true;
}

int32_t CompZstdFrame(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                      size_t *used) {
    if (src_len < 4u) {
        return COMP_E_FORMAT;
    }
    const uint32_t magic = RdLe32(src);
    if ((magic & 0xFFFFFFF0u) == 0x184D2A50u) {
        if (src_len < 8u) {
            return COMP_E_FORMAT;
        }
        const uint32_t skip_len = RdLe32(src + 4u);
        if (8u + (size_t)skip_len > src_len) {
            return COMP_E_FORMAT;
        }
        if (used) {
            *used = 8u + (size_t)skip_len;
        }
        return 0;
    }
    if (magic != 0xFD2FB528u || src_len < 5u) {
        return COMP_E_FORMAT;
    }
    const uint8_t fhd = src[4];
    const uint8_t fcs_flag = (uint8_t)(fhd >> 6);
    const bool single_seg = (fhd & 0x20u) != 0u;
    const bool has_checksum = (fhd & 0x04u) != 0u;
    const uint8_t dict_flag = (uint8_t)(fhd & 0x03u);
    if ((fhd & 0x08u) != 0u) {
        return COMP_E_FORMAT;
    }
    if (dict_flag != 0u) {
        return COMP_E_DICT;
    }
    size_t pos = 5u;
    if (!single_seg) {
        if (pos >= src_len) {
            return COMP_E_FORMAT;
        }
        ++pos; // Window_Descriptor
    }
    static const size_t FCS_SIZES[4] = {0u, 2u, 4u, 8u};
    const size_t fcs_len = (fcs_flag == 0u && single_seg) ? 1u : FCS_SIZES[fcs_flag];
    if (pos + fcs_len > src_len) {
        return COMP_E_FORMAT;
    }
    pos += fcs_len;

    FseTable ll_tab, of_tab, ml_tab;
    ll_tab.valid = false;
    of_tab.valid = false;
    ml_tab.valid = false;
    uint32_t rep[3] = {1u, 4u, 8u};
    static uint8_t lit_buf[4096];

    size_t out_pos = 0;
    bool last_block = false;
    while (!last_block) {
        if (pos + 3u > src_len) {
            return COMP_E_FORMAT;
        }
        const uint32_t bh =
            (uint32_t)src[pos] | ((uint32_t)src[pos + 1u] << 8) | ((uint32_t)src[pos + 2u] << 16);
        pos += 3u;
        last_block = (bh & 1u) != 0u;
        const uint32_t btype = (bh >> 1) & 3u;
        const uint32_t bsize = bh >> 3;
        if (btype == 0u) {
            if (pos + bsize > src_len) {
                return COMP_E_FORMAT;
            }
            if (out_pos + bsize > dst_cap) {
                return COMP_E_SPACE;
            }
            if (bsize > 0u) {
                memcpy(dst + out_pos, src + pos, bsize);
                pos += bsize;
                out_pos += bsize;
            }
        } else if (btype == 1u) {
            if (pos >= src_len) {
                return COMP_E_FORMAT;
            }
            if (out_pos + bsize > dst_cap) {
                return COMP_E_SPACE;
            }
            memset(dst + out_pos, src[pos++], bsize);
            out_pos += bsize;
        } else if (btype == 2u) {
            if (pos + bsize > src_len) {
                return COMP_E_FORMAT;
            }
            const size_t blk_end = pos + bsize;
            // Literals section (raw or RLE supported here)
            if (pos >= blk_end) {
                return COMP_E_FORMAT;
            }
            const uint8_t lh0 = src[pos++];
            const uint8_t ltype = lh0 & 3u;
            const uint8_t lfmt = (lh0 >> 2) & 3u;
            if (ltype > 1u) {
                return COMP_E_FORMAT;
            }
            uint32_t lit_len = 0;
            if (lfmt == 0u || lfmt == 2u) {
                lit_len = lh0 >> 3;
            } else if (lfmt == 1u) {
                if (pos >= blk_end) {
                    return COMP_E_FORMAT;
                }
                lit_len = (uint32_t)(lh0 >> 4) | ((uint32_t)src[pos++] << 4);
            } else {
                if (pos + 2u > blk_end) {
                    return COMP_E_FORMAT;
                }
                lit_len = (uint32_t)(lh0 >> 4) | ((uint32_t)src[pos] << 4) |
                          ((uint32_t)src[pos + 1u] << 12);
                pos += 2u;
            }
            if (lit_len > sizeof(lit_buf)) {
                return COMP_E_SPACE;
            }
            if (ltype == 0u) {
                if (pos + lit_len > blk_end) {
                    return COMP_E_FORMAT;
                }
                memcpy(lit_buf, src + pos, lit_len);
                pos += lit_len;
            } else {
                if (pos >= blk_end) {
                    return COMP_E_FORMAT;
                }
                memset(lit_buf, src[pos++], lit_len);
            }
            // Sequences section
            if (pos >= blk_end) {
                return COMP_E_FORMAT;
            }
            uint32_t nseq = src[pos++];
            if (nseq >= 128u && nseq < 255u) {
                if (pos >= blk_end) {
                    return COMP_E_FORMAT;
                }
                nseq = ((nseq - 128u) << 8) + src[pos++];
            } else if (nseq == 255u) {
                if (pos + 2u > blk_end) {
                    return COMP_E_FORMAT;
                }
                nseq = RdLe16(src + pos) + 0x7F00u;
                pos += 2u;
            }
            size_t lit_pos = 0;
            if (nseq > 0u) {
                if (pos >= blk_end) {
                    return COMP_E_FORMAT;
                }
                const uint8_t modes = src[pos++];
                const uint8_t ll_m = (modes >> 6) & 3u;
                const uint8_t of_m = (modes >> 4) & 3u;
                const uint8_t ml_m = (modes >> 2) & 3u;
                if ((modes & 3u) != 0u) {
                    return COMP_E_FORMAT;
                }
                if (ll_m == 0u) {
                    FseBuildFromNorm(&ll_tab, ZSTD_LL_DEF, 36u, 6u);
                } else if (ll_m == 1u) {
                    if (pos >= blk_end) {
                        return COMP_E_FORMAT;
                    }
                    FseBuildRle(&ll_tab, src[pos++]);
                } else if (ll_m == 2u) {
                    if (!FseReadTable(&ll_tab, src, blk_end, &pos, 9u, 35u)) {
                        return COMP_E_FORMAT;
                    }
                } else if (!ll_tab.valid) {
                    return COMP_E_FORMAT;
                }

                if (of_m == 0u) {
                    FseBuildFromNorm(&of_tab, ZSTD_OF_DEF, 29u, 5u);
                } else if (of_m == 1u) {
                    if (pos >= blk_end) {
                        return COMP_E_FORMAT;
                    }
                    FseBuildRle(&of_tab, src[pos++]);
                } else if (of_m == 2u) {
                    if (!FseReadTable(&of_tab, src, blk_end, &pos, 8u, 31u)) {
                        return COMP_E_FORMAT;
                    }
                } else if (!of_tab.valid) {
                    return COMP_E_FORMAT;
                }

                if (ml_m == 0u) {
                    FseBuildFromNorm(&ml_tab, ZSTD_ML_DEF, 53u, 6u);
                } else if (ml_m == 1u) {
                    if (pos >= blk_end) {
                        return COMP_E_FORMAT;
                    }
                    FseBuildRle(&ml_tab, src[pos++]);
                } else if (ml_m == 2u) {
                    if (!FseReadTable(&ml_tab, src, blk_end, &pos, 9u, 52u)) {
                        return COMP_E_FORMAT;
                    }
                } else if (!ml_tab.valid) {
                    return COMP_E_FORMAT;
                }

                RevBits rb;
                if (!RevBitsInit(&rb, src + pos, blk_end - pos)) {
                    return COMP_E_FORMAT;
                }
                uint32_t ll_st = 0, of_st = 0, ml_st = 0;
                if (!RevBitsRead(&rb, ll_tab.log, &ll_st) ||
                    !RevBitsRead(&rb, of_tab.log, &of_st) ||
                    !RevBitsRead(&rb, ml_tab.log, &ml_st)) {
                    return COMP_E_FORMAT;
                }
                for (uint32_t s = 0; s < nseq; ++s) {
                    const FseEntry ll_e = ll_tab.tab[ll_st];
                    const FseEntry of_e = of_tab.tab[of_st];
                    const FseEntry ml_e = ml_tab.tab[ml_st];
                    if (ll_e.sym >= 36u || ml_e.sym >= 53u || of_e.sym > 31u) {
                        return COMP_E_FORMAT;
                    }
                    uint32_t of_extra = 0, ml_extra = 0, ll_extra = 0;
                    if (!RevBitsRead(&rb, of_e.sym, &of_extra) ||
                        !RevBitsRead(&rb, ZSTD_ML_BITS[ml_e.sym], &ml_extra) ||
                        !RevBitsRead(&rb, ZSTD_LL_BITS[ll_e.sym], &ll_extra)) {
                        return COMP_E_FORMAT;
                    }
                    const uint32_t ll = ZSTD_LL_BASE[ll_e.sym] + ll_extra;
                    const uint32_t ml = ZSTD_ML_BASE[ml_e.sym] + ml_extra;
                    const uint32_t ov = (1u << of_e.sym) + of_extra;
                    uint32_t offset;
                    if (ov > 3u) {
                        offset = ov - 3u;
                        rep[2] = rep[1];
                        rep[1] = rep[0];
                        rep[0] = offset;
                    } else {
                        uint32_t idx = (ll == 0u) ? ov : (ov - 1u);
                        if (idx == 0u) {
                            offset = rep[0];
                        } else if (idx == 1u) {
                            offset = rep[1];
                            rep[1] = rep[0];
                            rep[0] = offset;
                        } else if (idx == 2u) {
                            offset = rep[2];
                            rep[2] = rep[1];
                            rep[1] = rep[0];
                            rep[0] = offset;
                        } else {
                            if (rep[0] <= 1u) {
                                return COMP_E_FORMAT;
                            }
                            offset = rep[0] - 1u;
                            rep[2] = rep[1];
                            rep[1] = rep[0];
                            rep[0] = offset;
                        }
                    }
                    if (lit_pos + ll > lit_len) {
                        return COMP_E_FORMAT;
                    }
                    if (out_pos + ll > dst_cap) {
                        return COMP_E_SPACE;
                    }
                    if (ll > 0u) {
                        memcpy(dst + out_pos, lit_buf + lit_pos, ll);
                        lit_pos += ll;
                        out_pos += ll;
                    }
                    if (offset == 0u || offset > out_pos) {
                        return COMP_E_FORMAT;
                    }
                    if (out_pos + ml > dst_cap) {
                        return COMP_E_SPACE;
                    }
                    for (uint32_t k = 0; k < ml; ++k) {
                        dst[out_pos] = dst[out_pos - offset];
                        ++out_pos;
                    }
                    if (s + 1u < nseq) {
                        uint32_t nb = 0;
                        if (!RevBitsRead(&rb, ll_e.nbits, &nb)) {
                            return COMP_E_FORMAT;
                        }
                        ll_st = ll_e.base + nb;
                        if (!RevBitsRead(&rb, ml_e.nbits, &nb)) {
                            return COMP_E_FORMAT;
                        }
                        ml_st = ml_e.base + nb;
                        if (!RevBitsRead(&rb, of_e.nbits, &nb)) {
                            return COMP_E_FORMAT;
                        }
                        of_st = of_e.base + nb;
                    }
                }
            }
            const size_t tail = lit_len - lit_pos;
            if (out_pos + tail > dst_cap) {
                return COMP_E_SPACE;
            }
            if (tail > 0u) {
                memcpy(dst + out_pos, lit_buf + lit_pos, tail);
                out_pos += tail;
            }
            pos = blk_end;
        } else {
            return COMP_E_FORMAT;
        }
    }

    if (has_checksum) {
        if (pos + 4u > src_len) {
            return COMP_E_FORMAT;
        }
        const uint32_t want = RdLe32(src + pos);
        const uint32_t got = (uint32_t)(CryptoXxh64(dst, out_pos, 0u) & 0xFFFFFFFFu);
        pos += 4u;
        if (got != want) {
            return COMP_E_CHECK;
        }
    }
    if (used) {
        *used = pos;
    }
    return (int32_t)out_pos;
}

// ---- LZMA1 (7-Zip / xz .lzma) ---------------------------------------------------------------

typedef struct {
    const uint8_t *src;
    size_t len;
    size_t pos;
    uint32_t range;
    uint32_t code;
} LzmaRc;

static void RcNorm(LzmaRc *rc) {
    if (rc->range < 0x01000000u) {
        rc->range <<= 8;
        rc->code = (rc->code << 8) | (rc->pos < rc->len ? rc->src[rc->pos++] : 0u);
    }
}

static uint32_t RcBit(LzmaRc *rc, uint16_t *prob) {
    RcNorm(rc);
    const uint32_t bound = (rc->range >> 11) * (uint32_t)(*prob);
    if (rc->code < bound) {
        rc->range = bound;
        *prob = (uint16_t)(*prob + ((2048u - *prob) >> 5));
        return 0u;
    }
    rc->range -= bound;
    rc->code -= bound;
    *prob = (uint16_t)(*prob - (*prob >> 5));
    return 1u;
}

static uint32_t RcDirect(LzmaRc *rc, uint32_t n) {
    uint32_t res = 0;
    for (uint32_t i = 0; i < n; ++i) {
        RcNorm(rc);
        rc->range >>= 1;
        res <<= 1;
        if (rc->code >= rc->range) {
            rc->code -= rc->range;
            res |= 1u;
        }
    }
    return res;
}

static uint32_t RcTree(LzmaRc *rc, uint16_t *probs, uint32_t bits) {
    uint32_t m = 1u;
    for (uint32_t i = 0; i < bits; ++i) {
        m = (m << 1) | RcBit(rc, &probs[m]);
    }
    return m - (1u << bits);
}

static uint32_t RcTreeRev(LzmaRc *rc, uint16_t *probs, uint32_t bits) {
    uint32_t m = 1u, sym = 0u;
    for (uint32_t i = 0; i < bits; ++i) {
        const uint32_t b = RcBit(rc, &probs[m]);
        m = (m << 1) | b;
        sym |= (b << i);
    }
    return sym;
}

typedef struct {
    uint16_t choice;
    uint16_t choice2;
    uint16_t low[16][8];
    uint16_t mid[16][8];
    uint16_t high[256];
} LzmaLenDec;

static uint32_t LzmaDecodeLen(LzmaRc *rc, LzmaLenDec *ld, uint32_t pos_state) {
    if (RcBit(rc, &ld->choice) == 0u) {
        return RcTree(rc, ld->low[pos_state], 3u);
    }
    if (RcBit(rc, &ld->choice2) == 0u) {
        return 8u + RcTree(rc, ld->mid[pos_state], 3u);
    }
    return 16u + RcTree(rc, ld->high, 8u);
}

static struct {
    uint16_t is_match[12][16];
    uint16_t is_rep[12];
    uint16_t is_rep_g0[12];
    uint16_t is_rep_g1[12];
    uint16_t is_rep_g2[12];
    uint16_t is_rep0_long[12][16];
    uint16_t pos_slot[4][64];
    uint16_t spec_pos[115];
    uint16_t align[16];
    LzmaLenDec len_dec;
    LzmaLenDec rep_len_dec;
    uint16_t lit[8 * 0x300]; // supports lc + lp <= 3 (covers lc=3, lp=0)
} g_lzma;

static void LzmaInitProbs(uint16_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        p[i] = 1024u;
    }
}

int32_t CompLzmaDecodeRaw(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                          uint8_t lc, uint8_t lp, uint8_t pb) {
    if (src_len < 5u || src[0] != 0u || lc + lp > 3u || pb > 4u) {
        return COMP_E_FORMAT;
    }
    LzmaRc rc;
    rc.src = src;
    rc.len = src_len;
    rc.pos = 5u;
    rc.range = 0xFFFFFFFFu;
    rc.code = RdBe32(src + 1u);

    LzmaInitProbs(&g_lzma.is_match[0][0], 12u * 16u);
    LzmaInitProbs(g_lzma.is_rep, 12u);
    LzmaInitProbs(g_lzma.is_rep_g0, 12u);
    LzmaInitProbs(g_lzma.is_rep_g1, 12u);
    LzmaInitProbs(g_lzma.is_rep_g2, 12u);
    LzmaInitProbs(&g_lzma.is_rep0_long[0][0], 12u * 16u);
    LzmaInitProbs(&g_lzma.pos_slot[0][0], 4u * 64u);
    LzmaInitProbs(g_lzma.spec_pos, 115u);
    LzmaInitProbs(g_lzma.align, 16u);
    g_lzma.len_dec.choice = 1024u;
    g_lzma.len_dec.choice2 = 1024u;
    LzmaInitProbs(&g_lzma.len_dec.low[0][0], 16u * 8u);
    LzmaInitProbs(&g_lzma.len_dec.mid[0][0], 16u * 8u);
    LzmaInitProbs(g_lzma.len_dec.high, 256u);
    g_lzma.rep_len_dec.choice = 1024u;
    g_lzma.rep_len_dec.choice2 = 1024u;
    LzmaInitProbs(&g_lzma.rep_len_dec.low[0][0], 16u * 8u);
    LzmaInitProbs(&g_lzma.rep_len_dec.mid[0][0], 16u * 8u);
    LzmaInitProbs(g_lzma.rep_len_dec.high, 256u);
    LzmaInitProbs(g_lzma.lit, (size_t)(1u << (lc + lp)) * 0x300u);

    const uint32_t pb_mask = (1u << pb) - 1u;
    const uint32_t lp_mask = (1u << lp) - 1u;
    uint32_t state = 0u;
    uint32_t rep0 = 0u, rep1 = 0u, rep2 = 0u, rep3 = 0u;
    size_t out_pos = 0;

    while (out_pos < dst_cap) {
        const uint32_t pos_state = (uint32_t)out_pos & pb_mask;
        if (RcBit(&rc, &g_lzma.is_match[state][pos_state]) == 0u) {
            const uint8_t prev = out_pos > 0u ? dst[out_pos - 1u] : 0u;
            const uint32_t lit_state =
                (((uint32_t)out_pos & lp_mask) << lc) + (uint32_t)(prev >> (8u - lc));
            uint16_t *probs = g_lzma.lit + lit_state * 0x300u;
            uint32_t sym = 1u;
            if (state >= 7u) {
                if (rep0 + 1u > out_pos) {
                    return COMP_E_FORMAT;
                }
                uint32_t match_b = dst[out_pos - rep0 - 1u];
                do {
                    const uint32_t mbit = (match_b >> 7) & 1u;
                    match_b <<= 1;
                    const uint32_t bit = RcBit(&rc, &probs[((1u + mbit) << 8) + sym]);
                    sym = (sym << 1) | bit;
                    if (mbit != bit) {
                        break;
                    }
                } while (sym < 0x100u);
            }
            while (sym < 0x100u) {
                sym = (sym << 1) | RcBit(&rc, &probs[sym]);
            }
            dst[out_pos++] = (uint8_t)sym;
            state = state < 4u ? 0u : (state < 10u ? state - 3u : state - 6u);
        } else {
            uint32_t len;
            if (RcBit(&rc, &g_lzma.is_rep[state]) == 1u) {
                if (RcBit(&rc, &g_lzma.is_rep_g0[state]) == 0u) {
                    if (RcBit(&rc, &g_lzma.is_rep0_long[state][pos_state]) == 0u) {
                        if (rep0 + 1u > out_pos) {
                            return COMP_E_FORMAT;
                        }
                        dst[out_pos] = dst[out_pos - rep0 - 1u];
                        ++out_pos;
                        state = state < 7u ? 9u : 11u;
                        continue;
                    }
                } else {
                    uint32_t dist;
                    if (RcBit(&rc, &g_lzma.is_rep_g1[state]) == 0u) {
                        dist = rep1;
                    } else {
                        if (RcBit(&rc, &g_lzma.is_rep_g2[state]) == 0u) {
                            dist = rep2;
                        } else {
                            dist = rep3;
                            rep3 = rep2;
                        }
                        rep2 = rep1;
                    }
                    rep1 = rep0;
                    rep0 = dist;
                }
                len = LzmaDecodeLen(&rc, &g_lzma.rep_len_dec, pos_state) + 2u;
                state = state < 7u ? 8u : 11u;
            } else {
                rep3 = rep2;
                rep2 = rep1;
                rep1 = rep0;
                len = LzmaDecodeLen(&rc, &g_lzma.len_dec, pos_state) + 2u;
                state = state < 7u ? 7u : 10u;
                const uint32_t len_state = (len - 2u) < 4u ? (len - 2u) : 3u;
                const uint32_t slot = RcTree(&rc, g_lzma.pos_slot[len_state], 6u);
                if (slot < 4u) {
                    rep0 = slot;
                } else {
                    const uint32_t dbits = (slot >> 1) - 1u;
                    rep0 = (2u | (slot & 1u)) << dbits;
                    if (slot < 14u) {
                        rep0 += RcTreeRev(&rc, g_lzma.spec_pos + rep0 - slot, dbits);
                    } else {
                        rep0 += RcDirect(&rc, dbits - 4u) << 4;
                        rep0 += RcTreeRev(&rc, g_lzma.align, 4u);
                    }
                }
                if (rep0 == 0xFFFFFFFFu) {
                    break; // End-of-stream marker
                }
            }
            if (rep0 + 1u > out_pos || out_pos + len > dst_cap) {
                return COMP_E_FORMAT;
            }
            for (uint32_t k = 0; k < len; ++k) {
                dst[out_pos] = dst[out_pos - rep0 - 1u];
                ++out_pos;
            }
        }
    }
    return (int32_t)out_pos;
}

int32_t CompLzmaDecodeAlone(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (src_len < 18u || src[0] >= 225u) {
        return COMP_E_FORMAT;
    }
    uint8_t prop = src[0];
    const uint8_t lc = (uint8_t)(prop % 9u);
    prop /= 9u;
    const uint8_t lp = (uint8_t)(prop % 5u);
    const uint8_t pb = (uint8_t)(prop / 5u);
    return CompLzmaDecodeRaw(src + 13u, src_len - 13u, dst, dst_cap, lc, lp, pb);
}
