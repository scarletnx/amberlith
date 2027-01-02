// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../check.h"
#include "../cryptoref.h"
#include "../report.h"
#include "tests.h"

// Portable cryptographic and checksum reference checks: FIPS 180-4 SHA-256, NIST SP 800-38A
// AES-128-CTR, IEEE 1619 AES-128-XTS (little- and big-endian sector tweaks), NIST SP 800-38D
// AES-128/256-GCM (including tamper rejection), parametric CRC-8/16/32 families, and XXH64.

static const char *const SUITE = "reference";

static void DecodeHex(const char *hex, uint8_t *out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned hi = (unsigned)hex[2u * i];
        unsigned lo = (unsigned)hex[2u * i + 1u];
        hi = hi >= 'a' ? (hi - 'a' + 10u) : (hi >= 'A' ? (hi - 'A' + 10u) : (hi - '0'));
        lo = lo >= 'a' ? (lo - 'a' + 10u) : (lo >= 'A' ? (lo - 'A' + 10u) : (lo - '0'));
        out[i] = (uint8_t)((hi << 4) | lo);
    }
}

static void CheckSha256(void) {
    static const uint8_t MSG56[] =
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    uint8_t msg64[64];
    memset(msg64, 'a', sizeof(msg64));
    static const struct {
        const char *label;
        const uint8_t *data;
        size_t len;
        const char *hex;
    } CASES[] = {
        {"0 bytes", (const uint8_t *)"", 0u,
         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
        {"abc", (const uint8_t *)"abc", 3u,
         "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
        {"56 bytes", MSG56, 56u,
         "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"},
        {"64 a's", NULL, 64u,
         "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
    };
    static const size_t CHUNKS[] = {0u, 1u, 7u, 63u, 64u};

    uint32_t wrong = 0;
    for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); ++i) {
        const uint8_t *src = CASES[i].data ? CASES[i].data : msg64;
        uint8_t want[32], got[32];
        DecodeHex(CASES[i].hex, want, 32u);
        for (size_t c = 0; c < sizeof(CHUNKS) / sizeof(CHUNKS[0]); ++c) {
            CryptoSha256Ctx ctx;
            CryptoSha256Init(&ctx);
            const size_t step = CHUNKS[c];
            if (step == 0u) {
                CryptoSha256Update(&ctx, src, CASES[i].len);
            } else {
                for (size_t at = 0; at < CASES[i].len; at += step) {
                    const size_t n =
                        (CASES[i].len - at) < step ? (CASES[i].len - at) : step;
                    CryptoSha256Update(&ctx, src + at, n);
                }
            }
            CryptoSha256Final(&ctx, got);
            if (memcmp(got, want, 32u) != 0) {
                ++wrong;
            }
        }
    }
    CHECK_TRUE(SUITE, "crypto: SHA-256 FIPS 180-4 vectors whole and chunked", CHECK_NONE,
               wrong == 0u, "%u of 20 SHA-256 feedings differed", (unsigned)wrong);
}

static void CheckAesCtrAndXts(void) {
    uint8_t ctr_key[16], ctr_iv[16], ctr_pt[32], ctr_want[32], ctr_buf[32];
    DecodeHex("2b7e151628aed2a6abf7158809cf4f3c", ctr_key, 16u);
    DecodeHex("f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff", ctr_iv, 16u);
    DecodeHex("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51", ctr_pt, 32u);
    DecodeHex("874d6191b620e3261bef6864990db6ce9806f66b7970fdff8617187bb9fffdff", ctr_want, 32u);
    memcpy(ctr_buf, ctr_pt, 32u);
    CryptoAes128Ctr(ctr_key, ctr_iv, ctr_buf, 32u);
    const bool ctr_enc_ok = memcmp(ctr_buf, ctr_want, 32u) == 0;
    CryptoAes128Ctr(ctr_key, ctr_iv, ctr_buf, 32u);
    const bool ctr_dec_ok = memcmp(ctr_buf, ctr_pt, 32u) == 0;
    CHECK_TRUE(SUITE, "crypto: AES-128-CTR SP 800-38A F.5.1 encrypt and decrypt", CHECK_NONE,
               ctr_enc_ok && ctr_dec_ok, "enc=%d dec=%d", (int)ctr_enc_ok, (int)ctr_dec_ok);

    // IEEE 1619 vector 2 (little-endian tweak)
    uint8_t key[32], buf[0x400], want32[32], want_be[64];
    memset(key, 0x11, 16u);
    memset(key + 16, 0x22, 16u);
    memset(buf, 0x44, 32u);
    DecodeHex("c454185e6a16936e39334038acef838bfb186fff7480adc4289382ecd6d394f0", want32, 32u);
    const bool le_enc = CryptoAes128Xts(key, buf, 32u, 0x3333333333ull, 32u, false, false) &&
                        memcmp(buf, want32, 32u) == 0;
    const bool le_dec = CryptoAes128Xts(key, buf, 32u, 0x3333333333ull, 32u, false, true);
    bool le_plain = true;
    for (size_t i = 0; i < 32u; ++i) {
        if (buf[i] != 0x44u) {
            le_plain = false;
        }
    }
    CHECK_TRUE(SUITE, "crypto: AES-128-XTS IEEE 1619 vector 2 little-endian tweak", CHECK_NONE,
               le_enc && le_dec && le_plain, "enc=%d dec=%d plain=%d", (int)le_enc, (int)le_dec,
               (int)le_plain);

    // Big-endian sector tweak: sectors 5 and 6 of 0x200 bytes
    for (size_t i = 0; i < 32u; ++i) {
        key[i] = (uint8_t)i;
    }
    for (size_t i = 0; i < 0x400u; ++i) {
        buf[i] = (uint8_t)(i & 0xFFu);
    }
    DecodeHex("bb6282966bcde70df1f603e50a5a4ebab0a21ca2e4475ac002a5275b18f3ab69"
              "85887e76f59f011ac015da6e87514eb1bf7575660a5eb2ef0d710eba864d89b7",
              want_be, 64u);
    const bool be_enc = CryptoAes128Xts(key, buf, 0x400u, 5u, 0x200u, true, false) &&
                        memcmp(buf, want_be, 16u) == 0 &&
                        memcmp(buf + 0x1F0u, want_be + 16u, 16u) == 0 &&
                        memcmp(buf + 0x200u, want_be + 32u, 16u) == 0 &&
                        memcmp(buf + 0x3F0u, want_be + 48u, 16u) == 0;
    const bool be_dec = CryptoAes128Xts(key, buf, 0x400u, 5u, 0x200u, true, true);
    bool be_plain = true;
    for (size_t i = 0; i < 0x400u; ++i) {
        if (buf[i] != (uint8_t)(i & 0xFFu)) {
            be_plain = false;
        }
    }
    CHECK_TRUE(SUITE, "crypto: AES-128-XTS big-endian sector tweak sectors 5 and 6", CHECK_NONE,
               be_enc && be_dec && be_plain, "enc=%d dec=%d plain=%d", (int)be_enc, (int)be_dec,
               (int)be_plain);
}

static void CheckAesGcm(void) {
    static const struct {
        uint32_t key_bits;
        const char *key;
        const char *iv;
        size_t iv_len;
        const char *aad;
        size_t aad_len;
        const char *pt;
        const char *ct;
        size_t len;
        const char *tag;
    } VECS[] = {
        // TC1: AES-128, empty pt, empty aad
        {128u, "00000000000000000000000000000000", "000000000000000000000000", 12u, "", 0u, "", "",
         0u, "58e2fccefa7e3061367f1d57a4e7455a"},
        // TC2: AES-128, 16B zero pt
        {128u, "00000000000000000000000000000000", "000000000000000000000000", 12u, "", 0u,
         "00000000000000000000000000000000", "0388dace60b6a392f328c2b971b2fe78", 16u,
         "ab6e47d42cec13bdf53a67b21257bddf"},
        // TC3: AES-128, 64B pt
        {128u, "feffe9928665731c6d6a8f9467308308", "cafebabefacedbaddecaf888", 12u, "", 0u,
         "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
         "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255",
         "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e"
         "21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091473f5985",
         64u, "4d5c2af327cd64a62cf35abd2ba6fab4"},
        // TC4: AES-128, 60B pt + 20B aad
        {128u, "feffe9928665731c6d6a8f9467308308", "cafebabefacedbaddecaf888", 12u,
         "feedfacedeadbeeffeedfacedeadbeefabaddad2", 20u,
         "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
         "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39",
         "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e"
         "21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091",
         60u, "5bc94fbc3221a5db94fae95ae7121a47"},
        // TC5: AES-128, 8B non-96-bit IV + 60B pt + 20B aad
        {128u, "feffe9928665731c6d6a8f9467308308", "cafebabefacedbad", 8u,
         "feedfacedeadbeeffeedfacedeadbeefabaddad2", 20u,
         "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
         "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39",
         "61353b4c2806934a777ff51fa22a4755699b2a714fcdc6f83766e5f97b6c7423"
         "73806900e49f24b22b097544d4896b424989b5e1ebac0f07c23f4598",
         60u, "3612d2e79e3b0785561be14aaca2fccb"},
        // TC14: AES-256, 16B zero pt
        {256u, "0000000000000000000000000000000000000000000000000000000000000000",
         "000000000000000000000000", 12u, "", 0u, "00000000000000000000000000000000",
         "cea7403d4d606b6e074ec5d3baf39d18", 16u, "d0d1c8a799996bf0265b98b5d48ab919"},
        // TC15: AES-256, 64B pt
        {256u, "feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308",
         "cafebabefacedbaddecaf888", 12u, "", 0u,
         "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
         "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255",
         "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
         "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad",
         64u, "b094dac5d93471bdec1a502270e3cc6c"},
        // TC16: AES-256, 60B pt + 20B aad
        {256u, "feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308",
         "cafebabefacedbaddecaf888", 12u, "feedfacedeadbeeffeedfacedeadbeefabaddad2", 20u,
         "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
         "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39",
         "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
         "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662",
         60u, "76fc6ece0f4e1768cddf8853bb2d551b"},
    };

    uint32_t wrong = 0;
    for (size_t i = 0; i < sizeof(VECS) / sizeof(VECS[0]); ++i) {
        uint8_t key[32], iv[16], aad[32], pt[64], want_ct[64], want_tag[16], buf[64], tag[16];
        DecodeHex(VECS[i].key, key, VECS[i].key_bits / 8u);
        DecodeHex(VECS[i].iv, iv, VECS[i].iv_len);
        DecodeHex(VECS[i].aad, aad, VECS[i].aad_len);
        DecodeHex(VECS[i].pt, pt, VECS[i].len);
        DecodeHex(VECS[i].ct, want_ct, VECS[i].len);
        DecodeHex(VECS[i].tag, want_tag, 16u);
        if (VECS[i].len > 0u) {
            memcpy(buf, pt, VECS[i].len);
        }
        const bool enc = CryptoAesGcmEncrypt(key, VECS[i].key_bits, iv, VECS[i].iv_len, aad,
                                             VECS[i].aad_len, buf, VECS[i].len, tag);
        if (!enc || (VECS[i].len > 0u && memcmp(buf, want_ct, VECS[i].len) != 0) ||
            memcmp(tag, want_tag, 16u) != 0) {
            ++wrong;
            continue;
        }
        const bool dec = CryptoAesGcmDecrypt(key, VECS[i].key_bits, iv, VECS[i].iv_len, aad,
                                             VECS[i].aad_len, buf, VECS[i].len, tag);
        if (!dec || (VECS[i].len > 0u && memcmp(buf, pt, VECS[i].len) != 0)) {
            ++wrong;
        }
    }
    CHECK_TRUE(SUITE, "crypto: AES-128/256-GCM NIST SP 800-38D TC1..TC5 and TC14..TC16", CHECK_NONE,
               wrong == 0u, "%u of 8 GCM vectors failed", (unsigned)wrong);

    // 1-bit tamper rejection on ciphertext, AAD, and tag (must return false and zero output)
    uint8_t key[16], iv[12], aad[20], ct[60], tag[16], work[60];
    DecodeHex(VECS[3].key, key, 16u);
    DecodeHex(VECS[3].iv, iv, 12u);
    DecodeHex(VECS[3].aad, aad, 20u);
    DecodeHex(VECS[3].ct, ct, 60u);
    DecodeHex(VECS[3].tag, tag, 16u);

    uint8_t zeros[60];
    memset(zeros, 0, sizeof(zeros));

    memcpy(work, ct, 60u);
    work[7] ^= 0x01u;
    const bool rej_ct = !CryptoAesGcmDecrypt(key, 128u, iv, 12u, aad, 20u, work, 60u, tag) &&
                        memcmp(work, zeros, 60u) == 0;

    memcpy(work, ct, 60u);
    aad[3] ^= 0x01u;
    const bool rej_aad = !CryptoAesGcmDecrypt(key, 128u, iv, 12u, aad, 20u, work, 60u, tag) &&
                         memcmp(work, zeros, 60u) == 0;
    aad[3] ^= 0x01u;

    memcpy(work, ct, 60u);
    tag[15] ^= 0x01u;
    const bool rej_tag = !CryptoAesGcmDecrypt(key, 128u, iv, 12u, aad, 20u, work, 60u, tag) &&
                         memcmp(work, zeros, 60u) == 0;

    CHECK_TRUE(SUITE, "crypto: AES-GCM 1-bit tamper rejected and output zeroed", CHECK_NONE,
               rej_ct && rej_aad && rej_tag, "ct=%d aad=%d tag=%d", (int)rej_ct, (int)rej_aad,
               (int)rej_tag);
}

static void CheckCrcAndXxh64(void) {
    static const uint8_t CHECK9[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    static const struct {
        CryptoCrcSpec spec;
        uint32_t want9;
        uint32_t want0;
    } ROWS[] = {
        {{32u, true, 0xEDB88320u, 0xFFFFFFFFu, 0xFFFFFFFFu}, 0xCBF43926u, 0x00000000u}, // CRC-32
        {{32u, true, 0x82F63B78u, 0xFFFFFFFFu, 0xFFFFFFFFu}, 0xE3069283u, 0x00000000u}, // CRC-32C
        {{32u, false, 0x04C11DB7u, 0x00000000u, 0x00000000u}, 0x89A1897Fu, 0x00000000u}, // Ogg
        {{16u, false, 0x1021u, 0xFFFFu, 0x0000u}, 0x29B1u, 0xFFFFu}, // CCITT-FALSE
        {{16u, false, 0x1021u, 0x0000u, 0x0000u}, 0x31C3u, 0x0000u}, // XMODEM
        {{16u, true, 0x8408u, 0xFFFFu, 0xFFFFu}, 0x906Eu, 0x0000u},  // X-25
        {{16u, true, 0xA001u, 0x0000u, 0x0000u}, 0xBB3Du, 0x0000u},  // IBM
        {{16u, false, 0x8005u, 0x0000u, 0x0000u}, 0xFEE8u, 0x0000u}, // UMTS
        {{8u, false, 0x07u, 0x00u, 0x00u}, 0xF4u, 0x00u},            // SMBUS
        {{8u, false, 0x07u, 0x00u, 0x55u}, 0xA1u, 0x55u},            // ITU-T I.432.1
    };

    uint32_t wrong = 0;
    for (size_t i = 0; i < sizeof(ROWS) / sizeof(ROWS[0]); ++i) {
        const uint32_t whole = CryptoCrcCompute(&ROWS[i].spec, CHECK9, 9u);
        const uint32_t part1 = CryptoCrcCompute(&ROWS[i].spec, CHECK9, 4u);
        const uint32_t split = CryptoCrcUpdate(&ROWS[i].spec, part1, CHECK9 + 4, 5u);
        const uint32_t empty = CryptoCrcCompute(&ROWS[i].spec, CHECK9, 0u);
        if (whole != ROWS[i].want9 || split != ROWS[i].want9 || empty != ROWS[i].want0) {
            ++wrong;
        }
    }
    // CRC-16/MODBUS (custom seed 0xFFFF on IBM poly) and ISO-15693 trailing residual 0xF0B8
    const CryptoCrcSpec modbus = {16u, true, 0xA001u, 0xFFFFu, 0x0000u};
    const bool modbus_ok = CryptoCrcCompute(&modbus, CHECK9, 9u) == 0x4B37u;
    uint8_t frame11[11];
    memcpy(frame11, CHECK9, 9u);
    const uint32_t fcs = CryptoCrcCompute(&ROWS[5].spec, frame11, 9u);
    frame11[9] = (uint8_t)(fcs & 0xFFu);
    frame11[10] = (uint8_t)((fcs >> 8) & 0xFFu);
    const CryptoCrcSpec x25_raw = {16u, true, 0x8408u, 0xFFFFu, 0x0000u};
    const bool res_ok = CryptoCrcCompute(&x25_raw, frame11, 11u) == 0xF0B8u;
    CHECK_TRUE(SUITE, "crypto: CRC-8/16/32 check values, splits, empty, MODBUS and X-25 residual",
               CHECK_NONE, wrong == 0u && modbus_ok && res_ok, "wrong=%u modbus=%d res=%d",
               (unsigned)wrong, (int)modbus_ok, (int)res_ok);

    // XXH64: 0 bytes, "abc", and 100-byte stripe vector
    static const uint8_t X100[] =
        "line 0: the value is 0 and the next is 0\n"
        "line 1: the value is 919 and the next is 190\n"
        "line 2: the va";
    const uint64_t h0 = CryptoXxh64((const uint8_t *)"", 0u, 0u);
    const uint64_t h3 = CryptoXxh64((const uint8_t *)"abc", 3u, 0u);
    const uint64_t h100 = CryptoXxh64(X100, 100u, 0u);
    CHECK_TRUE(SUITE, "crypto: XXH64 of 0, 3 and 100 bytes", CHECK_NONE,
               h0 == 0xEF46DB3751D8E999ull && h3 == 0x44BC2CF5AD770999ull &&
                   h100 == 0x6525380034ABEF2Aull,
               "h0=%016llx h3=%016llx h100=%016llx", (unsigned long long)h0,
               (unsigned long long)h3, (unsigned long long)h100);
}

void RunReferenceCrypto(void) {
    CheckSha256();
    CheckAesCtrAndXts();
    CheckAesGcm();
    CheckCrcAndXxh64();
}
