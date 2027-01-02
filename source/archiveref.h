// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_ARCHIVEREF_H
#define AMBERLITH_ARCHIVEREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    ARCH_OK = 0,
    ARCH_E_FORMAT = -1,
    ARCH_E_NOTFOUND = -2,
};

// ---- XDVDFS ---------------------------------------------------------------------------------

typedef struct {
    const uint8_t *img;
    size_t img_len;
    uint32_t root_lba;
    uint32_t root_size;
} ArchiveXdvdfs;

typedef struct {
    uint32_t lba;
    uint32_t size;
    uint8_t attr;
} ArchiveXdvdfsEntry;

int32_t ArchiveXdvdfsOpen(const uint8_t *img, size_t img_len, ArchiveXdvdfs *out);
int32_t ArchiveXdvdfsLookup(const ArchiveXdvdfs *vol, const char *path, ArchiveXdvdfsEntry *out);
int32_t ArchiveXdvdfsRead(const ArchiveXdvdfs *vol, const ArchiveXdvdfsEntry *ent, uint32_t off,
                          uint8_t *dst, uint32_t len);

// ---- ISO 9660 (ECMA-119) --------------------------------------------------------------------

typedef struct {
    const uint8_t *img;
    size_t img_len;
    uint32_t root_lba;
    uint32_t root_size;
} ArchiveIso;

typedef struct {
    uint32_t lba;
    uint32_t size;
    uint8_t flags;
} ArchiveIsoEntry;

int32_t ArchiveIsoOpen(const uint8_t *img, size_t img_len, ArchiveIso *out);
int32_t ArchiveIsoLookup(const ArchiveIso *vol, const char *path, ArchiveIsoEntry *out);
int32_t ArchiveIsoRead(const ArchiveIso *vol, const ArchiveIsoEntry *ent, uint32_t off,
                       uint8_t *dst, uint32_t len);

// ---- ECMA-130 CD-ROM Mode 1 P/Q ECC ---------------------------------------------------------

void ArchiveCdEccGenerate(uint8_t sector[2352]);
bool ArchiveCdEccVerify(const uint8_t sector[2352]);

// ---- MAME CHD v3/v4/v5 header parser --------------------------------------------------------

typedef struct {
    uint32_t version;
    uint32_t header_len;
    uint32_t hunk_bytes;
    uint32_t unit_bytes;
    uint64_t logical_bytes;
    uint64_t map_offset;
    uint32_t compressors[4];
} ArchiveChdHeader;

int32_t ArchiveChdParseHeader(const uint8_t *buf, size_t len, ArchiveChdHeader *out);

#endif
