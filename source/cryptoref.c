// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cryptoref.h"

#include <string.h>

// Portable C11 reference implementations for SHA-256 (FIPS 180-4), AES-128/256 (FIPS 197),
// AES-CTR (SP 800-38A), AES-XTS (IEEE 1619), AES-GCM (SP 800-38D), parametric CRC-8/16/32,
// and XXH64.

static uint32_t LoadBe32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void StoreBe32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint64_t LoadLe64(const uint8_t *p) {
    return (uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) |
           ((uint64_t)p[3] << 24) | ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) |
           ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
}

static uint32_t LoadLe32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void StoreBe64(uint8_t *p, uint64_t v) {
    StoreBe32(p, (uint32_t)(v >> 32));
    StoreBe32(p + 4, (uint32_t)v);
}

static uint64_t LoadBe64(const uint8_t *p) {
    return ((uint64_t)LoadBe32(p) << 32) | (uint64_t)LoadBe32(p + 4);
}

static uint32_t Rotr32(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32u - n));
}

static uint64_t Rotl64(uint64_t x, uint32_t n) {
    return (x << n) | (x >> (64u - n));
}

// ---- SHA-256 (FIPS 180-4) -------------------------------------------------------------------

static const uint32_t SHA256_K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u,
    0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu,
    0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu,
    0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
    0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u,
    0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u,
    0xc67178f2u,
};

static void Sha256Compress(uint32_t h[8], const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = LoadBe32(block + (size_t)i * 4u);
    }
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = Rotr32(w[i - 15], 7u) ^ Rotr32(w[i - 15], 18u) ^ (w[i - 15] >> 3);
        const uint32_t s1 = Rotr32(w[i - 2], 17u) ^ Rotr32(w[i - 2], 19u) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
        const uint32_t S1 = Rotr32(e, 6u) ^ Rotr32(e, 11u) ^ Rotr32(e, 25u);
        const uint32_t ch = (e & f) ^ ((~e) & g);
        const uint32_t t1 = hh + S1 + ch + SHA256_K[i] + w[i];
        const uint32_t S0 = Rotr32(a, 2u) ^ Rotr32(a, 13u) ^ Rotr32(a, 22u);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t t2 = S0 + maj;
        hh = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += hh;
}

void CryptoSha256Init(CryptoSha256Ctx *ctx) {
    ctx->h[0] = 0x6a09e667u;
    ctx->h[1] = 0xbb67ae85u;
    ctx->h[2] = 0x3c6ef372u;
    ctx->h[3] = 0xa54ff53au;
    ctx->h[4] = 0x510e527fu;
    ctx->h[5] = 0x9b05688cu;
    ctx->h[6] = 0x1f83d9abu;
    ctx->h[7] = 0x5be0cd19u;
    ctx->total = 0;
    ctx->used = 0;
}

void CryptoSha256Update(CryptoSha256Ctx *ctx, const uint8_t *data, size_t len) {
    ctx->total += (uint64_t)len;
    size_t off = 0;
    if (ctx->used > 0u) {
        const size_t take = 64u - ctx->used;
        const size_t n = len < take ? len : take;
        memcpy(ctx->buf + ctx->used, data, n);
        ctx->used += n;
        off += n;
        if (ctx->used == 64u) {
            Sha256Compress(ctx->h, ctx->buf);
            ctx->used = 0;
        }
    }
    while (off + 64u <= len) {
        Sha256Compress(ctx->h, data + off);
        off += 64u;
    }
    if (off < len) {
        const size_t rem = len - off;
        memcpy(ctx->buf, data + off, rem);
        ctx->used = rem;
    }
}

void CryptoSha256Final(CryptoSha256Ctx *ctx, uint8_t out[32]) {
    const uint64_t bits = ctx->total * 8u;
    ctx->buf[ctx->used++] = 0x80u;
    if (ctx->used > 56u) {
        memset(ctx->buf + ctx->used, 0, 64u - ctx->used);
        Sha256Compress(ctx->h, ctx->buf);
        ctx->used = 0;
    }
    memset(ctx->buf + ctx->used, 0, 56u - ctx->used);
    StoreBe64(ctx->buf + 56u, bits);
    Sha256Compress(ctx->h, ctx->buf);
    for (int i = 0; i < 8; ++i) {
        StoreBe32(out + (size_t)i * 4u, ctx->h[i]);
    }
}

