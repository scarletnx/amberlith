// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../report.h"
#include "../vitagxmref.h"
#include "tests.h"

// The Vita GPU (SGX543 / sceGxm) reference rules held to hand-worked colour bars, Morton Z-order
// indices, 32x32 tile layouts, 24-bit packing and decoded picture plane layouts.

static const char *const SUITE = "reference";

static void CheckYuv(void) {
    // Hand-worked BT.601 colour bars:
    //   black (16, 128, 128) -> (0, 0, 0, 255)
    //   white (235, 128, 128) -> (255, 255, 255, 255)
    //   red   (81, 90, 240)  -> R=(19370+45808+128)>>8=255, G=(19370+3800-23296+128)>>8=0, B=0
    //   green (145, 54, 34)  -> R=0, G=(38442+7400+19552+128)>>8=255, B=(38442-38184+128)>>8=1
    //   blue  (41, 240, 110) -> R=(7450-7362+128)>>8=0, G=0, B=(7450+57792+128)>>8=255
    const bool bt601 =
        VitaGxmYuvToRgba(16, 128, 128, false) == 0xFF000000u &&
        VitaGxmYuvToRgba(235, 128, 128, false) == 0xFFFFFFFFu &&
        VitaGxmYuvToRgba(81, 90, 240, false) == 0xFF0000FFu &&
        VitaGxmYuvToRgba(145, 54, 34, false) == 0xFF01FF00u &&
        VitaGxmYuvToRgba(41, 240, 110, false) == 0xFFFF0000u;

    // BT.709 shifts the red/green/blue chroma coefficients while keeping black and white exact.
    // For (128, 64, 192): c = 298*112 = 33376, d = -64, e = +64.
    //   R = (33376 + 459*64 + 128) >> 8 = 62880 >> 8 = 245 (0xF5)
    //   G = (33376 + 55*64 - 136*64 + 128) >> 8 = 28320 >> 8 = 110 (0x6E)
    //   B = (33376 - 541*64 + 128) >> 8 = -1120 -> 0 (0x00)
    const bool bt709 =
        VitaGxmYuvToRgba(16, 128, 128, true) == 0xFF000000u &&
        VitaGxmYuvToRgba(235, 128, 128, true) == 0xFFFFFFFFu &&
        VitaGxmYuvToRgba(128, 64, 192, true) == 0xFF006EF5u;

    // 4x2 surface with padded stride 8 and unaligned y_offset 3: all four chroma layouts decode
    // the same two 2x2 colour blocks (left: red, right: blue).
    uint8_t buf[64];
    uint32_t out[4][8];
    const VitaGxmYuvLayout layouts[4] = {
        VITA_GXM_YUV420P2_UV, VITA_GXM_YUV420P2_VU, VITA_GXM_YUV420P3_UV, VITA_GXM_YUV420P3_VU,
    };
    for (uint32_t l = 0; l < 4u; ++l) {
        memset(buf, 0xAA, sizeof(buf));
        const uint32_t y_at = 3u;
        const uint32_t stride = 8u;
        const uint32_t c_at = y_at + stride * 2u;
        for (uint32_t y = 0; y < 2u; ++y) {
            buf[y_at + y * stride + 0u] = 81u;
            buf[y_at + y * stride + 1u] = 81u;
            buf[y_at + y * stride + 2u] = 41u;
            buf[y_at + y * stride + 3u] = 41u;
        }
        if (l == 0u) {
            buf[c_at + 0u] = 90u;
            buf[c_at + 1u] = 240u;
            buf[c_at + 2u] = 240u;
            buf[c_at + 3u] = 110u;
        } else if (l == 1u) {
            buf[c_at + 0u] = 240u;
            buf[c_at + 1u] = 90u;
            buf[c_at + 2u] = 110u;
            buf[c_at + 3u] = 240u;
        } else if (l == 2u) {
            buf[c_at + 0u] = 90u;
            buf[c_at + 1u] = 240u;
            buf[c_at + 4u] = 240u;
            buf[c_at + 5u] = 110u;
        } else {
            buf[c_at + 0u] = 240u;
            buf[c_at + 1u] = 110u;
            buf[c_at + 4u] = 90u;
            buf[c_at + 5u] = 240u;
        }
        VitaGxmDecodeYuv420(buf, 4u, 2u, stride, y_at, c_at, layouts[l], false, out[l]);
    }
    const bool layouts_match =
        out[0][0] == 0xFF0000FFu && out[0][2] == 0xFFFF0000u &&
        memcmp(out[0], out[1], sizeof(out[0])) == 0 &&
        memcmp(out[0], out[2], sizeof(out[0])) == 0 &&
        memcmp(out[0], out[3], sizeof(out[0])) == 0;

    CHECK_TRUE(SUITE,
               "vitagxm: YUV420 BT.601 and BT.709 convert colour bars across P2 and P3 chroma "
               "layouts",
               CHECK_NONE, bt601 && bt709 && layouts_match,
               "bt601 %d, bt709 %d, layouts %d", bt601, bt709, layouts_match);
}

