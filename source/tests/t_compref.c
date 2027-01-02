// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../compref.h"
#include "../cryptoref.h"
#include "../report.h"
#include "tests.h"

// Portable compression reference checks: RFC 1950 Adler-32, RFC 1950/1951 zlib DEFLATE/inflate
// (round-trips, 20000-byte distance, guard-byte overflow safety, checksum refusal), LZ4 block,
// Yaz0, RFC 8878 Zstandard (valid frames, skippable frames, and format/checksum/dict refusals),
// and LZMA1 standalone + raw stream against real xz output.

static const char *const SUITE = "reference";

static struct {
    uint8_t src[40064];
    uint8_t zbuf[44000];
    uint8_t dst[40128];
} g_comp;

static void DecodeHex(const char *hex, uint8_t *out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned hi = (unsigned)hex[2u * i];
        unsigned lo = (unsigned)hex[2u * i + 1u];
        hi = hi >= 'a' ? (hi - 'a' + 10u) : (hi >= 'A' ? (hi - 'A' + 10u) : (hi - '0'));
        lo = lo >= 'a' ? (lo - 'a' + 10u) : (lo >= 'A' ? (lo - 'A' + 10u) : (lo - '0'));
        out[i] = (uint8_t)((hi << 4) | lo);
    }
}

static void FillXorshift(uint8_t *dst, size_t n) {
    uint32_t x = 2463534242u;
    for (size_t i = 0; i < n; ++i) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        dst[i] = (uint8_t)(x & 0xFFu);
    }
}

static void CheckAdler32(void) {
    const uint32_t a0 = CompAdler32(1u, (const uint8_t *)"", 0u);
    const uint32_t aw = CompAdler32(1u, (const uint8_t *)"Wikipedia", 9u);
    const uint32_t a9 = CompAdler32(1u, (const uint8_t *)"123456789", 9u);
    const uint32_t a9_split =
        CompAdler32(CompAdler32(1u, (const uint8_t *)"1234", 4u), (const uint8_t *)"56789", 5u);
    memset(g_comp.src, 0xFF, 5553u);
    const uint32_t a_ff = CompAdler32(1u, g_comp.src, 5553u);
    // Verified against zlib.adler32(b'\xff' * 5553) == 0x8E299C8B
    CHECK_TRUE(SUITE, "comp: Adler-32 RFC 1950 vectors, split and 5553-byte 0xFF boundary",
               CHECK_NONE,
               a0 == 0x00000001u && aw == 0x11E60398u && a9 == 0x091E01DEu && a9_split == a9 &&
                   a_ff == 0x8E299C8Bu,
               "a0=%08x aw=%08x a9=%08x ff=%08x", (unsigned)a0, (unsigned)aw, (unsigned)a9, (unsigned)a_ff);
}

