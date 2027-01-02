// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../check.h"
#include "../presentmiscref.h"
#include "../report.h"
#include "tests.h"

static const char *const SUITE = "reference";

static uint32_t PackRgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    return (r & 255u) | ((g & 255u) << 8) | ((b & 255u) << 16) | ((a & 255u) << 24);
}

static uint32_t U32Diff(uint32_t a, uint32_t b) {
    return a > b ? a - b : b - a;
}

static bool Bc7CheckBlock(const uint32_t px[16], uint32_t max_err, bool exact_alpha,
                          uint32_t *worst_out, uint32_t *worst_a_out) {
    uint32_t blk[4] = { 0u, 0u, 0u, 0u };
    PmBc7EncodeMode6(px, blk);
    uint32_t worst = 0u, worst_a = 0u;
    for (uint32_t y = 0u; y < 4u; ++y) {
        for (uint32_t x = 0u; x < 4u; ++x) {
            uint32_t got = 0u;
            if (!PmBc7DecodeMode6Texel(blk, x, y, &got)) {
                return false;
            }
            uint32_t want = px[y * 4u + x];
            uint32_t dr = U32Diff(got & 255u, want & 255u);
            uint32_t dg = U32Diff((got >> 8) & 255u, (want >> 8) & 255u);
            uint32_t db = U32Diff((got >> 16) & 255u, (want >> 16) & 255u);
            uint32_t da = U32Diff(got >> 24, want >> 24);
            if (dr > worst) worst = dr;
            if (dg > worst) worst = dg;
            if (db > worst) worst = db;
            if (da > worst) worst = da;
            if (da > worst_a) worst_a = da;
        }
    }
    *worst_out = worst;
    *worst_a_out = worst_a;
    return worst <= max_err && (!exact_alpha || worst_a == 0u);
}

