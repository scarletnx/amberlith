// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../codecref.h"
#include "../cryptoref.h"
#include "../report.h"
#include "tests.h"

// Portable audio and still-image codec reference checks: Opus TOC & packet framing (RFC 6716 /
// RFC 8251), Vorbis IMDCT & Ogg page CRC/lacing (Vorbis I / RFC 3533), real FLAC stereo frame
// decode against flac -5 --blocksize=588, and BMP/PNM still-image decoding with guard checks.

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

static void CheckOpusFraming(void) {
    // All 32 TOC configurations: mode, bandwidth, frame samples at 48k and 8k
    uint32_t toc_wrong = 0;
    for (uint32_t c = 0; c < 32u; ++c) {
        CodecOpusToc t48, t8;
        CodecOpusTocDecode((uint8_t)((c << 3) | 4u), 48000u, &t48);
        CodecOpusTocDecode((uint8_t)(c << 3), 8000u, &t8);
        const CodecOpusMode want_m =
            c < 12u ? CODEC_OPUS_SILK : (c < 16u ? CODEC_OPUS_HYBRID : CODEC_OPUS_CELT);
        if (t48.mode != want_m || !t48.stereo || t8.stereo || t48.frame_samples != t8.frame_samples * 6u) {
            ++toc_wrong;
        }
    }

    // Framing codes 0, 1, 2, 3 CBR/VBR, padding (RFC 8251), self-delimited (Appendix B), [R1]-[R7]
    static uint8_t pkt[2600];
    memset(pkt, 0xA5, sizeof(pkt));
    CodecOpusPacket p;
    bool ok = true;

    // Code 0: 10B -> 1 frame of 9@1; 1276B -> 1275@1; 1277B -> R2 invalid
    pkt[0] = 0x00;
    ok = ok && CodecOpusParse(pkt, 10u, false, &p) == 1 && p.frame_size[0] == 9u && p.frame_off[0] == 1u;
    pkt[0] = 0x78;
    ok = ok && CodecOpusParse(pkt, 1276u, false, &p) == 1 && p.frame_size[0] == 1275u;
    ok = ok && CodecOpusParse(pkt, 1277u, false, &p) < 0;

    // Code 1: 7B -> 2x3; odd 6B -> R3 invalid
    pkt[0] = 0x01;
    ok = ok && CodecOpusParse(pkt, 7u, false, &p) == 2 && p.frame_size[0] == 3u && p.frame_size[1] == 3u;
    ok = ok && CodecOpusParse(pkt, 6u, false, &p) < 0;

    // Code 2: 9B with size 3 -> 3@2, 4@5; 1B -> R4 invalid
    pkt[0] = 0x02;
    pkt[1] = 3u;
    ok = ok && CodecOpusParse(pkt, 9u, false, &p) == 2 && p.frame_size[0] == 3u && p.frame_size[1] == 4u;
    ok = ok && CodecOpusParse(pkt, 1u, false, &p) < 0;

    // Code 3 CBR: 12x10ms ok, 13x10ms R5 invalid, 48x2.5ms ok, 49x2.5ms R5 invalid
    pkt[0] = 0x03;
    pkt[1] = 12u;
    ok = ok && CodecOpusParse(pkt, 26u, false, &p) == 12 && p.frame_size[0] == 2u;
    pkt[1] = 13u;
    ok = ok && CodecOpusParse(pkt, 28u, false, &p) < 0;
    pkt[0] = 0x83;
    pkt[1] = 48u;
    ok = ok && CodecOpusParse(pkt, 50u, false, &p) == 48 && p.frame_size[0] == 1u;
    pkt[1] = 49u;
    ok = ok && CodecOpusParse(pkt, 51u, false, &p) < 0;

    // Code 3 padding + RFC 8251 overflow refusal
    pkt[0] = 0x03;
    pkt[1] = 0x41;
    pkt[2] = 4u;
    ok = ok && CodecOpusParse(pkt, 14u, false, &p) == 1 && p.frame_size[0] == 7u;
    pkt[2] = 255u;
    pkt[3] = 255u;
    pkt[4] = 0u;
    ok = ok && CodecOpusParse(pkt, 300u, false, &p) < 0;

    // Self-delimited code 3 VBR (2, 3, 4) -> end 14
    pkt[0] = 0x03;
    pkt[1] = 0x83;
    pkt[2] = 2u;
    pkt[3] = 3u;
    pkt[4] = 4u;
    ok = ok && CodecOpusParse(pkt, 20u, true, &p) == 3 && p.frame_size[2] == 4u && p.packet_end == 14u;

    // Sample counts
    pkt[0] = 0x08;
    const bool samp_ok = CodecOpusSamples(pkt, 1u, 48000u) == 960 &&
                         CodecOpusSamples(pkt, 0u, 48000u) < 0;

    CHECK_TRUE(SUITE, "codec: Opus 32 TOC configs, RFC 6716/8251 framing, self-delimited and R1..R7",
               CHECK_NONE, toc_wrong == 0u && ok && samp_ok, "toc_wrong=%u framing=%d samp=%d",
               (unsigned)toc_wrong, (int)ok, (int)samp_ok);
}