void CryptoSha256(const uint8_t *data, size_t len, uint8_t out[32]) {
    CryptoSha256Ctx ctx;
    CryptoSha256Init(&ctx);
    CryptoSha256Update(&ctx, data, len);
    CryptoSha256Final(&ctx, out);
}

// ---- AES-128 / AES-256 (FIPS 197) -----------------------------------------------------------

static const uint8_t AES_SBOX[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
    0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
    0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
    0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
    0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
    0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
    0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
    0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
    0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
    0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
    0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
    0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16,
};

static const uint8_t AES_INV_SBOX[256] = {
    0x52, 0x09, 0x6a, 0xd5, 0x30, 0x36, 0xa5, 0x38, 0xbf, 0x40, 0xa3, 0x9e, 0x81, 0xf3, 0xd7, 0xfb,
    0x7c, 0xe3, 0x39, 0x82, 0x9b, 0x2f, 0xff, 0x87, 0x34, 0x8e, 0x43, 0x44, 0xc4, 0xde, 0xe9, 0xcb,
    0x54, 0x7b, 0x94, 0x32, 0xa6, 0xc2, 0x23, 0x3d, 0xee, 0x4c, 0x95, 0x0b, 0x42, 0xfa, 0xc3, 0x4e,
    0x08, 0x2e, 0xa1, 0x66, 0x28, 0xd9, 0x24, 0xb2, 0x76, 0x5b, 0xa2, 0x49, 0x6d, 0x8b, 0xd1, 0x25,
    0x72, 0xf8, 0xf6, 0x64, 0x86, 0x68, 0x98, 0x16, 0xd4, 0xa4, 0x5c, 0xcc, 0x5d, 0x65, 0xb6, 0x92,
    0x6c, 0x70, 0x48, 0x50, 0xfd, 0xed, 0xb9, 0xda, 0x5e, 0x15, 0x46, 0x57, 0xa7, 0x8d, 0x9d, 0x84,
    0x90, 0xd8, 0xab, 0x00, 0x8c, 0xbc, 0xd3, 0x0a, 0xf7, 0xe4, 0x58, 0x05, 0xb8, 0xb3, 0x45, 0x06,
    0xd0, 0x2c, 0x1e, 0x8f, 0xca, 0x3f, 0x0f, 0x02, 0xc1, 0xaf, 0xbd, 0x03, 0x01, 0x13, 0x8a, 0x6b,
    0x3a, 0x91, 0x11, 0x41, 0x4f, 0x67, 0xdc, 0xea, 0x97, 0xf2, 0xcf, 0xce, 0xf0, 0xb4, 0xe6, 0x73,
    0x96, 0xac, 0x74, 0x22, 0xe7, 0xad, 0x35, 0x85, 0xe2, 0xf9, 0x37, 0xe8, 0x1c, 0x75, 0xdf, 0x6e,
    0x47, 0xf1, 0x1a, 0x71, 0x1d, 0x29, 0xc5, 0x89, 0x6f, 0xb7, 0x62, 0x0e, 0xaa, 0x18, 0xbe, 0x1b,
    0xfc, 0x56, 0x3e, 0x4b, 0xc6, 0xd2, 0x79, 0x20, 0x9a, 0xdb, 0xc0, 0xfe, 0x78, 0xcd, 0x5a, 0xf4,
    0x1f, 0xdd, 0xa8, 0x33, 0x88, 0x07, 0xc7, 0x31, 0xb1, 0x12, 0x10, 0x59, 0x27, 0x80, 0xec, 0x5f,
    0x60, 0x51, 0x7f, 0xa9, 0x19, 0xb5, 0x4a, 0x0d, 0x2d, 0xe5, 0x7a, 0x9f, 0x93, 0xc9, 0x9c, 0xef,
    0xa0, 0xe0, 0x3b, 0x4d, 0xae, 0x2a, 0xf5, 0xb0, 0xc8, 0xeb, 0xbb, 0x3c, 0x83, 0x53, 0x99, 0x61,
    0x17, 0x2b, 0x04, 0x7e, 0xba, 0x77, 0xd6, 0x26, 0xe1, 0x69, 0x14, 0x63, 0x55, 0x21, 0x0c, 0x7d,
};

typedef struct {
    uint8_t rk[240];
    int rounds;
} AesKey;

static uint8_t Xtime(uint8_t x) {
    return (uint8_t)((x << 1) ^ ((x & 0x80u) ? 0x1bu : 0x00u));
}

