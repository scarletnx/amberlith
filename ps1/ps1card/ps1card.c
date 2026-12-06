// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ps1card.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "report.h"

static const char *const SUITE = "ps1card";

static const char *const NAME_MADE =
    "a file of a 20-character name made on the card in slot 1 is found by firstfile2 under that name";
static const char *const NAME_GONE =
    "erase takes that file off the card in slot 1, which then lists the files it had before";

// The file the suite makes: 20 characters, the most a directory frame holds ([PSXSPX] "Memory Card
// Data Format"), in a game's form (B, a region, a product code, a name) with a product code no game
// has. A name that long ends at its 20th character, so a direntry's 00h after it is the attribute's
// low byte; a game that compares a direntry with the name it made took its new file for missing
// when a machine wrote the attribute over that 00h.
#define PC_NAME "BAAMBR-00001AMBERTST"
static const char PATH[] = "bu00:" PC_NAME;
constexpr size_t PC_NAME_MAX = 20u;
constexpr uint32_t PC_BLOCKS = 15u;
constexpr uint32_t PC_BLOCK = 0x2000u;
// open's mode: bit 1 write, bit 9 make the file, bits 16-31 its blocks, one
constexpr uint32_t PC_CREATE_ONE = 0x10202u;
// _card_wait's answer when the slot's card never answered: no card ([PSXSPX] "B(5Ch) _card_status")
constexpr uint32_t PC_STATUS_TIMEOUT = 0x11u;

typedef struct {
    char name[PC_NAME_MAX + 1u];
    uint32_t size;
} PcFile;

static struct {
    PcFile before[PC_BLOCKS];
    PcFile after[PC_BLOCKS];
    uint32_t files;
    uint32_t status;
    bool started;
    bool made;
} g_ps1card;

// The name of @p entry into @p out: its bytes up to the first 00h among the 21 from its start ->
// false when none of them is 00h, @p out then its first 20
static bool EntryName(const PcDirEntry *entry, char out[static PC_NAME_MAX + 1u]) {
    const unsigned char *const bytes = (const unsigned char *)entry;
    for (size_t i = 0; i <= PC_NAME_MAX; ++i) {
        out[i] = (char)bytes[i];
        if (bytes[i] == 0u) {
            return true;
        }
    }
    out[PC_NAME_MAX] = '\0';
    return false;
}

// The card's files in slot 1, their names and sizes, into @p files -> how many
static uint32_t List(PcFile files[static PC_BLOCKS]) {
    PcDirEntry entry = {0};
    uint32_t n = 0u;
    for (const PcDirEntry *at = PcFirstFile("bu00:*", &entry); at != nullptr && n < PC_BLOCKS;
         at = PcNextFile(&entry)) {
        EntryName(&entry, files[n].name);
        files[n].size = entry.size;
        ++n;
    }
    return n;
}

// The blocks @p count files of @p files take
static uint32_t Blocks(const PcFile files[static PC_BLOCKS], uint32_t count) {
    uint32_t blocks = 0u;
    for (uint32_t i = 0u; i < count; ++i) {
        blocks += (files[i].size + PC_BLOCK - 1u) / PC_BLOCK;
    }
    return blocks;
}