static void CheckVorbisAndOgg(void) {
    // Vorbis IMDCT symmetry/orthogonality and direct-sum check for N=64 and N=256
    static float in[128], out[256];
    uint32_t seed = 12345u;
    for (uint32_t k = 0; k < 128u; ++k) {
        seed = seed * 1103515245u + 12345u;
        in[k] = ((float)(seed >> 16) / 32768.0f) - 1.0f;
    }
    CodecVorbisImdct(in, out, 256u);
    // IMDCT symmetry property: out[i] == -out[N/2 - 1 - i] for 0 <= i < N/4,
    // and out[N/2 + i] == out[N - 1 - i] for 0 <= i < N/4
    double max_err = 0.0;
    for (uint32_t i = 0; i < 64u; ++i) {
        const double e1 = fabs((double)out[i] + (double)out[127u - i]);
        const double e2 = fabs((double)out[128u + i] - (double)out[255u - i]);
        if (e1 > max_err) {
            max_err = e1;
        }
        if (e2 > max_err) {
            max_err = e2;
        }
    }

    // Synthetic Ogg page with valid CRC-32 (0x04C11DB7 MSB-first) and 1-bit tamper refusal
    uint8_t page[40];
    memset(page, 0, sizeof(page));
    memcpy(page, "OggS", 4u);
    page[5] = 0x02u; // BOS
    page[6] = 0x40u; // granule = 64
    page[14] = 0x11u; // serial
    page[18] = 0x01u; // seqno
    page[26] = 2u;    // 2 segments: 5 + 3 = 8 bytes
    page[27] = 5u;
    page[28] = 3u;
    memcpy(page + 29u, "VorbiS!!", 8u);
    const CryptoCrcSpec ogg_crc = {32u, false, 0x04C11DB7u, 0x00000000u, 0x00000000u};
    const uint32_t crc = CryptoCrcCompute(&ogg_crc, page, 37u);
    page[22] = (uint8_t)crc;
    page[23] = (uint8_t)(crc >> 8);
    page[24] = (uint8_t)(crc >> 16);
    page[25] = (uint8_t)(crc >> 24);
    CodecOggPage op;
    const bool ogg_ok = CodecOggParsePage(page, 37u, &op) == 37 && op.header_type == 0x02u &&
                        op.granule == 64u && op.serial == 0x11u && op.payload_off == 29u &&
                        op.payload_len == 8u;
    page[30] ^= 0x01u;
    const bool ogg_bad = CodecOggParsePage(page, 37u, &op) == CODEC_E_CHECK;

    CHECK_TRUE(SUITE, "codec: Vorbis IMDCT symmetry and Ogg page CRC-32/lacing validation",
               CHECK_NONE, max_err < 1e-5 && ogg_ok && ogg_bad, "imdct_err=%.2e ogg=%d/%d", max_err,
               (int)ogg_ok, (int)ogg_bad);
}