static uint8_t GfMul(uint8_t a, uint8_t b) {
    uint8_t p = 0;
    for (int i = 0; i < 8; ++i) {
        if (b & 1u) {
            p ^= a;
        }
        a = Xtime(a);
        b >>= 1;
    }
    return p;
}

static bool AesKeyExpand(AesKey *k, const uint8_t *key, uint32_t key_bits) {
    int nk;
    if (key_bits == 128u) {
        nk = 4;
        k->rounds = 10;
    } else if (key_bits == 256u) {
        nk = 8;
        k->rounds = 14;
    } else {
        return false;
    }
    memcpy(k->rk, key, (size_t)nk * 4u);
    uint8_t rcon = 1;
    const int words = 4 * (k->rounds + 1);
    for (int i = nk; i < words; ++i) {
        uint8_t t[4];
        memcpy(t, k->rk + (size_t)(i - 1) * 4u, 4u);
        if (i % nk == 0) {
            const uint8_t tmp = t[0];
            t[0] = (uint8_t)(AES_SBOX[t[1]] ^ rcon);
            t[1] = AES_SBOX[t[2]];
            t[2] = AES_SBOX[t[3]];
            t[3] = AES_SBOX[tmp];
            rcon = Xtime(rcon);
        } else if (nk == 8 && (i % nk) == 4) {
            for (int j = 0; j < 4; ++j) {
                t[j] = AES_SBOX[t[j]];
            }
        }
        for (int j = 0; j < 4; ++j) {
            k->rk[(size_t)i * 4u + (size_t)j] =
                (uint8_t)(k->rk[(size_t)(i - nk) * 4u + (size_t)j] ^ t[j]);
        }
    }
    return true;
}

static void AesAddRoundKey(uint8_t s[16], const uint8_t *rk) {
    for (int i = 0; i < 16; ++i) {
        s[i] ^= rk[i];
    }
}

static void AesEncryptBlock(const AesKey *k, const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16];
    memcpy(s, in, 16u);
    AesAddRoundKey(s, k->rk);
    for (int r = 1; r <= k->rounds; ++r) {
        for (int i = 0; i < 16; ++i) {
            s[i] = AES_SBOX[s[i]];
        }
        // ShiftRows
        uint8_t t = s[1];
        s[1] = s[5];
        s[5] = s[9];
        s[9] = s[13];
        s[13] = t;
        t = s[2];
        s[2] = s[10];
        s[10] = t;
        t = s[6];
        s[6] = s[14];
        s[14] = t;
        t = s[15];
        s[15] = s[11];
        s[11] = s[7];
        s[7] = s[3];
        s[3] = t;
        if (r < k->rounds) {
            for (int c = 0; c < 4; ++c) {
                uint8_t *col = s + c * 4;
                const uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
                const uint8_t xr = (uint8_t)(a0 ^ a1 ^ a2 ^ a3);
                col[0] ^= (uint8_t)(xr ^ Xtime((uint8_t)(a0 ^ a1)));
                col[1] ^= (uint8_t)(xr ^ Xtime((uint8_t)(a1 ^ a2)));
                col[2] ^= (uint8_t)(xr ^ Xtime((uint8_t)(a2 ^ a3)));
                col[3] ^= (uint8_t)(xr ^ Xtime((uint8_t)(a3 ^ a0)));
            }
        }
        AesAddRoundKey(s, k->rk + (size_t)r * 16u);
    }
    memcpy(out, s, 16u);
}

static void AesDecryptBlock(const AesKey *k, const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16];
    memcpy(s, in, 16u);
    AesAddRoundKey(s, k->rk + (size_t)k->rounds * 16u);
    for (int r = k->rounds - 1; r >= 0; --r) {
        // InvShiftRows
        uint8_t t = s[13];
        s[13] = s[9];
        s[9] = s[5];
        s[5] = s[1];
        s[1] = t;
        t = s[2];
        s[2] = s[10];
        s[10] = t;
        t = s[6];
        s[6] = s[14];
        s[14] = t;
        t = s[3];
        s[3] = s[7];
        s[7] = s[11];
        s[11] = s[15];
        s[15] = t;
        for (int i = 0; i < 16; ++i) {
            s[i] = AES_INV_SBOX[s[i]];
        }
        AesAddRoundKey(s, k->rk + (size_t)r * 16u);
        if (r > 0) {
            for (int c = 0; c < 4; ++c) {
                uint8_t *col = s + c * 4;
                const uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
                col[0] = (uint8_t)(GfMul(a0, 14) ^ GfMul(a1, 11) ^ GfMul(a2, 13) ^ GfMul(a3, 9));
                col[1] = (uint8_t)(GfMul(a0, 9) ^ GfMul(a1, 14) ^ GfMul(a2, 11) ^ GfMul(a3, 13));
                col[2] = (uint8_t)(GfMul(a0, 13) ^ GfMul(a1, 9) ^ GfMul(a2, 14) ^ GfMul(a3, 11));
                col[3] = (uint8_t)(GfMul(a0, 11) ^ GfMul(a1, 13) ^ GfMul(a2, 9) ^ GfMul(a3, 14));
            }
        }
    }
    memcpy(out, s, 16u);
}

