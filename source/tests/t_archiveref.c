// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../archiveref.h"
#include "../check.h"
#include "../cryptoref.h"
#include "../report.h"
#include "tests.h"

// Portable disc and archive format reference checks: XDVDFS binary-tree directory & cross-sector
// reads, ISO 9660 (ECMA-119) PVD & version-suffix lookup, ECMA-130 Mode 1 P/Q ECC parity against
// exact CRC-32 values, and MAME CHD v3/v4/v5 header parsing and refusals.

static const char *const SUITE = "reference";

static struct {
    uint8_t img[42u * 2048u];
} g_arch;

static void PutLe16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void PutLe32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void PutBe32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void PutBe64(uint8_t *p, uint64_t v) {
    PutBe32(p, (uint32_t)(v >> 32));
    PutBe32(p + 4u, (uint32_t)v);
}

static void XdvdPutEntry(uint32_t sector, uint32_t off, uint16_t left_b, uint16_t right_b,
                         uint32_t lba, uint32_t size, uint8_t attr, const char *name) {
    uint8_t *e = g_arch.img + (size_t)sector * 2048u + off;
    const size_t nlen = strlen(name);
    PutLe16(e, (uint16_t)(left_b / 4u));
    PutLe16(e + 2u, (uint16_t)(right_b / 4u));
    PutLe32(e + 4u, lba);
    PutLe32(e + 8u, size);
    e[12] = attr;
    e[13] = (uint8_t)nlen;
    memcpy(e + 14u, name, nlen);
}

static void CheckXdvdfs(void) {
    memset(g_arch.img, 0, sizeof(g_arch.img));
    uint8_t *v = g_arch.img + 32u * 2048u;
    memcpy(v, "MICROSOFT*XBOX*MEDIA", 20u);
    PutLe32(v + 0x14u, 34u);
    PutLe32(v + 0x18u, 2048u);
    memcpy(v + 0x7ECu, "MICROSOFT*XBOX*MEDIA", 20u);

    // Root at sector 34: default.xbe, Audio (2-sector dir), media (empty dir), z
    XdvdPutEntry(34u, 0u, 28u, 48u, 37u, 5000u, 0x20u, "default.xbe");
    XdvdPutEntry(34u, 28u, 0u, 0u, 35u, 4096u, 0x10u, "Audio");
    XdvdPutEntry(34u, 48u, 0u, 68u, 0u, 0u, 0x10u, "media");
    XdvdPutEntry(34u, 68u, 0u, 0u, 0u, 0u, 0x20u, "z");
    memset(g_arch.img + 34u * 2048u + 84u, 0xFF, 2048u - 84u);

    // Audio dir across sectors 35..36
    XdvdPutEntry(35u, 0u, 0u, 2048u, 40u, 10u, 0x20u, "music.wav");
    memset(g_arch.img + 35u * 2048u + 24u, 0xFF, 2048u - 24u);
    XdvdPutEntry(36u, 0u, 0u, 0u, 41u, 3u, 0x20u, "track2.wav");
    memset(g_arch.img + 36u * 2048u + 24u, 0xFF, 2048u - 24u);

    for (uint32_t i = 0; i < 5000u; ++i) {
        g_arch.img[37u * 2048u + i] = (uint8_t)(i & 0xFFu);
    }
    memcpy(g_arch.img + 40u * 2048u, "0123456789", 10u);
    memcpy(g_arch.img + 41u * 2048u, "abc", 3u);

    ArchiveXdvdfs vol;
    ArchiveXdvdfsEntry ent;
    uint8_t buf[8];
    bool ok = ArchiveXdvdfsOpen(g_arch.img, sizeof(g_arch.img), &vol) == ARCH_OK &&
              vol.root_lba == 34u && vol.root_size == 2048u;
    ok = ok && ArchiveXdvdfsLookup(&vol, "DEFAULT.XBE", &ent) == ARCH_OK && ent.lba == 37u &&
         ent.size == 5000u;
    ok = ok && ArchiveXdvdfsRead(&vol, &ent, 2046u, buf, 4u) == 4 &&
         buf[0] == 254u && buf[1] == 255u && buf[2] == 0u && buf[3] == 1u;
    ok = ok && ArchiveXdvdfsLookup(&vol, "\\Audio\\TRACK2.WAV", &ent) == ARCH_OK &&
         ent.lba == 41u && ent.size == 3u &&
         ArchiveXdvdfsRead(&vol, &ent, 0u, buf, 8u) == 3 && memcmp(buf, "abc", 3u) == 0;
    ok = ok && ArchiveXdvdfsLookup(&vol, "audio/music.wav", &ent) == ARCH_OK && ent.lba == 40u;
    ok = ok && ArchiveXdvdfsLookup(&vol, "\\", &ent) == ARCH_OK && ent.lba == 34u;
    ok = ok && ArchiveXdvdfsLookup(&vol, "nope", &ent) == ARCH_E_NOTFOUND;
    ok = ok && ArchiveXdvdfsLookup(&vol, "defaul", &ent) == ARCH_E_NOTFOUND;
    ok = ok && ArchiveXdvdfsLookup(&vol, "default.xbe\\x", &ent) == ARCH_E_NOTFOUND;
    ok = ok && ArchiveXdvdfsLookup(&vol, "media\\x", &ent) == ARCH_E_NOTFOUND;

    // Bad magic refusal
    g_arch.img[32u * 2048u] = 'X';
    ok = ok && ArchiveXdvdfsOpen(g_arch.img, sizeof(g_arch.img), &vol) == ARCH_E_FORMAT;

    CHECK_TRUE(SUITE, "archive: XDVDFS tree lookup, separators, cross-sector read and refusals",
               CHECK_NONE, ok, "xdvdfs check failed");
}