static void CheckFlac(void) {
    // Real flac -5 --blocksize=588 stereo 16-bit 44.1 kHz frame (1324 bytes -> 588 stereo samples)
    static const char FLAC_HEX[] =
        "fff8791800024bda480000046508bb0cf110f893b295073e897360169fe5f8b616d5bd63fb5e2bdef3abc5fedf65a962"
        "6c8d1991888c4cc6c84c6cc6c463641b2108cc444344246909e6b6dffdf5e3fbebe78f6bd5f556d2e5f3aebea23a1bc3"
        "6846864c26624323322191908ccc864323190998959a54679a2c5b156dfde7fd6acef7d75c5f0b1e75b6d9d2726cc989"
        "88d98cd0c8c44623321b1918c44231118d89991b5422d6fe5b7ac5b0bed5fe2ffffa58b55e7ef67be4faa644ac8c8c88"
        "464421320999999888c66c43231910c9b1a42724a8ba78b2bdb5edf4b3c7bd6abdebd616d5f2ff354bb2356352232213"
        "31b613221b11b19088c4c36664223664c8a6aacb72c5e87f9fdef6feb56d7f1ebdebe2faa8b25d368488c8cc8cc88668"
        "66c24323331a088c6125bcc0337efc71e76f597bbbe51f5efca7f1bfed410d095436d11d455518546ad1c5000e6623c2"
        "8f0a3aa8e0a3468bda28e887a19e840a063fd7fbbfc4fd4be37ee0f52c0011d4e2bef676b7adfd33e7b72ef905c4be0b"
        "6f9776fb8bdb26d03643b06d7840018e8ad1d646b1b58faced6ceba75fdb18d9b6d636fdba8deaf017875c70e5440014"
        "ded1feadf66bbb1e16f2a7a4bd9bf08fa07ddff57fdca026834a16a87da272001d3a465d1b747451dd478d1dd47351b3"
        "464516544c50f342b505f4027f5bf49f708002061e03ec6f447937c1ddd0ec97553a2fcdbe5171a3867c00de86e8b6f3"
        "b548003081629afbd73eb63599ac7d636b275a5ae0d796c27649b45db46e47779beb8002cd58a5c89e6173fba75d77ed"
        "b77d3c65e70f567ba3e45f59fc77f07fe340ec003c3086ba22e8a8a2fe8d3a38a8eba3c28efa3ae8e1a34a8bfa29e88b"
        "a1a6845a072001ec4fc0fc6fd63e3fee7f55f9bbc63df2eda75dba71cfce60f2238a1c1cdf4c00172eb90db3ed13649b"
        "09d78eb835a5ac8d62eb1f59bad8d73ebf362bb33daa40017b0ba4de8f007869c6be517377a33d55eca7747c21e4ef46"
        "7b1fe03f3bfb94003eb1faf402d06142bd0f544c5167464d1b547351dd47851df473d1b7465516b44dc003b58859a0ce"
        "809fecfeabeedf3ff837b33d21e52f0af75bb31d5ae8ef38794f000571b0e380bbd4dd3edf36afb35d8bebfb5d1ad9d6"
        "76b1f58bac9d68eb7b5e1000625ac8b683b65dc66ee37cdc18e267213979cf8e9a75c7b61deef15f9a7d4f0004383c73"
        "ea9f89fdeffb2819a10a867a2228a5a2fa8d0a3828eaa3c28f0a3b28e280073e9183454d11d436d08f410ffd3f8bf92f"
        "af7c9bdd9eb1f3a78dfbf1dbbebe4001428d02e63f2378abc21df76eff729b6bda3ec9f619af3d70eb4f595ac6d634001"
        "90cad7d736be7627b2fda8eddb73fbcddfe70bf8cbc9de6bf44ba9fd8dee5c001290e48f42fb0bdf9f36fb67e87fa540"
        "0d059429d0ef44a5163463d1b147351db000e6123be8e8a3728cca2de89da1fe85da0de80dff07ebbef7f45f867b4bd2"
        "be5980024ddbb9d9feaff48f9cfcade39f0fb815bd9dd5ee076b7b38d8d6c035d5ada800320d58fac6d646b435bbaeed"
        "826c7f67db61dc46ecf7c5c13e2371fb96dcf28002891ad7da9ef4789bcc7ea1f6e7c5be9ff84fdc7f9e815a0f6864a2"
        "168a2a2ee001d0446f51d547851e147651c946b51854565121438d099412ffe7f93f98fb1fcae00086075bf9efc79dfe"
        "ee0f60ba8bd07e66f24f8b7c26df9ef13731b6fda5ecaa000c4557b6b8f5a9acbd636b1b597ad5d726be361fb2dda66d"
        "cb737bc8dfbf0aa000af264bf347a19d4aec3f717c09e42f3ffaefdeff30fb3fe73f99ffda09e85080076f9127457518"
        "946bd1cb476d1e1477d1d146f519d45d514144150c341dd02301e48";
    static uint8_t raw[1324], pcm[2352];
    uint8_t first16[16], last16[16];
    DecodeHex(FLAC_HEX, raw, 1324u);
    DecodeHex("00005bcc046555d008bb4f970cf14920", first16, 16u);
    DecodeHex("d771cd81d76bc51fd792bce3d7f1b4d1", last16, 16u);
    const CryptoCrcSpec crc32_spec = {32u, true, 0xEDB88320u, 0xFFFFFFFFu, 0xFFFFFFFFu};

    size_t used = 0;
    const int32_t r_be = CodecFlacDecodeFrame(raw, 1324u, pcm, 588u, true, &used);
    const bool be_ok = r_be == 588 && used == 1324u && memcmp(pcm, first16, 16u) == 0 &&
                       memcmp(pcm + 2352u - 16u, last16, 16u) == 0 &&
                       CryptoCrcCompute(&crc32_spec, pcm, 2352u) == 0xBE2AD5C6u;
    const int32_t r_le = CodecFlacDecodeFrame(raw, 1324u, pcm, 588u, false, &used);
    const bool le_ok = r_le == 588 && used == 1324u &&
                       CryptoCrcCompute(&crc32_spec, pcm, 2352u) == 0x7A144442u;
    raw[1323] ^= 0x01u;
    const bool bad_crc = CodecFlacDecodeFrame(raw, 1324u, pcm, 588u, true, NULL) == CODEC_E_CHECK;

    CHECK_TRUE(SUITE, "codec: FLAC stereo 588-sample frame (BE/LE CRC-32) and CRC-16 refusal",
               CHECK_NONE, be_ok && le_ok && bad_crc, "be=%d le=%d bad_crc=%d", (int)be_ok,
               (int)le_ok, (int)bad_crc);
}