void CryptoAes128Ctr(const uint8_t key[16], const uint8_t iv[16], uint8_t *buf, size_t len) {
    AesKey k;
    AesKeyExpand(&k, key, 128u);
    uint8_t ctr[16];
    memcpy(ctr, iv, 16u);
    for (size_t off = 0; off < len; off += 16u) {
        uint8_t ks[16];
        AesEncryptBlock(&k, ctr, ks);
        const size_t n = (len - off) < 16u ? (len - off) : 16u;
        for (size_t i = 0; i < n; ++i) {
            buf[off + i] ^= ks[i];
        }
        for (int j = 15; j >= 0; --j) {
            if (++ctr[j] != 0u) {
                break;
            }
        }
    }
}

static void XtsMulAlpha(uint8_t t[16]) {
    uint8_t carry = 0;
    for (int i = 0; i < 16; ++i) {
        const uint8_t next = (uint8_t)((t[i] >> 7) & 1u);
        t[i] = (uint8_t)((t[i] << 1) | carry);
        carry = next;
    }
    if (carry) {
        t[0] ^= 0x87u;
    }
}

bool CryptoAes128Xts(const uint8_t key[32], uint8_t *buf, size_t len, uint64_t sector,
                     size_t sector_size, bool be_tweak, bool decrypt) {
    if ((len % 16u) != 0u || sector_size == 0u || (sector_size % 16u) != 0u) {
        return false;
    }
    AesKey k1, k2;
    AesKeyExpand(&k1, key, 128u);
    AesKeyExpand(&k2, key + 16, 128u);

    size_t off = 0;
    uint64_t sec = sector;
    while (off < len) {
        uint8_t tweak[16];
        memset(tweak, 0, 16u);
        if (be_tweak) {
            StoreBe64(tweak + 8, sec);
        } else {
            for (int i = 0; i < 8; ++i) {
                tweak[i] = (uint8_t)(sec >> (i * 8));
            }
        }
        AesEncryptBlock(&k2, tweak, tweak);
        const size_t chunk = (len - off) < sector_size ? (len - off) : sector_size;
        for (size_t b = 0; b < chunk; b += 16u) {
            uint8_t blk[16];
            for (int i = 0; i < 16; ++i) {
                blk[i] = (uint8_t)(buf[off + b + (size_t)i] ^ tweak[i]);
            }
            if (decrypt) {
                AesDecryptBlock(&k1, blk, blk);
            } else {
                AesEncryptBlock(&k1, blk, blk);
            }
            for (int i = 0; i < 16; ++i) {
                buf[off + b + (size_t)i] = (uint8_t)(blk[i] ^ tweak[i]);
            }
            XtsMulAlpha(tweak);
        }
        off += chunk;
        ++sec;
    }
    return true;
}

// ---- AES-GCM (NIST SP 800-38D) --------------------------------------------------------------

static void GhashMul(const uint8_t x[16], const uint8_t h[16], uint8_t out[16]) {
    uint64_t zh = 0, zl = 0;
    uint64_t vh = LoadBe64(h);
    uint64_t vl = LoadBe64(h + 8);
    for (int i = 0; i < 16; ++i) {
        for (int bit = 7; bit >= 0; --bit) {
            if ((x[i] >> bit) & 1u) {
                zh ^= vh;
                zl ^= vl;
            }
            const uint64_t lsb = vl & 1u;
            vl = (vl >> 1) | (vh << 63);
            vh >>= 1;
            if (lsb) {
                vh ^= 0xe100000000000000ull;
            }
        }
    }
    StoreBe64(out, zh);
    StoreBe64(out + 8, zl);
}