static void Made(void) {
    if (!ReportStart(SUITE, NAME_MADE)) {
        return;
    }
    // psx-spx's "BIOS Memory Card Functions": InitCARD2, StartCARD2 and _bu_init before the files
    PcInitCard(0u);
    PcStartCard();
    PcBuInit();
    g_ps1card.started = true;
    PcCardInfo(0u);
    g_ps1card.status = PcCardWait(0u);
    char detail[256];
    if (g_ps1card.status == PC_STATUS_TIMEOUT) {
        snprintf(detail, sizeof(detail), "no card in slot 1: _card_info's status is %02lXh, its timeout",
                 (unsigned long)g_ps1card.status);
        ReportSkip(SUITE, NAME_MADE, REPORT_REASON_UNAVAILABLE, detail);
        return;
    }
    g_ps1card.files = List(g_ps1card.before);
    const uint32_t used = Blocks(g_ps1card.before, g_ps1card.files);
    for (uint32_t i = 0u; i < g_ps1card.files; ++i) {
        if (strcmp(g_ps1card.before[i].name, PC_NAME) == 0) {
            snprintf(detail, sizeof(detail),
                     "the card in slot 1 already holds a file named %s: the case makes and erases only a "
                     "file of its own",
                     PC_NAME);
            ReportSkip(SUITE, NAME_MADE, REPORT_REASON_UNAVAILABLE, detail);
            return;
        }
    }
    if (used >= PC_BLOCKS) {
        snprintf(detail, sizeof(detail), "the card in slot 1 is full: its %lu files take %lu of its %lu blocks",
                 (unsigned long)g_ps1card.files, (unsigned long)used, (unsigned long)PC_BLOCKS);
        ReportSkip(SUITE, NAME_MADE, REPORT_REASON_UNAVAILABLE, detail);
        return;
    }
    const int32_t fd = PcOpen(PATH, PC_CREATE_ONE);
    if (fd < 0) {
        snprintf(detail, sizeof(detail),
                 "open(\"%s\", %05lXh) gave %ld, error %02lXh, on a card of %lu files and %lu free blocks "
                 "(_card_info's status %02lXh)",
                 PATH, (unsigned long)PC_CREATE_ONE, (long)fd, (unsigned long)PcGetErrno(),
                 (unsigned long)g_ps1card.files, (unsigned long)(PC_BLOCKS - used),
                 (unsigned long)g_ps1card.status);
        ReportCase(SUITE, NAME_MADE, CHECK_EXACT, false, detail);
        return;
    }
    g_ps1card.made = true;
    PcClose(fd);
    // what firstfile2 leaves past the name shows, so the entry starts as bytes no answer has
    PcDirEntry entry;
    memset(&entry, 0xEE, sizeof(entry));
    const PcDirEntry *const found = PcFirstFile(PATH, &entry);
    char name[PC_NAME_MAX + 1u] = {0};
    const bool ended = found != nullptr && EntryName(&entry, name);
    const bool passed = ended && strcmp(name, PC_NAME) == 0 && entry.size == PC_BLOCK;
    if (found == nullptr) {
        snprintf(detail, sizeof(detail), "firstfile2(\"%s\") found no file after open made it", PATH);
    } else if (!ended) {
        snprintf(detail, sizeof(detail),
                 "the direntry's name has no 00h in its first 21 bytes: \"%s\" goes on into the attribute, "
                 "whose low byte is %02Xh",
                 name, (unsigned)((const unsigned char *)&entry)[PC_NAME_MAX]);
    } else {
        snprintf(detail, sizeof(detail), "the direntry names \"%s\" of %lXh bytes, for \"%s\" of %lXh", name,
                 (unsigned long)entry.size, PC_NAME, (unsigned long)PC_BLOCK);
    }
    ReportCase(SUITE, NAME_MADE, CHECK_EXACT, passed, passed ? nullptr : detail);
}

static void Gone(void) {
    if (!ReportStart(SUITE, NAME_GONE)) {
        return;
    }
    if (!g_ps1card.made) {
        ReportSkip(SUITE, NAME_GONE, REPORT_REASON_DEPENDS, "the case before made no file to erase");
        return;
    }
    char detail[256];
    const int32_t erased = PcErase(PATH);
    if (erased != 1) {
        snprintf(detail, sizeof(detail),
                 "erase(\"%s\") gave %ld, error %02lXh: the file %s stays on the card in slot 1", PATH,
                 (long)erased, (unsigned long)PcGetErrno(), PC_NAME);
        ReportCase(SUITE, NAME_GONE, CHECK_EXACT, false, detail);
        return;
    }
    const uint32_t files = List(g_ps1card.after);
    uint32_t differ = files == g_ps1card.files ? files : 0u;
    for (uint32_t i = 0u; i < files && i < g_ps1card.files; ++i) {
        if (strcmp(g_ps1card.after[i].name, g_ps1card.before[i].name) != 0 ||
            g_ps1card.after[i].size != g_ps1card.before[i].size) {
            differ = i;
            break;
        }
    }
    const bool passed = files == g_ps1card.files && differ == files;
    if (files != g_ps1card.files) {
        snprintf(detail, sizeof(detail), "the card in slot 1 lists %lu files after the erase, %lu before",
                 (unsigned long)files, (unsigned long)g_ps1card.files);
    } else if (!passed) {
        snprintf(detail, sizeof(detail), "its file %lu is \"%s\" of %lXh bytes after the erase, \"%s\" of %lXh before",
                 (unsigned long)differ, g_ps1card.after[differ].name, (unsigned long)g_ps1card.after[differ].size,
                 g_ps1card.before[differ].name, (unsigned long)g_ps1card.before[differ].size);
    }
    ReportCase(SUITE, NAME_GONE, CHECK_EXACT, passed, passed ? nullptr : detail);
}

void RunPs1Card(void) {
    Made();
    Gone();
    if (g_ps1card.started) {
        PcStopCard();
    }
}
