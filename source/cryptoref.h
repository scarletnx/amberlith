// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_CRYPTOREF_H
#define AMBERLITH_CRYPTOREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// Incremental SHA-256 context (FIPS 180-4).
typedef struct {
    uint32_t h[8];
    uint64_t total;
    uint8_t buf[64];
    size_t used;
} CryptoSha256Ctx;

void CryptoSha256Init(CryptoSha256Ctx *ctx);
void CryptoSha256Update(CryptoSha256Ctx *ctx, const uint8_t *data, size_t len);
void CryptoSha256Final(CryptoSha256Ctx *ctx, uint8_t out[32]);
void CryptoSha256(const uint8_t *data, size_t len, uint8_t out[32]);

/// AES-128-CTR in place (NIST SP 800-38A F.5.1, big-endian 128-bit counter).
void CryptoAes128Ctr(const uint8_t key[16], const uint8_t iv[16], uint8_t *buf, size_t len);

/// AES-128-XTS in place (IEEE 1619) with little-endian or big-endian sector tweak.
/// @p len must be a multiple of 16 and @p sector_size a non-zero multiple of 16.
bool CryptoAes128Xts(const uint8_t key[32], uint8_t *buf, size_t len, uint64_t sector,
                     size_t sector_size, bool be_tweak, bool decrypt);

/// AES-GCM authenticated encryption in place (NIST SP 800-38D, @p key_bits 128 or 256).
bool CryptoAesGcmEncrypt(const uint8_t *key, uint32_t key_bits, const uint8_t *iv, size_t iv_len,
                         const uint8_t *aad, size_t aad_len, uint8_t *buf, size_t len,
                         uint8_t tag[16]);

/// AES-GCM authenticated decryption in place. Returns false and zeroes @p buf on tag mismatch.
bool CryptoAesGcmDecrypt(const uint8_t *key, uint32_t key_bits, const uint8_t *iv, size_t iv_len,
                         const uint8_t *aad, size_t aad_len, uint8_t *buf, size_t len,
                         const uint8_t tag[16]);

/// Parametric CRC specification covering 8-, 16- and 32-bit LSB/MSB polynomials.
typedef struct {
    uint8_t width;
    bool reflect;
    uint32_t poly;
    uint32_t init;
    uint32_t xorout;
} CryptoCrcSpec;

uint32_t CryptoCrcUpdate(const CryptoCrcSpec *spec, uint32_t crc, const uint8_t *data, size_t len);
uint32_t CryptoCrcCompute(const CryptoCrcSpec *spec, const uint8_t *data, size_t len);

/// XXH64 hash with @p seed (xxHash 64-bit specification).
uint64_t CryptoXxh64(const uint8_t *data, size_t len, uint64_t seed);

#endif