static void GhashUpdate(uint8_t y[16], const uint8_t h[16], const uint8_t *data, size_t len) {
    for (size_t off = 0; off < len; off += 16u) {
        const size_t n = (len - off) < 16u ? (len - off) : 16u;
        for (size_t i = 0; i < n; ++i) {
            y[i] ^= data[off + i];
        }
        GhashMul(y, h, y);
    }
}

static void GcmInc32(uint8_t ctr[16]) {
    const uint32_t v = LoadBe32(ctr + 12) + 1u;
    StoreBe32(ctr + 12, v);
}

static void GcmMakeJ0(const uint8_t h[16], const uint8_t *iv, size_t iv_len, uint8_t j0[16]) {
    memset(j0, 0, 16u);
    if (iv_len == 12u) {
        memcpy(j0, iv, 12u);
        j0[15] = 1u;
    } else {
        GhashUpdate(j0, h, iv, iv_len);
        uint8_t len_blk[16];
        memset(len_blk, 0, 16u);
        StoreBe64(len_blk + 8, (uint64_t)iv_len * 8u);
        GhashUpdate(j0, h, len_blk, 16u);
    }
}

static void GcmCtrCrypt(const AesKey *k, const uint8_t j0[16], uint8_t *buf, size_t len) {
    uint8_t ctr[16];
    memcpy(ctr, j0, 16u);
    for (size_t off = 0; off < len; off += 16u) {
        GcmInc32(ctr);
        uint8_t ks[16];
        AesEncryptBlock(k, ctr, ks);
        const size_t n = (len - off) < 16u ? (len - off) : 16u;
        for (size_t i = 0; i < n; ++i) {
            buf[off + i] ^= ks[i];
        }
    }
}

static void GcmComputeTag(const AesKey *k, const uint8_t h[16], const uint8_t j0[16],
                          const uint8_t *aad, size_t aad_len, const uint8_t *ct, size_t len,
                          uint8_t tag[16]) {
    uint8_t y[16];
    memset(y, 0, 16u);
    GhashUpdate(y, h, aad, aad_len);
    GhashUpdate(y, h, ct, len);
    uint8_t lens[16];
    StoreBe64(lens, (uint64_t)aad_len * 8u);
    StoreBe64(lens + 8, (uint64_t)len * 8u);
    GhashUpdate(y, h, lens, 16u);
    uint8_t s0[16];
    AesEncryptBlock(k, j0, s0);
    for (int i = 0; i < 16; ++i) {
        tag[i] = (uint8_t)(y[i] ^ s0[i]);
    }
}

bool CryptoAesGcmEncrypt(const uint8_t *key, uint32_t key_bits, const uint8_t *iv, size_t iv_len,
                         const uint8_t *aad, size_t aad_len, uint8_t *buf, size_t len,
                         uint8_t tag[16]) {
    AesKey k;
    if (!AesKeyExpand(&k, key, key_bits) || iv_len == 0u) {
        return false;
    }
    uint8_t h[16], j0[16];
    memset(h, 0, 16u);
    AesEncryptBlock(&k, h, h);
    GcmMakeJ0(h, iv, iv_len, j0);
    GcmCtrCrypt(&k, j0, buf, len);
    GcmComputeTag(&k, h, j0, aad, aad_len, buf, len, tag);
    return true;
}

bool CryptoAesGcmDecrypt(const uint8_t *key, uint32_t key_bits, const uint8_t *iv, size_t iv_len,
                         const uint8_t *aad, size_t aad_len, uint8_t *buf, size_t len,
                         const uint8_t tag[16]) {
    AesKey k;
    if (!AesKeyExpand(&k, key, key_bits) || iv_len == 0u) {
        return false;
    }
    uint8_t h[16], j0[16], expect[16];
    memset(h, 0, 16u);
    AesEncryptBlock(&k, h, h);
    GcmMakeJ0(h, iv, iv_len, j0);
    GcmComputeTag(&k, h, j0, aad, aad_len, buf, len, expect);
    uint8_t diff = 0;
    for (int i = 0; i < 16; ++i) {
        diff |= (uint8_t)(expect[i] ^ tag[i]);
    }
    if (diff != 0u) {
        if (len > 0u) {
            memset(buf, 0, len);
        }
        return false;
    }
    GcmCtrCrypt(&k, j0, buf, len);
    return true;
}

// ---- Parametric CRC-8 / CRC-16 / CRC-32 -----------------------------------------------------