static void CheckTexfmt(void) {
    static const struct {
        uint8_t r, g, b, a;
        uint32_t max_err;
    } SOLIDS[] = {
        { 0u, 0u, 0u, 0u, 0u },
        { 255u, 255u, 255u, 255u, 0u },
        { 0x40u, 0x80u, 0xC0u, 0xFEu, 0u },
        { 0x41u, 0x81u, 0xC1u, 0xFFu, 0u },
        { 0x40u, 0x80u, 0xC0u, 0xFFu, 0u },
        { 0x00u, 0x41u, 0x80u, 0xFEu, 0u },
        { 0x00u, 0x00u, 0x00u, 0xFFu, 1u }
    };
    bool ok = true;
    uint32_t worst = 0u, worst_a = 0u;
    for (size_t i = 0; i < sizeof(SOLIDS) / sizeof(SOLIDS[0]); ++i) {
        uint32_t px[16];
        uint32_t v = PackRgba(SOLIDS[i].r, SOLIDS[i].g, SOLIDS[i].b, SOLIDS[i].a);
        for (uint32_t k = 0; k < 16u; ++k) px[k] = v;
        if (!Bc7CheckBlock(px, SOLIDS[i].max_err, true, &worst, &worst_a)) {
            ok = false;
            break;
        }
    }
    CHECK_TRUE(SUITE, "texfmt: BC7 Mode 6 constant blocks encode exact even, odd, and mixed endpoints",
               CHECK_NONE, ok, "worst %u, alpha %u", (unsigned)worst, (unsigned)worst_a);

    // 1D opaque RGB, diagonal RGBA, transparent RGB, 2D RGB plane, and endpoint collapse.
    uint32_t g1[16], g2[16], g3[16], g4[16], g5[16];
    for (uint32_t y = 0u; y < 4u; ++y) {
        for (uint32_t x = 0u; x < 4u; ++x) {
            uint32_t k = y * 4u + x;
            uint32_t t4 = x + y;
            g1[k] = PackRgba(20u + x * 60u, 220u - x * 50u, 40u + x * 40u, 255u);
            g2[k] = PackRgba(240u - t4 * 30u, 10u + t4 * 32u, 200u - t4 * 25u, 255u - t4 * 35u);
            g3[k] = PackRgba(10u + k * 15u, 5u + k * 10u, 128u, 0u);
            g4[k] = PackRgba(20u + x * 60u, 220u - x * 50u, 40u + y * 40u, 255u);
            g5[k] = PackRgba(k < 8u ? 100u : 101u, 100u, 100u, 255u);
        }
    }
    uint32_t w1 = 0u, a1 = 0u, w2 = 0u, a2 = 0u, w3 = 0u, a3 = 0u, w4 = 0u, a4 = 0u, w5 = 0u, a5 = 0u;
    bool gok = Bc7CheckBlock(g1, 4u, true, &w1, &a1) &&
               Bc7CheckBlock(g2, 10u, false, &w2, &a2) &&
               Bc7CheckBlock(g3, 10u, true, &w3, &a3) &&
               Bc7CheckBlock(g4, 68u, true, &w4, &a4) &&
               Bc7CheckBlock(g5, 1u, true, &w5, &a5);
    CHECK_TRUE(SUITE, "texfmt: BC7 Mode 6 encodes 1D, diagonal, transparent, and 2D gradients within error bounds",
               CHECK_NONE, gok, "errs %u %u %u %u %u", (unsigned)w1, (unsigned)w2, (unsigned)w3, (unsigned)w4, (unsigned)w5);

    // Direct weight mapping (no flip, anchor flip, equal endpoints).
    static const uint8_t W_ASC[16] = {
        0u, 4u, 9u, 13u, 17u, 21u, 26u, 30u, 34u, 38u, 43u, 47u, 51u, 55u, 60u, 64u
    };
    static const uint8_t W_DESC[16] = {
        64u, 60u, 55u, 51u, 47u, 43u, 38u, 34u, 30u, 26u, 21u, 17u, 13u, 9u, 4u, 0u
    };
    uint32_t e0 = PackRgba(20u, 200u, 40u, 255u);
    uint32_t e1 = PackRgba(220u, 30u, 210u, 255u);
    bool dok = true;
    for (int pass = 0; pass < 2; ++pass) {
        const uint8_t *ws = pass == 0 ? W_ASC : W_DESC;
        uint32_t w0 = (uint32_t)ws[0] | ((uint32_t)ws[1] << 8) | ((uint32_t)ws[2] << 16) | ((uint32_t)ws[3] << 24);
        uint32_t w1p = (uint32_t)ws[4] | ((uint32_t)ws[5] << 8) | ((uint32_t)ws[6] << 16) | ((uint32_t)ws[7] << 24);
        uint32_t w2p = (uint32_t)ws[8] | ((uint32_t)ws[9] << 8) | ((uint32_t)ws[10] << 16) | ((uint32_t)ws[11] << 24);
        uint32_t w3p = (uint32_t)ws[12] | ((uint32_t)ws[13] << 8) | ((uint32_t)ws[14] << 16) | ((uint32_t)ws[15] << 24);
        uint32_t blk[4] = { 0u, 0u, 0u, 0u };
        PmBc7EncodeDirectMode6(e0, e1, w0, w1p, w2p, w3p, blk);
        for (uint32_t y = 0u; y < 4u; ++y) {
            for (uint32_t x = 0u; x < 4u; ++x) {
                uint32_t k = y * 4u + x;
                uint32_t wk = ws[k], iw = 64u - wk;
                uint32_t wr = ((e0 & 255u) * iw + (e1 & 255u) * wk + 32u) >> 6;
                uint32_t wg = (((e0 >> 8) & 255u) * iw + ((e1 >> 8) & 255u) * wk + 32u) >> 6;
                uint32_t wb = (((e0 >> 16) & 255u) * iw + ((e1 >> 16) & 255u) * wk + 32u) >> 6;
                uint32_t wa = ((e0 >> 24) * iw + (e1 >> 24) * wk + 32u) >> 6;
                uint32_t got = 0u;
                dok = dok && PmBc7DecodeMode6Texel(blk, x, y, &got) &&
                      U32Diff(got & 255u, wr) <= 1u &&
                      U32Diff((got >> 8) & 255u, wg) <= 1u &&
                      U32Diff((got >> 16) & 255u, wb) <= 1u &&
                      (got >> 24) == wa;
            }
        }
    }
    uint32_t eq_blk[4] = { 0u, 0u, 0u, 0u }, eq_got = 0u;
    PmBc7EncodeDirectMode6(e0, e0, 0u, 0u, 0u, 0u, eq_blk);
    dok = dok && PmBc7DecodeMode6Texel(eq_blk, 2u, 3u, &eq_got) && eq_got == e0;
    CHECK_TRUE(SUITE, "texfmt: BC7 Mode 6 direct weight mapping handles anchor flip and 4-bit quantization",
               CHECK_NONE, dok, "direct encode failed");

    // Non-mode-6 rejection and out-of-bounds texel rejection.
    uint32_t bad_blk[4] = { 0x01u, 0u, 0u, 0u };
    uint32_t dummy = 0u;
    bool rej = !PmBc7DecodeMode6Texel(bad_blk, 0u, 0u, &dummy) &&
               !PmBc7DecodeMode6Texel(eq_blk, 4u, 0u, &dummy) &&
               !PmBc7DecodeMode6Texel(eq_blk, 0u, 4u, &dummy);
    CHECK_TRUE(SUITE, "texfmt: BC7 Mode 6 decoder rejects non-mode-6 headers and out-of-range texels",
               CHECK_NONE, rej, "bad header or coords accepted");
}