static void CheckSwizzleAndTile(void) {
    // Hand-worked Morton indices: y bits in even positions, x bits in odd positions.
    // 4x4: (0,0)=0, (0,1)=1, (1,0)=2, (1,1)=3, (0,2)=4, (2,0)=8, (3,3)=15.
    // 8x4 (wide, min=4, k=2): (4,0)=16, (5,1)=19.
    // 4x8 (tall, min=4, k=2): (0,4)=16, (1,5)=19.
    const bool morton =
        VitaGxmSwizzleIndex(0, 0, 4, 4) == 0u && VitaGxmSwizzleIndex(0, 1, 4, 4) == 1u &&
        VitaGxmSwizzleIndex(1, 0, 4, 4) == 2u && VitaGxmSwizzleIndex(1, 1, 4, 4) == 3u &&
        VitaGxmSwizzleIndex(0, 2, 4, 4) == 4u && VitaGxmSwizzleIndex(2, 0, 4, 4) == 8u &&
        VitaGxmSwizzleIndex(3, 3, 4, 4) == 15u && VitaGxmSwizzleIndex(4, 0, 8, 4) == 16u &&
        VitaGxmSwizzleIndex(5, 1, 8, 4) == 19u && VitaGxmSwizzleIndex(0, 4, 4, 8) == 16u &&
        VitaGxmSwizzleIndex(1, 5, 4, 8) == 19u;

    // 32x32 tiled: 33 wide -> 2 tiles across. (31,0)=31, (0,1)=32, (32,0)=1024, (0,32)=2048.
    const bool tiled_idx =
        VitaGxmTileIndex(31, 0, 33) == 31u && VitaGxmTileIndex(0, 1, 33) == 32u &&
        VitaGxmTileIndex(32, 0, 33) == 1024u && VitaGxmTileIndex(0, 32, 33) == 2048u;

    // Round-trip encode/decode for 1, 2, 3, 4, 8, 16-byte elements on wide (16x8) and tall (8x16)
    // swizzled textures and a non-multiple-of-32 (33x34) tiled texture.
    static const uint32_t SIZES[6] = { 1u, 2u, 3u, 4u, 8u, 16u };
    static uint8_t lin[34u * 34u * 4u];
    static uint8_t enc[64u * 64u * 4u];
    static uint8_t dec[34u * 34u * 4u];
    bool swizzle_rt = true;
    for (uint32_t i = 0; i < 6u; ++i) {
        const uint32_t eb = SIZES[i];
        const uint32_t w = (i & 1u) ? 8u : 16u;
        const uint32_t h = (i & 1u) ? 16u : 8u;
        const uint32_t bytes = w * h * eb;
        for (uint32_t b = 0; b < bytes; ++b) {
            lin[b] = (uint8_t)((b * 37u + i * 13u + 5u) & 0xFFu);
        }
        memset(enc, 0xCC, bytes);
        memset(dec, 0x55, bytes);
        VitaGxmSwizzleEncode(lin, enc, w, h, eb);
        VitaGxmSwizzleDecode(enc, dec, w, h, eb);
        if (memcmp(lin, dec, bytes) != 0) {
            swizzle_rt = false;
        }
    }
    const uint32_t tw = 33u, th = 34u, teb = 3u;
    for (uint32_t b = 0; b < tw * th * teb; ++b) {
        lin[b] = (uint8_t)((b * 19u + 7u) & 0xFFu);
    }
    memset(enc, 0xDD, 64u * 64u * teb);
    memset(dec, 0x22, tw * th * teb);
    VitaGxmTileEncode(lin, enc, tw, th, teb);
    VitaGxmTileDecode(enc, dec, tw, th, teb);
    const bool tile_rt = memcmp(lin, dec, tw * th * teb) == 0;

    CHECK_TRUE(SUITE,
               "vitagxm: Morton swizzle and 32x32 tile layouts round-trip square, wide and tall "
               "textures",
               CHECK_NONE, morton && tiled_idx && swizzle_rt && tile_rt,
               "morton %d, tile index %d, swizzle rt %d, tile rt %d", morton, tiled_idx,
               swizzle_rt, tile_rt);
}