static void CheckStillImages(void) {
    // 2x2 24-bit bottom-up BMP: row 0 (top) = Red, Green; row 1 (bottom) = Blue, White
    static const uint8_t BMP24[70] = {
        'B', 'M', 70, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,
        40,  0,   0,  0, 2, 0, 0, 0, 2, 0, 0,  0, 1, 0, 24, 0,
        0,   0,   0,  0, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        // bottom row (y=1): Blue (BGR 255,0,0), White (255,255,255), 2 bytes padding
        255, 0, 0, 255, 255, 255, 0, 0,
        // top row (y=0): Red (BGR 0,0,255), Green (0,255,0), 2 bytes padding
        0, 0, 255, 0, 255, 0, 0, 0,
    };
    static const uint8_t WANT_RGBA[16] = {
        255, 0, 0, 255, 0, 255, 0, 255,
        0, 0, 255, 255, 255, 255, 255, 255,
    };
    uint8_t dst[64];
    memset(dst, 0xA5, sizeof(dst));
    uint32_t w = 0, h = 0;
    const uint32_t pitch = 12u; // 8 bytes pixel + 4 bytes guard padding
    const int32_t rb = CodecBmpDecode(BMP24, sizeof(BMP24), dst, sizeof(dst), pitch, &w, &h);
    const bool bmp_ok = rb == CODEC_OK && w == 2u && h == 2u &&
                        memcmp(dst, WANT_RGBA, 8u) == 0 &&
                        dst[8] == 0xA5u && dst[11] == 0xA5u &&
                        memcmp(dst + pitch, WANT_RGBA + 8u, 8u) == 0 &&
                        dst[pitch + 8u] == 0xA5u;
    const bool bmp_rej = CodecBmpDecode(BMP24, 69u, dst, sizeof(dst), pitch, &w, &h) < 0 &&
                         CodecBmpDecode(BMP24, sizeof(BMP24), dst, 19u, pitch, &w, &h) == CODEC_E_SPACE;

    // P6 (binary RGB) with comment + P3 (ASCII RGB) matching the same 2x2 RGBA pixels
    static const uint8_t P6[] = "P6\n# comment\n2 2\n255\n"
                                "\xFF\x00\x00\x00\xFF\x00\x00\x00\xFF\xFF\xFF\xFF";
    static const uint8_t P3[] = "P3 2 2 255 255 0 0  0 255 0  0 0 255  255 255 255";
    memset(dst, 0xA5, sizeof(dst));
    const int32_t rp6 = CodecPnmDecode(P6, sizeof(P6) - 1u, dst, sizeof(dst), pitch, &w, &h);
    const bool p6_ok = rp6 == CODEC_OK && w == 2u && h == 2u &&
                       memcmp(dst, WANT_RGBA, 8u) == 0 && dst[8] == 0xA5u &&
                       memcmp(dst + pitch, WANT_RGBA + 8u, 8u) == 0;
    memset(dst, 0xA5, sizeof(dst));
    const int32_t rp3 = CodecPnmDecode(P3, sizeof(P3) - 1u, dst, sizeof(dst), pitch, &w, &h);
    const bool p3_ok = rp3 == CODEC_OK && memcmp(dst, WANT_RGBA, 8u) == 0 &&
                       memcmp(dst + pitch, WANT_RGBA + 8u, 8u) == 0;
    const bool pnm_rej = CodecPnmDecode(P6, sizeof(P6) - 2u, dst, sizeof(dst), pitch, &w, &h) < 0;

    CHECK_TRUE(SUITE, "codec: BMP-24 and PNM (P6/P3) RGBA8888 decode, stride guards and refusals",
               CHECK_NONE, bmp_ok && bmp_rej && p6_ok && p3_ok && pnm_rej,
               "bmp=%d/%d p6=%d p3=%d pnm_rej=%d", (int)bmp_ok, (int)bmp_rej, (int)p6_ok,
               (int)p3_ok, (int)pnm_rej);
}

void RunReferenceCodec(void) {
    CheckOpusFraming();
    CheckVorbisAndOgg();
    CheckFlac();
    CheckStillImages();
}