static void CheckPresent(void) {
    static const struct {
        uint32_t sw, sh, aw, ah;
        uint16_t x, y, w, h;
    } FITS[] = {
        { 1920u, 1080u, 4u, 3u, 240u, 0u, 1440u, 1080u },
        { 1280u, 1024u, 16u, 9u, 0u, 152u, 1280u, 720u },
        { 1920u, 1080u, 16u, 9u, 0u, 0u, 1920u, 1080u },
        { 640u, 448u, 4u, 3u, 21u, 0u, 597u, 448u },
        { 1280u, 720u, 160u, 133u, 207u, 0u, 866u, 720u },
        { 1280u, 720u, 20u * 1475000u, 33u * 709379u, 186u, 0u, 907u, 720u },
        { 1920u, 1080u, 240u, 160u, 150u, 0u, 1620u, 1080u },
        { 1920u, 1080u, 256u, 384u, 600u, 0u, 720u, 1080u },
        { 1920u, 1080u, 400u, 480u, 510u, 0u, 900u, 1080u },
        { 1920u, 1080u, 480u, 272u, 7u, 0u, 1906u, 1080u },
        { 1920u, 1080u, 0u, 0u, 0u, 0u, 0u, 0u },
        { 0u, 0u, 4u, 3u, 0u, 0u, 0u, 0u }
    };
    bool fok = true;
    for (size_t i = 0; i < sizeof(FITS) / sizeof(FITS[0]); ++i) {
        PmRect16 r = PmPresentFitRect(FITS[i].sw, FITS[i].sh, FITS[i].aw, FITS[i].ah);
        if (r.x != FITS[i].x || r.y != FITS[i].y || r.w != FITS[i].w || r.h != FITS[i].h) {
            fok = false;
            break;
        }
    }
    CHECK_TRUE(SUITE, "present: aspect-ratio fit rectangle centers pillars and bars with rounding",
               CHECK_NONE, fok, "fit rect mismatch");

    // Unorm quantization sweep for 8, 16, and 24 bits.
    static const uint32_t BITS[3] = { 8u, 16u, 24u };
    uint32_t unorm_bad = 0u;
    for (size_t bi = 0; bi < 3u; ++bi) {
        uint32_t bits = BITS[bi];
        uint32_t max_val = (1u << bits) - 1u;
        for (uint32_t k = 0u; k <= 16777216u; k += 4097u) {
            uint32_t q = PmSwUnormInt((float)k / 16777216.0f, bits);
            int64_t diff = ((int64_t)q << 24) - (int64_t)k * (int64_t)max_val;
            uint64_t away = (uint64_t)(diff < 0 ? -diff : diff);
            uint64_t lim = q >= (1u << 23) ? (1ull << 23) : ((1ull << 23) + (1ull << 22));
            if (q > max_val || away > lim) ++unorm_bad;
        }
        if (PmSwUnormInt(-0.5f, bits) != 0u || PmSwUnormInt(1.0f, bits) != max_val ||
            PmSwUnormInt(2.0f, bits) != max_val) {
            ++unorm_bad;
        }
    }
    CHECK_TRUE(SUITE, "present: unorm quantization rounds 8, 16, and 24-bit values to nearest across the sweep",
               CHECK_NONE, unorm_bad == 0u, "%u values wrong", (unsigned)unorm_bad);

    // Viewport transform and scissor clip.
    PmClipRect sc = { 0, 0, 64, 32 };
    PmClipRect r1 = PmViewportScissorRect(4.0f, 2.0f, 12.0f, 6.0f, 2.0f, 2.0f, 0.0f, 0.0f, sc);
    PmClipRect r2 = PmViewportScissorRect(24.0f, 10.0f, 40.0f, 20.0f, 2.0f, 2.0f, 0.0f, 0.0f, sc);
    PmClipRect r3 = PmViewportScissorRect(40.0f, 20.0f, 50.0f, 30.0f, 2.0f, 2.0f, 0.0f, 0.0f, sc);
    bool vok = (r1.x0 == 8 && r1.y0 == 4 && r1.x1 == 24 && r1.y1 == 12) &&
               (r2.x0 == 48 && r2.y0 == 20 && r2.x1 == 64 && r2.y1 == 32) &&
               (r3.x0 == 0 && r3.y0 == 0 && r3.x1 == 0 && r3.y1 == 0) &&
               PmViewportDepth(-1.0f, 0.5f, 0.5f) == 0.0f &&
               PmViewportDepth(0.0f, 0.5f, 0.5f) == 0.5f &&
               PmViewportDepth(2.0f, 0.5f, 0.5f) == 1.0f;
    CHECK_TRUE(SUITE, "present: viewport transform and scissor clip map non-NDC coordinates and cut at edges",
               CHECK_NONE, vok, "viewport/scissor mismatch");

    // Masked colour clear.
    uint32_t surf[64u * 32u];
    PmClearSurfaceMasked(surf, 64u, 0u, 0u, 64u, 32u, 0xFF204080u, 0xFFFFFFFFu);
    PmClearSurfaceMasked(surf, 64u, 0u, 0u, 32u, 32u, 0x11223344u, 0xFF00FF00u);
    PmClearSurfaceMasked(surf, 64u, 0u, 0u, 64u, 32u, 0xDEADBEEFu, 0x00000000u);
    bool cok = surf[8u * 64u + 8u] == 0x11203380u &&
               surf[31u * 64u + 31u] == 0x11203380u &&
               surf[8u * 64u + 40u] == 0xFF204080u;
    CHECK_TRUE(SUITE, "present: masked colour clear writes only enabled channels inside the clear rectangle",
               CHECK_NONE, cok, "got 0x%08x and 0x%08x", (unsigned)(surf[8u * 64u + 8u]), (unsigned)(surf[8u * 64u + 40u]));

    // Depth compare ops and Porter-Duff source-over blend.
    bool dok = !PmDepthCompare(PM_CMP_NEVER, 10u, 20u) &&
               PmDepthCompare(PM_CMP_LESS, 10u, 20u) && !PmDepthCompare(PM_CMP_LESS, 20u, 20u) &&
               PmDepthCompare(PM_CMP_EQUAL, 20u, 20u) && !PmDepthCompare(PM_CMP_EQUAL, 10u, 20u) &&
               PmDepthCompare(PM_CMP_LEQUAL, 20u, 20u) && !PmDepthCompare(PM_CMP_LEQUAL, 21u, 20u) &&
               PmDepthCompare(PM_CMP_GREATER, 30u, 20u) && !PmDepthCompare(PM_CMP_GREATER, 20u, 20u) &&
               PmDepthCompare(PM_CMP_NOTEQUAL, 10u, 20u) && !PmDepthCompare(PM_CMP_NOTEQUAL, 20u, 20u) &&
               PmDepthCompare(PM_CMP_GEQUAL, 20u, 20u) && !PmDepthCompare(PM_CMP_GEQUAL, 19u, 20u) &&
               PmDepthCompare(PM_CMP_ALWAYS, 99u, 1u);
    uint32_t over_half = PmBlendSrcOver8(PackRgba(200u, 0u, 0u, 128u), PackRgba(0u, 200u, 0u, 255u));
    uint32_t over_opaque = PmBlendSrcOver8(PackRgba(10u, 20u, 30u, 255u), PackRgba(99u, 88u, 77u, 255u));
    uint32_t over_clear = PmBlendSrcOver8(PackRgba(10u, 20u, 30u, 0u), PackRgba(99u, 88u, 77u, 255u));
    dok = dok && over_half == PackRgba(100u, 100u, 0u, 255u) &&
          over_opaque == PackRgba(10u, 20u, 30u, 255u) &&
          over_clear == PackRgba(99u, 88u, 77u, 255u);
    CHECK_TRUE(SUITE, "present: depth compare ops and Porter-Duff source-over blend match spec rules",
               CHECK_NONE, dok, "over_half=0x%08x", (unsigned)over_half);
}