static uint32_t CrcMask(uint8_t width) {
    return width >= 32u ? 0xFFFFFFFFu : ((1u << width) - 1u);
}

uint32_t CryptoCrcUpdate(const CryptoCrcSpec *spec, uint32_t crc, const uint8_t *data, size_t len) {
    const uint32_t mask = CrcMask(spec->width);
    uint32_t reg = (crc ^ spec->xorout) & mask;
    if (spec->reflect) {
        for (size_t i = 0; i < len; ++i) {
            reg ^= (uint32_t)data[i];
            for (int b = 0; b < 8; ++b) {
                reg = (reg & 1u) ? ((reg >> 1) ^ spec->poly) : (reg >> 1);
            }
        }
    } else {
        const uint32_t top = 1u << (spec->width - 1u);
        const uint32_t shift = (uint32_t)(spec->width - 8u);
        for (size_t i = 0; i < len; ++i) {
            reg ^= ((uint32_t)data[i] << shift);
            for (int b = 0; b < 8; ++b) {
                reg = (reg & top) ? (((reg << 1) ^ spec->poly) & mask) : ((reg << 1) & mask);
            }
        }
    }
    return (reg ^ spec->xorout) & mask;
}

uint32_t CryptoCrcCompute(const CryptoCrcSpec *spec, const uint8_t *data, size_t len) {
    const uint32_t start = (spec->init ^ spec->xorout) & CrcMask(spec->width);
    return CryptoCrcUpdate(spec, start, data, len);
}

// ---- XXH64 ----------------------------------------------------------------------------------

static const uint64_t XXH64_P1 = 0x9E3779B185EBCA87ull;
static const uint64_t XXH64_P2 = 0xC2B2AE3D27D4EB4Full;
static const uint64_t XXH64_P3 = 0x165667B19E3779F9ull;
static const uint64_t XXH64_P4 = 0x85EBCA77C2B2AE63ull;
static const uint64_t XXH64_P5 = 0x27D4EB2F165667C5ull;

static uint64_t Xxh64Round(uint64_t acc, uint64_t input) {
    acc += input * XXH64_P2;
    acc = Rotl64(acc, 31u);
    acc *= XXH64_P1;
    return acc;
}

static uint64_t Xxh64MergeRound(uint64_t acc, uint64_t val) {
    val = Xxh64Round(0, val);
    acc ^= val;
    acc = acc * XXH64_P1 + XXH64_P4;
    return acc;
}

uint64_t CryptoXxh64(const uint8_t *data, size_t len, uint64_t seed) {
    uint64_t h;
    size_t off = 0;
    if (len >= 32u) {
        uint64_t v1 = seed + XXH64_P1 + XXH64_P2;
        uint64_t v2 = seed + XXH64_P2;
        uint64_t v3 = seed;
        uint64_t v4 = seed - XXH64_P1;
        while (off + 32u <= len) {
            v1 = Xxh64Round(v1, LoadLe64(data + off));
            v2 = Xxh64Round(v2, LoadLe64(data + off + 8u));
            v3 = Xxh64Round(v3, LoadLe64(data + off + 16u));
            v4 = Xxh64Round(v4, LoadLe64(data + off + 24u));
            off += 32u;
        }
        h = Rotl64(v1, 1u) + Rotl64(v2, 7u) + Rotl64(v3, 12u) + Rotl64(v4, 18u);
        h = Xxh64MergeRound(h, v1);
        h = Xxh64MergeRound(h, v2);
        h = Xxh64MergeRound(h, v3);
        h = Xxh64MergeRound(h, v4);
    } else {
        h = seed + XXH64_P5;
    }
    h += (uint64_t)len;
    while (off + 8u <= len) {
        const uint64_t k1 = Xxh64Round(0, LoadLe64(data + off));
        h ^= k1;
        h = Rotl64(h, 27u) * XXH64_P1 + XXH64_P4;
        off += 8u;
    }
    if (off + 4u <= len) {
        h ^= (uint64_t)LoadLe32(data + off) * XXH64_P1;
        h = Rotl64(h, 23u) * XXH64_P2 + XXH64_P3;
        off += 4u;
    }
    while (off < len) {
        h ^= (uint64_t)data[off] * XXH64_P5;
        h = Rotl64(h, 11u) * XXH64_P1;
        ++off;
    }
    h ^= h >> 33;
    h *= XXH64_P2;
    h ^= h >> 29;
    h *= XXH64_P3;
    h ^= h >> 32;
    return h;
}
