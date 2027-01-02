// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "archiveref.h"

#include <string.h>

static uint16_t RdLe16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t RdLe32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t RdBe32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t RdBe64(const uint8_t *p) {
    return ((uint64_t)RdBe32(p) << 32) | (uint64_t)RdBe32(p + 4u);
}

static uint8_t UpperAscii(uint8_t c) {
    return (c >= 'a' && c <= 'z') ? (uint8_t)(c - 'a' + 'A') : c;
}

static int CmpCaseInsensitive(const uint8_t *a, size_t alen, const uint8_t *b, size_t blen) {
    const size_t n = alen < blen ? alen : blen;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t ca = UpperAscii(a[i]);
        const uint8_t cb = UpperAscii(b[i]);
        if (ca != cb) {
            return ca < cb ? -1 : 1;
        }
    }
    if (alen != blen) {
        return alen < blen ? -1 : 1;
    }
    return 0;
}

// ---- XDVDFS ---------------------------------------------------------------------------------

int32_t ArchiveXdvdfsOpen(const uint8_t *img, size_t img_len, ArchiveXdvdfs *out) {
    static const char MAGIC[] = "MICROSOFT*XBOX*MEDIA";
    const size_t vol_off = 32u * 2048u;
    if (img_len < vol_off + 2048u) {
        return ARCH_E_FORMAT;
    }
    const uint8_t *v = img + vol_off;
    if (memcmp(v, MAGIC, 20u) != 0 || memcmp(v + 0x7ECu, MAGIC, 20u) != 0) {
        return ARCH_E_FORMAT;
    }
    out->img = img;
    out->img_len = img_len;
    out->root_lba = RdLe32(v + 0x14u);
    out->root_size = RdLe32(v + 0x18u);
    return ARCH_OK;
}

static int32_t XdvdfsFindInDir(const ArchiveXdvdfs *vol, uint32_t dir_lba, uint32_t dir_size,
                               const uint8_t *name, size_t name_len, ArchiveXdvdfsEntry *out) {
    if (dir_lba == 0u || dir_size == 0u) {
        return ARCH_E_NOTFOUND;
    }
    const size_t dir_base = (size_t)dir_lba * 2048u;
    if (dir_base + dir_size > vol->img_len) {
        return ARCH_E_FORMAT;
    }
    uint32_t off = 0u;
    uint32_t steps = 0u;
    while (off + 14u <= dir_size && steps < 4096u) {
        ++steps;
        const uint8_t *e = vol->img + dir_base + off;
        const uint16_t left = RdLe16(e);
        const uint16_t right = RdLe16(e + 2u);
        const uint8_t elen = e[13];
        if (off + 14u + elen > dir_size) {
            return ARCH_E_FORMAT;
        }
        const int cmp = CmpCaseInsensitive(name, name_len, e + 14u, elen);
        if (cmp == 0) {
            out->lba = RdLe32(e + 4u);
            out->size = RdLe32(e + 8u);
            out->attr = e[12];
            return ARCH_OK;
        }
        const uint16_t next = (cmp < 0) ? left : right;
        if (next == 0u || next == 0xFFFFu) {
            return ARCH_E_NOTFOUND;
        }
        off = (uint32_t)next * 4u;
    }
    return ARCH_E_NOTFOUND;
}

int32_t ArchiveXdvdfsLookup(const ArchiveXdvdfs *vol, const char *path, ArchiveXdvdfsEntry *out) {
    const uint8_t *p = (const uint8_t *)path;
    size_t len = strlen(path);
    size_t pos = 0;
    while (pos < len && (p[pos] == '/' || p[pos] == '\\')) {
        ++pos;
    }
    ArchiveXdvdfsEntry cur = {vol->root_lba, vol->root_size, 0x10u};
    if (pos == len) {
        *out = cur;
        return ARCH_OK;
    }
    while (pos < len) {
        if ((cur.attr & 0x10u) == 0u) {
            return ARCH_E_NOTFOUND;
        }
        size_t start = pos;
        while (pos < len && p[pos] != '/' && p[pos] != '\\') {
            ++pos;
        }
        const int32_t rc =
            XdvdfsFindInDir(vol, cur.lba, cur.size, p + start, pos - start, &cur);
        if (rc != ARCH_OK) {
            return rc;
        }
        while (pos < len && (p[pos] == '/' || p[pos] == '\\')) {
            ++pos;
        }
    }
    *out = cur;
    return ARCH_OK;
}