static void CheckEmummc(void) {
    static const PmGptPartSpec PARTS[3] = {
        { 34u, 2047u, "CALIB" },
        { 2048u, 4095u, "BOOTCFG" },
        { 4096u, 8158u, "SYSTEM" }
    };
    uint8_t prim[512], bkup[512];
    static uint8_t ents[128u * 128u];
    PmGptBuild(prim, bkup, ents, 8192u, PARTS, 3u);
    bool gok = PmCrc32Ieee((const uint8_t *)"123456789", 9u) == 0xCBF43926u &&
               PmGptValidate(prim, bkup, ents, 8192u);
    prim[0] ^= 1u;
    gok = gok && !PmGptValidate(prim, bkup, ents, 8192u);
    prim[0] ^= 1u;
    ents[10] ^= 0x80u;
    gok = gok && !PmGptValidate(prim, bkup, ents, 8192u);
    ents[10] ^= 0x80u;
    bkup[24] ^= 1u;
    gok = gok && !PmGptValidate(prim, bkup, ents, 8192u);
    CHECK_TRUE(SUITE, "emummc: GPT header and partition entry CRC-32 validation accepts valid tables and rejects tampering",
               CHECK_NONE, gok, "GPT validation mismatch");

    uint8_t cal[32] = { 'C', 'A', 'L', '0', 1u, 0u, 0u, 0u };
    uint16_t hdr_crc = PmCrc16Nibbles(cal, 30u);
    cal[30] = (uint8_t)(hdr_crc & 0xFFu);
    cal[31] = (uint8_t)(hdr_crc >> 8);
    uint16_t empty_crc = PmCrc16Nibbles(cal, 0u);
    cal[5] ^= 0x04u;
    uint16_t bad_crc = PmCrc16Nibbles(cal, 30u);
    bool cok = empty_crc == 0x55AAu && hdr_crc != bad_crc &&
               PmCrc16Nibbles((const uint8_t *)"CAL0", 4u) == 0x8C40u;
    CHECK_TRUE(SUITE, "emummc: calibration CRC-16 nibble table matches known vectors and catches corruption",
               CHECK_NONE, cok, "cal0 crc=0x%04x", (unsigned)(PmCrc16Nibbles((const uint8_t *)"CAL0", 4u)));

    uint8_t boot[512] = { 0u };
    uint8_t fat0[512] = { 0u };
    uint8_t fat1[512] = { 0u };
    boot[11] = 0x00u; boot[12] = 0x02u; // 512 bytes/sector
    boot[19] = 0x00u; boot[20] = 0x08u; // 2048 sectors
    boot[21] = 0xF8u;                   // media descriptor
    memcpy(boot + 54, "FAT12   ", 8u);
    boot[510] = 0x55u; boot[511] = 0xAAu;
    fat0[0] = 0xF8u; fat0[1] = 0xFFu; fat0[2] = 0xFFu; fat0[3] = 0x00u;
    memcpy(fat1, fat0, 512u);
    bool fat_ok = PmFat12BootAndEmptyFatOk(boot, fat0, fat1, 2048u) &&
                  !PmFat12BootAndEmptyFatOk(boot, fat0, fat1, 2047u);
    fat1[4] = 1u;
    fat_ok = fat_ok && !PmFat12BootAndEmptyFatOk(boot, fat0, fat1, 2048u);

    uint32_t fat32[8] = { 0x0FFFFFF8u, 0x0FFFFFFFu, 3u, 5u, 0u, 0x0FFFFFFFu, 7u, 6u };
    uint32_t clen = 0u;
    fat_ok = fat_ok && PmFat32ChainWalkOk(fat32, 6u, 2u, &clen) && clen == 3u &&
             !PmFat32ChainWalkOk(fat32, 6u, 6u, &clen) && // cycle 6 -> 7 -> 6
             !PmFat32ChainWalkOk(fat32, 6u, 1u, &clen);   // reserved cluster < 2
    CHECK_TRUE(SUITE, "emummc: FAT12 and FAT32 boot sectors and FAT chain integrity validate partition geometry",
               CHECK_NONE, fat_ok, "FAT validation failed");

    static const PmGptPartSpec OVERLAP[2] = { { 34u, 100u, "A" }, { 100u, 200u, "B" } };
    bool aok = PmPartitionsAlignedNonOverlapping(48ull << 20, 34u, 8158u, PARTS, 3u) &&
               !PmPartitionsAlignedNonOverlapping((48ull << 20) + 512u, 34u, 8158u, PARTS, 3u) &&
               !PmPartitionsAlignedNonOverlapping(48ull << 20, 34u, 8158u, OVERLAP, 2u);
    CHECK_TRUE(SUITE, "emummc: partition alignment and non-overlapping LBA range rules",
               CHECK_NONE, aok, "alignment/overlap check failed");
}