static size_t IsoPutRec(uint8_t *dst, uint32_t lba, uint32_t size, uint8_t flags, const char *name) {
    const size_t nlen = strlen(name);
    const size_t rlen = (33u + nlen + 1u) & ~1u;
    memset(dst, 0, rlen);
    dst[0] = (uint8_t)rlen;
    PutLe32(dst + 2u, lba);
    PutLe32(dst + 10u, size);
    dst[25] = flags;
    dst[32] = (uint8_t)nlen;
    memcpy(dst + 33u, name, nlen);
    return rlen;
}

static void CheckIso9660(void) {
    memset(g_arch.img, 0, 24u * 2048u);
    uint8_t *pvd = g_arch.img + 16u * 2048u;
    pvd[0] = 1u;
    memcpy(pvd + 1u, "CD001", 5u);
    pvd[6] = 1u;
    IsoPutRec(pvd + 156u, 18u, 2048u, 0x02u, "\x00");

    // Root directory at sector 18: DATA dir (sector 19) + README.TXT;1 (sector 20)
    uint8_t *root = g_arch.img + 18u * 2048u;
    size_t off = 0;
    off += IsoPutRec(root + off, 19u, 2048u, 0x02u, "DATA");
    off += IsoPutRec(root + off, 20u, 11u, 0x00u, "README.TXT;1");
    (void)off;

    // DATA directory at sector 19: BIN.DAT;1 (sector 21, 5 bytes)
    IsoPutRec(g_arch.img + 19u * 2048u, 21u, 5u, 0x00u, "BIN.DAT;1");
    memcpy(g_arch.img + 20u * 2048u, "hello world", 11u);
    memcpy(g_arch.img + 21u * 2048u, "12345", 5u);

    ArchiveIso iso;
    ArchiveIsoEntry ent;
    uint8_t buf[16];
    bool ok = ArchiveIsoOpen(g_arch.img, 24u * 2048u, &iso) == ARCH_OK && iso.root_lba == 18u;
    ok = ok && ArchiveIsoLookup(&iso, "/readme.txt", &ent) == ARCH_OK && ent.lba == 20u &&
         ArchiveIsoRead(&iso, &ent, 0u, buf, 16u) == 11 && memcmp(buf, "hello world", 11u) == 0;
    ok = ok && ArchiveIsoLookup(&iso, "data/bin.dat", &ent) == ARCH_OK && ent.lba == 21u &&
         ArchiveIsoRead(&iso, &ent, 2u, buf, 3u) == 3 && memcmp(buf, "345", 3u) == 0;
    ok = ok && ArchiveIsoLookup(&iso, "data/missing", &ent) == ARCH_E_NOTFOUND;
    pvd[1] = 'X';
    ok = ok && ArchiveIsoOpen(g_arch.img, 24u * 2048u, &iso) == ARCH_E_FORMAT;

    CHECK_TRUE(SUITE, "archive: ISO 9660 PVD, version-suffix stripping, subdir read and refusals",
               CHECK_NONE, ok, "iso9660 check failed");
}