static void CheckZlib(void) {
    bool ok = true;
    // 0 bytes, 1 byte, 3000-byte mod-7 pattern, 4096 xorshift, 20000 xorshift repeated twice
    const size_t z0 = CompZlibDeflate(g_comp.src, 0u, g_comp.zbuf, 64u);
    ok = ok && z0 > 0u && CompZlibInflate(g_comp.zbuf, z0, g_comp.dst, 64u) == 0;

    g_comp.src[0] = 'A';
    const size_t z1 = CompZlibDeflate(g_comp.src, 1u, g_comp.zbuf, 64u);
    ok = ok && z1 > 0u && CompZlibInflate(g_comp.zbuf, z1, g_comp.dst, 64u) == 1 &&
         g_comp.dst[0] == 'A';

    for (size_t i = 0; i < 3000u; ++i) {
        g_comp.src[i] = (uint8_t)(i % 7u);
    }
    const size_t z3k = CompZlibDeflate(g_comp.src, 3000u, g_comp.zbuf, 3000u);
    ok = ok && z3k > 0u && CompZlibInflate(g_comp.zbuf, z3k, g_comp.dst, 3000u) == 3000 &&
         memcmp(g_comp.src, g_comp.dst, 3000u) == 0;

    FillXorshift(g_comp.src, 20000u);
    memcpy(g_comp.src + 20000u, g_comp.src, 20000u);
    const size_t z40k = CompZlibDeflate(g_comp.src, 40000u, g_comp.zbuf, sizeof(g_comp.zbuf));
    ok = ok && z40k > 0u && CompZlibInflate(g_comp.zbuf, z40k, g_comp.dst, 40000u) == 40000 &&
         memcmp(g_comp.src, g_comp.dst, 40000u) == 0;

    // Room too small on deflate -> 0
    const size_t z_small = CompZlibDeflate(g_comp.src, 4096u, g_comp.zbuf, 10u);
    ok = ok && z_small == 0u;

    CHECK_TRUE(SUITE, "comp: zlib DEFLATE/inflate round-trips (0B, 1B, mod-7, 20000B distance)",
               CHECK_NONE, ok, "zlib round-trip check failed");

    // Guard-byte safety on short output room + corrupted Adler-32 refusal
    for (size_t i = 0; i < 8000u; ++i) {
        g_comp.src[i] = (uint8_t)(i % 7u);
    }
    FillXorshift(g_comp.src + 7800u, 200u);
    const size_t zs = CompZlibDeflate(g_comp.src, 8000u, g_comp.zbuf, sizeof(g_comp.zbuf));
    bool guard_ok = zs > 0u;
    for (size_t j = 0; j < 20u && guard_ok; ++j) {
        const size_t room = 7800u - j * 16u;
        memset(g_comp.dst + room, 0xA5, 64u);
        if (CompZlibInflate(g_comp.zbuf, zs, g_comp.dst, room) != COMP_E_SPACE) {
            guard_ok = false;
        }
        for (size_t k = 0; k < 64u; ++k) {
            if (g_comp.dst[room + k] != 0xA5u) {
                guard_ok = false;
            }
        }
    }
    if (zs > 0u) {
        g_comp.zbuf[zs - 1u] ^= 0x01u;
    }
    const bool bad_chk = CompZlibInflate(g_comp.zbuf, zs, g_comp.dst, 8000u) == COMP_E_CHECK;
    CHECK_TRUE(SUITE, "comp: zlib short-room guard preservation and bad Adler-32 refusal",
               CHECK_NONE, guard_ok && bad_chk, "guard=%d bad_chk=%d", (int)guard_ok, (int)bad_chk);
}

static void CheckLz4AndYaz0(void) {
    // LZ4 block: 4 literals "ABCD", match offset=2 len=8 (4+4 -> "CDCDCDCD"), 1 trailing literal 'Z'
    static const uint8_t LZ4_BLK[] = {0x44, 'A', 'B', 'C', 'D', 0x02, 0x00, 0x10, 'Z'};
    uint8_t out[32];
    const int32_t lz4_n = CompLz4Decompress(LZ4_BLK, sizeof(LZ4_BLK), out, sizeof(out));
    const bool lz4_ok = lz4_n == 13 && memcmp(out, "ABCDCDCDCDCDZ", 13u) == 0;
    const bool lz4_rej =
        CompLz4Decompress(LZ4_BLK, sizeof(LZ4_BLK), out, 12u) == COMP_E_SPACE &&
        CompLz4Decompress(LZ4_BLK, 6u, out, sizeof(out)) == COMP_E_FORMAT;

    // Yaz0: 25 bytes = "ABC" + overlapping repeat dist=1 len=22 (extended 3-byte code: 0x00,0x00,0x04 -> 0x12+4=22)
    static const uint8_t YAZ0_BLK[] = {
        'Y', 'a', 'z', '0', 0x00, 0x00, 0x00, 25u, 0, 0, 0, 0, 0, 0, 0, 0,
        0xE0, 'A', 'B', 'C', 0x00, 0x00, 0x04,
    };
    const int32_t yaz_n = CompYaz0Decompress(YAZ0_BLK, sizeof(YAZ0_BLK), out, sizeof(out));
    bool yaz_ok = yaz_n == 25 && out[0] == 'A' && out[1] == 'B';
    for (int i = 2; i < 25; ++i) {
        if (out[i] != 'C') {
            yaz_ok = false;
        }
    }
    uint8_t bad_yaz[16];
    memcpy(bad_yaz, YAZ0_BLK, 16u);
    bad_yaz[0] = 'X';
    const bool yaz_rej = CompYaz0Decompress(bad_yaz, 16u, out, sizeof(out)) == COMP_E_FORMAT &&
                         CompYaz0Decompress(YAZ0_BLK, sizeof(YAZ0_BLK), out, 24u) == COMP_E_SPACE;

    CHECK_TRUE(SUITE, "comp: LZ4 block and Yaz0 overlapping matches and refusals", CHECK_NONE,
               lz4_ok && lz4_rej && yaz_ok && yaz_rej, "lz4=%d/%d yaz=%d/%d", (int)lz4_ok,
               (int)lz4_rej, (int)yaz_ok, (int)yaz_rej);
}