static void SetVbeBase(uint8_t info[256], uint8_t bpp,
                       uint8_t rs, uint8_t rp, uint8_t gs, uint8_t gp, uint8_t bs, uint8_t bp) {
    memset(info, 0, 256u);
    info[25] = bpp;
    info[31] = rs; info[32] = rp;
    info[33] = gs; info[34] = gp;
    info[35] = bs; info[36] = bp;
}

static void SetVbeLin(uint8_t info[256],
                      uint8_t rs, uint8_t rp, uint8_t gs, uint8_t gp, uint8_t bs, uint8_t bp) {
    info[52] = rs; info[53] = rp;
    info[54] = gs; info[55] = gp;
    info[56] = bs; info[57] = bp;
}

static void CheckDos(void) {
    uint8_t info[256];
    PmVbeFmt fmt;
    uint8_t fb[8];
    bool vok = true;

    SetVbeBase(info, 15u, 5u, 10u, 5u, 5u, 5u, 0u);
    PmVbeModeFmt(&fmt, info, 15u, 0x0200u, true);
    vok = vok && fmt.bytes == 2u &&
          PmVbePack(&fmt, PackRgba(0xF8u, 0xA8u, 0x38u, 0xFFu)) == ((0x1Fu << 10) | (0x15u << 5) | 0x07u);

    SetVbeBase(info, 16u, 5u, 11u, 6u, 5u, 5u, 0u);
    PmVbeModeFmt(&fmt, info, 16u, 0x0200u, true);
    vok = vok && PmVbePack(&fmt, PackRgba(0xF8u, 0xFCu, 0x38u, 0xFFu)) == ((0x1Fu << 11) | (0x3Fu << 5) | 0x07u);

    // VBE 3.0 linear uses Lin* (+52..+57), banked and VBE 2.0 use base (+31..+36).
    SetVbeBase(info, 16u, 5u, 11u, 6u, 5u, 5u, 0u);
    SetVbeLin(info, 5u, 0u, 5u, 5u, 5u, 10u);
    PmVbeModeFmt(&fmt, info, 16u, 0x0300u, true);
    vok = vok && PmVbePack(&fmt, PackRgba(0xFFu, 0u, 0u, 0xFFu)) == 0x1Fu;
    PmVbeModeFmt(&fmt, info, 16u, 0x0300u, false);
    vok = vok && PmVbePack(&fmt, PackRgba(0xFFu, 0u, 0u, 0xFFu)) == (0x1Fu << 11);
    PmVbeModeFmt(&fmt, info, 16u, 0x0200u, true);
    vok = vok && PmVbePack(&fmt, PackRgba(0xFFu, 0u, 0u, 0xFFu)) == (0x1Fu << 11);

    // 0/0/0 fallback and NULL ModeInfoBlock.
    PmVbeModeFmt(&fmt, NULL, 16u, 0u, true);
    vok = vok && PmVbePack(&fmt, PackRgba(0xF8u, 0xFCu, 0x38u, 0xFFu)) == ((0x1Fu << 11) | (0x3Fu << 5) | 0x07u);

    // 24-bpp store preserves sentinel byte 3; out-of-range pos >= 32 is UB-safe.
    SetVbeBase(info, 24u, 8u, 0u, 8u, 8u, 8u, 16u);
    PmVbeModeFmt(&fmt, info, 24u, 0x0200u, true);
    memset(fb, 0xAA, sizeof(fb));
    PmVbeStore(fb, &fmt, PackRgba(0x12u, 0x34u, 0x56u, 0xFFu));
    vok = vok && fmt.bytes == 3u && fb[0] == 0x12u && fb[1] == 0x34u && fb[2] == 0x56u && fb[3] == 0xAAu;

    SetVbeBase(info, 32u, 8u, 32u, 8u, 28u, 32u, 0u);
    PmVbeModeFmt(&fmt, info, 32u, 0x0200u, true);
    vok = vok && PmVbePack(&fmt, PackRgba(0xFFu, 0xA0u, 0x05u, 0xFFu)) == ((0x0Au << 28) | (0x05u << 24));
    CHECK_TRUE(SUITE, "dos: VBE ModeInfoBlock RGB field parsing and pixel packing across 15, 16, 24, and 32 bpp",
               CHECK_NONE, vok, "VBE field parse/pack mismatch");

    // MZ executable header sizing and relocation bounds.
    uint8_t mz[28] = { 'M', 'Z', 0x40u, 0x00u, 0x03u, 0x00u, 0u, 0u, 0x02u, 0x00u };
    uint32_t img = 0u;
    // 3 pages * 512 - (512 - 64) - 2*16 = 1536 - 448 - 32 = 1056 bytes
    bool mok = PmMzImageSize(mz, 2048u, &img) && img == 1056u &&
               PmMzRelocInBounds(0x0040u, 0x001Eu, img) &&
               !PmMzRelocInBounds(0x0042u, 0x0000u, img);
    mz[0] = 'Z';
    mok = mok && !PmMzImageSize(mz, 2048u, &img);
    CHECK_TRUE(SUITE, "dos: MZ executable header relocation and load-image size arithmetic",
               CHECK_NONE, mok, "MZ image=%u", (unsigned)img);

    // PSP command tail and FAT 8.3 canonicalization.
    uint8_t psp[256] = { 0u };
    psp[0] = 0xCDu; psp[1] = 0x20u;
    psp[0x80] = 5u;
    memcpy(psp + 0x81, " /abc\r", 6u);
    uint8_t tlen = 0u;
    char f83[11];
    bool pok = PmPspValidate(psp, &tlen) && tlen == 5u &&
               PmFat83Canonical("readme.txt", f83) && memcmp(f83, "README  TXT", 11u) == 0 &&
               PmFat83Canonical("a", f83) && memcmp(f83, "A          ", 11u) == 0 &&
               !PmFat83Canonical("toolongname.txt", f83) &&
               !PmFat83Canonical(".hidden", f83);
    psp[0x86] = 0u;
    pok = pok && !PmPspValidate(psp, &tlen);
    CHECK_TRUE(SUITE, "dos: PSP command tail and FAT 8.3 filename canonicalization",
               CHECK_NONE, pok, "PSP/FAT83 mismatch");

    // Freestanding memmove/memcmp and float helper semantics.
    uint8_t buf[16] = { 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u, 14u, 15u };
    PmMemmove(buf + 3, buf, 8u);
    uint8_t want_up[16] = { 0u, 1u, 2u, 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 11u, 12u, 13u, 14u, 15u };
    bool fok = PmMemcmp(buf, want_up, 16u) == 0 &&
               PmMemcmp("\x80", "\x7F", 1u) > 0 &&
               PmFabsf(-3.5f) == 3.5f &&
               PmCopysignf(2.0f, -1.0f) == -2.0f &&
               PmTruncf(-2.75f) == -2.0f &&
               PmFloorf(-2.25f) == -3.0f &&
               PmFloorf(2.75f) == 2.0f;
    CHECK_TRUE(SUITE, "dos: freestanding memory and float helper rules match C11 semantics",
               CHECK_NONE, fok, "freestanding helper mismatch");
}