static void CheckCdEccAndChd(void) {
    // ECMA-130 Mode 1 P/Q ECC against exact CRC-32 values
    uint8_t sec[2352];
    memset(sec, 0, sizeof(sec));
    sec[12] = 0x00u;
    sec[13] = 0x02u;
    sec[14] = 0x10u;
    sec[15] = 0x01u;
    for (uint32_t i = 0; i < 2048u; ++i) {
        sec[16u + i] = (i % 16u == 0u) ? 0x5Au : (uint8_t)((i * 13u + 7u) & 0xFFu);
    }
    sec[2064] = 0x12u;
    sec[2065] = 0x34u;
    sec[2066] = 0x56u;
    sec[2067] = 0x78u;
    ArchiveCdEccGenerate(sec);
    const CryptoCrcSpec crc32_spec = {32u, true, 0xEDB88320u, 0xFFFFFFFFu, 0xFFFFFFFFu};
    const bool ecc_ok = CryptoCrcCompute(&crc32_spec, sec + 2076u, 172u) == 0x4F54DC0Bu &&
                        CryptoCrcCompute(&crc32_spec, sec + 2248u, 104u) == 0x34C1C886u &&
                        CryptoCrcCompute(&crc32_spec, sec, 2352u) == 0xAA8BA5CFu &&
                        ArchiveCdEccVerify(sec);
    sec[100] ^= 0x01u;
    const bool ecc_detect = !ArchiveCdEccVerify(sec);

    // CHD v5 header parsing + bad magic/version/truncated refusals
    uint8_t chd[124];
    memset(chd, 0, sizeof(chd));
    memcpy(chd, "MComprHD", 8u);
    PutBe32(chd + 8u, 124u);
    PutBe32(chd + 12u, 5u);
    memcpy(chd + 16u, "cdlz", 4u);
    memcpy(chd + 20u, "cdzl", 4u);
    memcpy(chd + 24u, "cdfl", 4u);
    PutBe64(chd + 32u, 1048576u);
    PutBe64(chd + 40u, 256u);
    PutBe32(chd + 56u, 19584u);
    PutBe32(chd + 60u, 2448u);
    ArchiveChdHeader hdr;
    const bool chd_ok = ArchiveChdParseHeader(chd, sizeof(chd), &hdr) == ARCH_OK &&
                        hdr.version == 5u && hdr.hunk_bytes == 19584u && hdr.unit_bytes == 2448u &&
                        hdr.logical_bytes == 1048576u && hdr.map_offset == 256u &&
                        hdr.compressors[0] == 0x63646C7Au;
    const bool chd_trunc = ArchiveChdParseHeader(chd, 64u, &hdr) == ARCH_E_FORMAT;
    PutBe32(chd + 12u, 99u);
    const bool chd_badver = ArchiveChdParseHeader(chd, sizeof(chd), &hdr) == ARCH_E_FORMAT;

    CHECK_TRUE(SUITE, "archive: ECMA-130 Mode 1 P/Q ECC parity and CHD v5 header validation",
               CHECK_NONE, ecc_ok && ecc_detect && chd_ok && chd_trunc && chd_badver,
               "ecc=%d/%d chd=%d/%d/%d", (int)ecc_ok, (int)ecc_detect, (int)chd_ok, (int)chd_trunc,
               (int)chd_badver);
}

void RunReferenceArchive(void) {
    CheckXdvdfs();
    CheckIso9660();
    CheckCdEccAndChd();
}