static void CheckRgb24(void) {
    // 5x3 surface with odd byte stride 19 and start offset 3: pack then unpack in both RGB and BGR
    // orders, verifying that sentinel bytes before offset, in row padding, and past the end stay.
    uint32_t src[15];
    for (uint32_t i = 0; i < 15u; ++i) {
        src[i] = 0xFF000000u | ((i * 17u) & 0xFFu) | (((i * 29u + 3u) & 0xFFu) << 8) |
                 (((i * 43u + 9u) & 0xFFu) << 16);
    }
    bool ok = true;
    for (int bgr = 0; bgr < 2; ++bgr) {
        uint8_t mem[80];
        memset(mem, 0xA5, sizeof(mem));
        VitaGxmPackRgb24(src, mem, 3u, 5u, 3u, 19u, bgr != 0);
        // Check first pixel's byte order directly.
        const uint8_t r0 = (uint8_t)(src[0] & 0xFFu);
        const uint8_t g0 = (uint8_t)((src[0] >> 8) & 0xFFu);
        const uint8_t b0 = (uint8_t)((src[0] >> 16) & 0xFFu);
        if (mem[3] != (bgr ? b0 : r0) || mem[4] != g0 || mem[5] != (bgr ? r0 : b0)) {
            ok = false;
        }
        // Sentinel bytes before offset, in row gaps (15..18), and after row 2 must remain 0xA5.
        for (uint32_t i = 0; i < 3u; ++i) {
            ok = ok && mem[i] == 0xA5u;
        }
        for (uint32_t y = 0; y < 3u; ++y) {
            for (uint32_t x = 15u; x < 19u; ++x) {
                ok = ok && mem[3u + y * 19u + x] == 0xA5u;
            }
        }
        for (uint32_t i = 3u + 3u * 19u; i < sizeof(mem); ++i) {
            ok = ok && mem[i] == 0xA5u;
        }
        uint32_t got[15];
        VitaGxmUnpackRgb24(mem, 3u, 5u, 3u, 19u, bgr != 0, got);
        if (memcmp(got, src, sizeof(src)) != 0) {
            ok = false;
        }
    }
    CHECK_TRUE(SUITE,
               "vitagxm: 24-bit RGB and BGR unpack and pack at any byte offset and stride without "
               "touching neighbours",
               CHECK_NONE, ok, "24-bit pack/unpack or sentinel check disagreed");
}

static void CheckPictureLayout(void) {
    // 6x4 picture laid out with pitch 16 (total 16 * 4 * 3 / 2 = 96 bytes).
    uint8_t y_plane[24];
    uint8_t u_plane[6];
    uint8_t v_plane[6];
    for (uint32_t i = 0; i < 24u; ++i) {
        y_plane[i] = (uint8_t)(0x10u + i);
    }
    for (uint32_t i = 0; i < 6u; ++i) {
        u_plane[i] = (uint8_t)(0x40u + i);
        v_plane[i] = (uint8_t)(0x80u + i);
    }
    uint8_t dst[97];
    dst[96] = 0xEEu;
    VitaGxmLayoutPicture(y_plane, u_plane, v_plane, 6u, 4u, 16u, VITA_GXM_YUV420P2_VU, dst);
    const bool vu_ok = dst[0] == 0x10u && dst[5] == 0x15u && dst[6] == 0u && dst[15] == 0u &&
                       dst[16] == 0x16u && dst[64] == 0x80u && dst[65] == 0x40u &&
                       dst[70] == 0u && dst[80] == 0x83u && dst[81] == 0x43u && dst[96] == 0xEEu;

    VitaGxmLayoutPicture(y_plane, u_plane, v_plane, 6u, 4u, 16u, VITA_GXM_YUV420P3_UV, dst);
    const bool p3_ok = dst[64] == 0x40u && dst[66] == 0x42u && dst[67] == 0u &&
                       dst[72] == 0x43u && dst[80] == 0x80u && dst[88] == 0x83u &&
                       dst[96] == 0xEEu;

    CHECK_TRUE(SUITE,
               "vitagxm: decoded picture layout places luma and chroma planes at pitch and zeroes "
               "row tails",
               CHECK_NONE, vu_ok && p3_ok, "P2_VU %d, P3_UV %d", vu_ok, p3_ok);
}

static void CheckJudge(void) {
    static const uint32_t WANT[4] = { 0xFF0000FFu, 0xFF01FF00u, 0xFFFF0000u, 0xFFFFFFFFu };
    // Stride 4 pixels, width 2, height 2, with junk in columns 2..3.
    uint32_t got[8] = {
        0xFF0000FEu, 0xFF02FE01u, 0xDEADBEEFu, 0xDEADBEEFu,
        0xFFFE0101u, 0xFFFEFEFEu, 0xDEADBEEFu, 0xDEADBEEFu,
    };
    char said[160];
    const bool pass_tol = VitaGxmJudgeRgba(got, 4u, WANT, 2u, 2u, 2u, said, sizeof(said));
    const bool reject_exact = !VitaGxmJudgeRgba(got, 4u, WANT, 2u, 2u, 0u, said, sizeof(said)) &&
                              strstr(said, "(0,0)") != NULL;
    // Swapped U/V turns red (0xFF0000FF) into blue-ish, failing even with tolerance 2.
    got[0] = 0xFFFF0000u;
    const bool reject_swap = !VitaGxmJudgeRgba(got, 4u, WANT, 2u, 2u, 2u, said, sizeof(said)) &&
                             strstr(said, "(0,0)") != NULL;

    CHECK_TRUE(SUITE,
               "vitagxm: the RGBA judge passes within tolerance and refuses swapped chroma or "
               "off-by-one when exact",
               CHECK_NONE, pass_tol && reject_exact && reject_swap,
               "tol %d, exact %d, swap %d", pass_tol, reject_exact, reject_swap);
}

void RunReferenceVitaGxm(void) {
    CheckYuv();
    CheckSwizzleAndTile();
    CheckRgb24();
    CheckPictureLayout();
    CheckJudge();
}