static void CheckInput(void) {
    uint64_t mid = 574200u;
    uint64_t lo = PmGameportLo(mid);
    uint64_t hi = PmGameportHi(mid);
    bool gok = lo == 24200u && hi == 1124200u &&
               PmGameportAxis(0u, lo, mid, hi) == 0 &&
               PmGameportAxis(lo, lo, mid, hi) == -32768 &&
               PmGameportAxis(mid, lo, mid, hi) == 0 &&
               PmGameportAxis(hi, lo, mid, hi) == 32767 &&
               PmGameportAxis((lo + mid) / 2u, lo, mid, hi) == -16384 &&
               PmGameportAxis((mid + hi) / 2u, lo, mid, hi) == 16383 &&
               PmGameportAxis(300u, 100u, 500u, 1300u) == -16384 &&
               PmGameportAxis(900u, 100u, 500u, 1300u) == 16383;
    CHECK_TRUE(SUITE, "input: gameport one-shot axis calibration maps low, centre, high, and default pot bounds",
               CHECK_NONE, gok, "gameport axis mismatch");

    int16_t rx = 0, ry = 0;
    PmDeadzoneRadial(2000, 2000, 4000, &rx, &ry);
    int16_t rx2 = 0, ry2 = 0;
    PmDeadzoneRadial(32767, 0, 4000, &rx2, &ry2);
    int16_t rx3 = 0, ry3 = 0;
    PmDeadzoneRadial(-18384, 0, 4000, &rx3, &ry3);
    bool dok = PmDeadzoneAxial(3999, 4000) == 0 &&
               PmDeadzoneAxial(-4000, 4000) == 0 &&
               PmDeadzoneAxial(32767, 4000) == 32767 &&
               PmDeadzoneAxial(-32767, 4000) == -32767 &&
               rx == 0 && ry == 0 &&
               rx2 == 32767 && ry2 == 0 &&
               rx3 < -16000 && rx3 > -16500 && ry3 == 0;
    CHECK_TRUE(SUITE, "input: radial and axial stick deadzones rescale smoothly from threshold to full scale",
               CHECK_NONE, dok, "rx3=%d", (int)rx3);

    static const uint8_t STREAM[10] = {
        0x1Eu, 0x9Eu, 0x30u, 0xB0u, 0xE0u, 0x48u, 0xE0u, 0xC8u, 0x48u, 0x1Cu
    };
    static const uint16_t WANT_U[8] = {
        0x04u, 0x04u, 0x05u, 0x05u, 0x52u, 0x52u, 0x60u, 0x28u
    };
    static const bool WANT_D[8] = {
        true, false, true, false, true, false, true, true
    };
    PmSet1Decoder dec = { false };
    size_t ev = 0u;
    bool sok = true;
    for (size_t i = 0; i < sizeof(STREAM); ++i) {
        uint16_t u = 0u;
        bool d = false;
        if (PmSet1Feed(&dec, STREAM[i], &u, &d)) {
            if (ev >= 8u || u != WANT_U[ev] || d != WANT_D[ev]) {
                sok = false;
            }
            ++ev;
        }
    }
    sok = sok && ev == 8u && !dec.e0;
    CHECK_TRUE(SUITE, "input: PS/2 set-1 scancode decoder tracks E0 extended prefix and break bit to HID usages",
               CHECK_NONE, sok, "events=%u", (unsigned)ev);

    static const uint8_t FWD[16] = {
        15u, 14u, 13u, 12u, 11u, 10u, 9u, 8u, 7u, 6u, 5u, 4u, 3u, 2u, 1u, 0u
    };
    uint32_t mapped = PmPermuteButtons16(0xA53Cu, FWD);
    uint32_t back = PmPermuteButtons16(mapped, FWD);
    bool bok = mapped == 0x3CA5u && back == 0xA53Cu &&
               !PmTriggerDigital(8191, 8192) && PmTriggerDigital(8192, 8192) &&
               PmDigitalTrigger(false) == 0 && PmDigitalTrigger(true) == 32767;
    CHECK_TRUE(SUITE, "input: button bitmask permutation and trigger-to-digital threshold mapping",
               CHECK_NONE, bok, "mapped=0x%04x back=0x%04x", (unsigned)mapped, (unsigned)back);
}

void RunReferencePresentMisc(void) {
    CheckTexfmt();
    CheckPresent();
    CheckEmummc();
    CheckDos();
    CheckInput();
}