static void CheckZstd(void) {
    static const struct {
        const char *hex;
        size_t in_len;
        int32_t out_len;
        const char *sha256;
    } GOOD[] = {
        // *zv0*: raw block + checksum ("abc")
        {"28b52ffd2403190000616263990977ad", 16u, 3,
         "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
        // *zv1*: raw literals, predefined and RLE tables
        {"28b52ffd60b60c7d00002041414241031000f04ab43b3b1f0b", 25u, 3510,
         "1fbe4155ca931ead5260ad63a73bffe00f7efe4c56744b52af86eabb4e4ef2b4"},
        // *zv2*: raw literals, predefined tables + checksum
        {"28b52ffd64b60c7d00001041420300f1c4830a8076b4f3011b08361592", 29u, 3510,
         "1fbe4155ca931ead5260ad63a73bffe00f7efe4c56744b52af86eabb4e4ef2b4"},
        // *zv8*: RLE tables then repeat tables
        {"28b52ffd200e5c00002061626364015404020007450000207778797a01fc07", 31u, 14,
         "afdc35c0c91f89d9b137ab216769b7d7fc1ca0a274e23c182d8faab25024b2d2"},
        // *zv-off-start*: 5 literals + match of 3 from output start
        {"28b52ffd2008650000284142434445015405030008", 21u, 8,
         "00f1a2e44fc1479a2a1c82d65c86fb5118b1c05e064dbd04248cf849398a08f6"},
    };
    uint32_t wrong = 0;
    for (size_t i = 0; i < sizeof(GOOD) / sizeof(GOOD[0]); ++i) {
        uint8_t in[64], want[32], got[32];
        DecodeHex(GOOD[i].hex, in, GOOD[i].in_len);
        DecodeHex(GOOD[i].sha256, want, 32u);
        size_t used = 0;
        const int32_t n = CompZstdFrame(in, GOOD[i].in_len, g_comp.dst, sizeof(g_comp.dst), &used);
        if (n != GOOD[i].out_len || used != GOOD[i].in_len) {
            ++wrong;
            continue;
        }
        CryptoSha256(g_comp.dst, (size_t)n, got);
        if (memcmp(got, want, 32u) != 0) {
            ++wrong;
        }
    }
    // Skippable frame
    uint8_t skip[12];
    DecodeHex("502a4d1804000000deadbeef", skip, 12u);
    size_t skip_used = 0;
    const bool skip_ok = CompZstdFrame(skip, 12u, g_comp.dst, 64u, &skip_used) == 0 &&
                         skip_used == 12u;

    CHECK_TRUE(SUITE, "comp: Zstandard frames (raw, predefined, RLE, repeat, skippable) match SHA-256",
               CHECK_NONE, wrong == 0u && skip_ok, "wrong=%u skip=%d", (unsigned)wrong,
               (int)skip_ok);

    // Refusals: accuracy log 20, match before start, bad checksum, dictionary, truncated seq/rle
    static const struct {
        const char *hex;
        size_t len;
        int32_t code;
    } BAD[] = {
        {"28b52ffd200885000028414243444501940fffffffff030008", 25u, COMP_E_FORMAT},
        {"28b52ffd2008650000284142434445015405030009", 21u, COMP_E_FORMAT},
        {"28b52ffd2403190000616263990977ac", 16u, COMP_E_CHECK},
        {"28b52ffd2101190000616263990977ad", 16u, COMP_E_DICT},
        {"28b52ffd20011500000861", 11u, COMP_E_FORMAT},
        {"28b52ffd20010d000009", 10u, COMP_E_FORMAT},
    };
    uint32_t bad_wrong = 0;
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); ++i) {
        uint8_t in[64];
        DecodeHex(BAD[i].hex, in, BAD[i].len);
        const int32_t rc = CompZstdFrame(in, BAD[i].len, g_comp.dst, 4096u, NULL);
        if (rc != BAD[i].code) {
            ++bad_wrong;
        }
    }
    CHECK_TRUE(SUITE, "comp: Zstandard refusals (bad log, OOB match, checksum, dict, truncated)",
               CHECK_NONE, bad_wrong == 0u, "%u of 6 Zstd refusals differed", (unsigned)bad_wrong);
}