int32_t ArchiveXdvdfsRead(const ArchiveXdvdfs *vol, const ArchiveXdvdfsEntry *ent, uint32_t off,
                          uint8_t *dst, uint32_t len) {
    if (off > ent->size) {
        return 0;
    }
    const uint32_t avail = ent->size - off;
    const uint32_t take = len < avail ? len : avail;
    const size_t base = (size_t)ent->lba * 2048u + off;
    if (base + take > vol->img_len) {
        return ARCH_E_FORMAT;
    }
    if (take > 0u) {
        memcpy(dst, vol->img + base, take);
    }
    return (int32_t)take;
}

// ---- ISO 9660 (ECMA-119) --------------------------------------------------------------------

int32_t ArchiveIsoOpen(const uint8_t *img, size_t img_len, ArchiveIso *out) {
    const size_t pvd_off = 16u * 2048u;
    if (img_len < pvd_off + 2048u) {
        return ARCH_E_FORMAT;
    }
    const uint8_t *pvd = img + pvd_off;
    if (pvd[0] != 1u || memcmp(pvd + 1u, "CD001", 5u) != 0 || pvd[6] != 1u) {
        return ARCH_E_FORMAT;
    }
    const uint8_t *root = pvd + 156u;
    if (root[0] < 34u) {
        return ARCH_E_FORMAT;
    }
    out->img = img;
    out->img_len = img_len;
    out->root_lba = RdLe32(root + 2u);
    out->root_size = RdLe32(root + 10u);
    return ARCH_OK;
}

static int32_t IsoFindInDir(const ArchiveIso *vol, uint32_t dir_lba, uint32_t dir_size,
                            const uint8_t *name, size_t name_len, ArchiveIsoEntry *out) {
    const size_t base = (size_t)dir_lba * 2048u;
    if (base + dir_size > vol->img_len) {
        return ARCH_E_FORMAT;
    }
    size_t pos = 0;
    while (pos < dir_size) {
        const uint8_t rlen = vol->img[base + pos];
        if (rlen == 0u) {
            pos = ((pos / 2048u) + 1u) * 2048u;
            continue;
        }
        if (rlen < 34u || pos + rlen > dir_size) {
            return ARCH_E_FORMAT;
        }
        const uint8_t *rec = vol->img + base + pos;
        const uint8_t nlen = rec[32];
        size_t eff_len = nlen;
        for (size_t k = 0; k < nlen; ++k) {
            if (rec[33u + k] == ';') {
                eff_len = k;
                break;
            }
        }
        if (CmpCaseInsensitive(name, name_len, rec + 33u, eff_len) == 0) {
            out->lba = RdLe32(rec + 2u);
            out->size = RdLe32(rec + 10u);
            out->flags = rec[25];
            return ARCH_OK;
        }
        pos += rlen;
    }
    return ARCH_E_NOTFOUND;
}

int32_t ArchiveIsoLookup(const ArchiveIso *vol, const char *path, ArchiveIsoEntry *out) {
    const uint8_t *p = (const uint8_t *)path;
    size_t len = strlen(path);
    size_t pos = 0;
    while (pos < len && (p[pos] == '/' || p[pos] == '\\')) {
        ++pos;
    }
    ArchiveIsoEntry cur = {vol->root_lba, vol->root_size, 0x02u};
    if (pos == len) {
        *out = cur;
        return ARCH_OK;
    }
    while (pos < len) {
        if ((cur.flags & 0x02u) == 0u) {
            return ARCH_E_NOTFOUND;
        }
        size_t start = pos;
        while (pos < len && p[pos] != '/' && p[pos] != '\\') {
            ++pos;
        }
        const int32_t rc = IsoFindInDir(vol, cur.lba, cur.size, p + start, pos - start, &cur);
        if (rc != ARCH_OK) {
            return rc;
        }
        while (pos < len && (p[pos] == '/' || p[pos] == '\\')) {
            ++pos;
        }
    }
    *out = cur;
    return ARCH_OK;
}

int32_t ArchiveIsoRead(const ArchiveIso *vol, const ArchiveIsoEntry *ent, uint32_t off,
                       uint8_t *dst, uint32_t len) {
    if (off > ent->size) {
        return 0;
    }
    const uint32_t avail = ent->size - off;
    const uint32_t take = len < avail ? len : avail;
    const size_t base = (size_t)ent->lba * 2048u + off;
    if (base + take > vol->img_len) {
        return ARCH_E_FORMAT;
    }
    if (take > 0u) {
        memcpy(dst, vol->img + base, take);
    }
    return (int32_t)take;
}

// ---- ECMA-130 CD-ROM Mode 1 P/Q ECC ---------------------------------------------------------

