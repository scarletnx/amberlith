// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// The PS1 BIOS's memory card files (docs/families/Fs.md, "ps1card"): a file the suite makes on the
// card in slot 1, found again by its name, then erased. It touches no other file, and none at all
// on a card that has no room or already holds a file of its name.

/// A direntry of firstfile2 and nextfile, as psx-spx's "BIOS File Functions" gives it
typedef struct {
    char name[20];
    uint32_t attribute;
    uint32_t size;
    uint32_t next;
    uint32_t sector;
    uint32_t reserved;
} PcDirEntry;
static_assert(sizeof(PcDirEntry) == 0x28u, "psx-spx's direntry is 28h bytes");

// The BIOS's functions (bios.S): B(32h) open, B(36h) close, B(42h) firstfile2, B(43h) nextfile,
// B(45h) erase, B(4Ah) InitCARD2, B(4Bh) StartCARD2, B(4Ch) StopCARD2, B(54h) _get_errno,
// B(5Dh) _card_wait, A(70h) _bu_init and A(ABh) _card_info
int32_t PcOpen(const char *name, uint32_t mode);
int32_t PcClose(int32_t fd);
PcDirEntry *PcFirstFile(const char *name, PcDirEntry *entry);
PcDirEntry *PcNextFile(PcDirEntry *entry);
int32_t PcErase(const char *name);
void PcInitCard(uint32_t pad_enable);
void PcStartCard(void);
void PcStopCard(void);
uint32_t PcGetErrno(void);
uint32_t PcCardWait(uint32_t slot);
void PcBuInit(void);
uint32_t PcCardInfo(uint32_t port);

/// The suite: its cases, in order, on the card in slot 1
void RunPs1Card(void);