static void CheckLzma1(void) {
    // Real xz --format=lzma --lzma1=lc=3,lp=0,pb=2,dict=4096 (195 bytes -> 512 bytes)
    static const char LZ_HEX[] =
        "5d00100000ffffffffffffffff0020908476ba8a75d8570e1835b72a9d3169b064a7315306e6bbfb49946377a20b6c65"
        "8cbb1133f7bc6f7e897d783d2fa2ddbf0eabf6c96f33c9b466bf8c4edbb6d95d725688383a1edae8f9fb114bfeb06e08"
        "48361abee66252a98c544c34d4f614a2e4e1a702203f9ac4283f9d27865c0923f815c6512cb7f7b96fef1c3615649dbc"
        "9b35cfefdc169e042b7aaafdd2de9fc952e4c3731de1bc5bd2619b21f16b1a8db0554d06ff27bc06a9600deadd1ffff1"
        "f44000";
    static const char RAW_HEX[] =
        "414243444546474142434445464741424344454647414243444546474142434445464741424344454647414243444546"
        "474142434445464741424344454647414142434445464741424344454647414243444546474142434445464741424344"
        "45464741424344454647414243444546474142434445464741424344454647418db2d7fc21466b90b5daff24496e93b8"
        "dd02274c7196bbe0052a4f7499bee3082d52779cc1e60b30557a9fc4e90e33587da2c7ec11365b80a5caef14395e83a8"
        "cdf2173c6186abd0f51a3f6489aed3f81d42678cb1d6fb20456a8fb4d9fe23486d92b7dc01264b7095badf04294e7398"
        "bde2072c51769bc0e50a2f54799ec3e88db2d7fc21466b90b4daff24496e93b8dd02274d7196bbe0052a4f7499bee208"
        "2d52779cc1e60b30557b9fc4e90e33587da2c7ec10365b80a5caef14395e83a9cdf2173c6186abd0f51a3e6489aed3f8"
        "1d42678cb1d7fb20456a8fb4d9fe23486c92b7dc01264b7095badf05294e7398bde2072c51769ac0e50a2f54799ec3e8"
        "55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa"
        "55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa"
        "55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa55aaaaaa";
    uint8_t lz[195], want[512], out[512];
    DecodeHex(LZ_HEX, lz, 195u);
    DecodeHex(RAW_HEX, want, 512u);

    const int32_t r1 = CompLzmaDecodeAlone(lz, 195u, out, 512u);
    const bool alone_ok = r1 == 512 && memcmp(out, want, 512u) == 0;
    memset(out, 0, sizeof(out));
    const int32_t r2 = CompLzmaDecodeRaw(lz + 13u, 182u, out, 512u, 3u, 0u, 2u);
    const bool raw_ok = r2 == 512 && memcmp(out, want, 512u) == 0;
    lz[13] = 0xFFu;
    const bool bad_ok = CompLzmaDecodeRaw(lz + 13u, 182u, out, 512u, 3u, 0u, 2u) < 0;

    CHECK_TRUE(SUITE, "comp: LZMA1 standalone and raw decode against xz vector and bad-header refusal",
               CHECK_NONE, alone_ok && raw_ok && bad_ok, "alone=%d raw=%d bad=%d", (int)alone_ok,
               (int)raw_ok, (int)bad_ok);
}

void RunReferenceComp(void) {
    CheckAdler32();
    CheckZlib();
    CheckLz4AndYaz0();
    CheckZstd();
    CheckLzma1();
}