static struct {
    bool ready;
    uint8_t f_lut[256];
    uint8_t b_lut[256];
} g_ecc;

static void EccInitTables(void) {
    if (g_ecc.ready) {
        return;
    }
    for (uint32_t i = 0; i < 256u; ++i) {
        const uint8_t j = (uint8_t)((i << 1) ^ ((i & 0x80u) ? 0x11Du : 0u));
        g_ecc.f_lut[i] = j;
        g_ecc.b_lut[i ^ j] = (uint8_t)i;
    }
    g_ecc.ready = true;
}

static void EccWritePq(const uint8_t *src, uint32_t major_count, uint32_t minor_count,
                       uint32_t major_mult, uint32_t minor_inc, uint8_t *dest) {
    const uint32_t size = major_count * minor_count;
    for (uint32_t major = 0; major < major_count; ++major) {
        uint32_t idx = (major >> 1) * major_mult + (major & 1u);
        uint8_t ecc_a = 0, ecc_b = 0;
        for (uint32_t minor = 0; minor < minor_count; ++minor) {
            const uint8_t temp = src[idx];
            idx += minor_inc;
            if (idx >= size) {
                idx -= size;
            }
            ecc_a ^= temp;
            ecc_b ^= temp;
            ecc_a = g_ecc.f_lut[ecc_a];
        }
        ecc_a = g_ecc.b_lut[g_ecc.f_lut[ecc_a] ^ ecc_b];
        dest[major] = ecc_a;
        dest[major + major_count] = (uint8_t)(ecc_a ^ ecc_b);
    }
}

void ArchiveCdEccGenerate(uint8_t sector[2352]) {
    EccInitTables();
    // 12-byte ECMA-130 Mode 1 sync pattern: 00 FF*10 00
    sector[0] = 0x00u;
    memset(sector + 1u, 0xFF, 10u);
    sector[11] = 0x00u;
    // P parity: 86 * 2 = 172 bytes at offset 2076
    EccWritePq(sector + 12u, 86u, 24u, 2u, 86u, sector + 2076u);
    // Q parity: 52 * 2 = 104 bytes at offset 2248
    EccWritePq(sector + 12u, 52u, 43u, 86u, 88u, sector + 2248u);
}

bool ArchiveCdEccVerify(const uint8_t sector[2352]) {
    uint8_t p[172], q[104];
    EccInitTables();
    EccWritePq(sector + 12u, 86u, 24u, 2u, 86u, p);
    EccWritePq(sector + 12u, 52u, 43u, 86u, 88u, q);
    return memcmp(p, sector + 2076u, 172u) == 0 && memcmp(q, sector + 2248u, 104u) == 0;
}

// ---- MAME CHD v3/v4/v5 header parser --------------------------------------------------------

int32_t ArchiveChdParseHeader(const uint8_t *buf, size_t len, ArchiveChdHeader *out) {
    if (len < 16u || memcmp(buf, "MComprHD", 8u) != 0) {
        return ARCH_E_FORMAT;
    }
    const uint32_t hlen = RdBe32(buf + 8u);
    const uint32_t ver = RdBe32(buf + 12u);
    if (hlen > len) {
        return ARCH_E_FORMAT;
    }
    memset(out, 0, sizeof(*out));
    out->version = ver;
    out->header_len = hlen;
    if (ver == 3u) {
        if (hlen != 120u) {
            return ARCH_E_FORMAT;
        }
        out->compressors[0] = RdBe32(buf + 20u);
        out->logical_bytes = RdBe64(buf + 28u);
        out->hunk_bytes = RdBe32(buf + 76u);
        out->map_offset = 120u;
    } else if (ver == 4u) {
        if (hlen != 108u) {
            return ARCH_E_FORMAT;
        }
        out->compressors[0] = RdBe32(buf + 20u);
        out->logical_bytes = RdBe64(buf + 28u);
        out->hunk_bytes = RdBe32(buf + 44u);
        out->map_offset = 108u;
    } else if (ver == 5u) {
        if (hlen != 124u) {
            return ARCH_E_FORMAT;
        }
        for (int i = 0; i < 4; ++i) {
            out->compressors[i] = RdBe32(buf + 16u + (size_t)i * 4u);
        }
        out->logical_bytes = RdBe64(buf + 32u);
        out->map_offset = RdBe64(buf + 40u);
        out->hunk_bytes = RdBe32(buf + 56u);
        out->unit_bytes = RdBe32(buf + 60u);
    } else {
        return ARCH_E_FORMAT;
    }
    if (out->hunk_bytes == 0u) {
        return ARCH_E_FORMAT;
    }
    return ARCH_OK;
}
