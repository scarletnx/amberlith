// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mega Drive platform log and JSONL reporter: writes AMBRLOG1 + ring buffer
// into the cartridge's 32 KiB odd-byte SRAM (0x200001..0x20FFFF), matching
// gba/platform_gba.c's layout so emulators with --saves flush the report.

#include <stddef.h>
#include <stdint.h>

#include "md_io.h"

#define MD_SRAM_BYTES 0x8000u
#define MD_LOG_HEAD   16u
#define MD_LOG_RING   (MD_SRAM_BYTES - MD_LOG_HEAD)

static const char MD_LOG_MARK[8] = { 'A', 'M', 'B', 'R', 'L', 'O', 'G', '1' };

volatile uint32_t g_vint_count = 0;
volatile uint32_t g_hint_count = 0;
volatile uint32_t g_trap0_count = 0;

static struct {
    int started;
    uint32_t at;
    uint8_t wrapped;
    uint32_t passed;
    uint32_t failed;
} g_md;

static inline void SramPut(uint32_t idx, uint8_t b) {
    SRAM_BASE[idx * 2u] = b;
}

static void SramWriteHead(void) {
    for (uint32_t i = 0; i < 8u; ++i) {
        SramPut(i, (uint8_t)MD_LOG_MARK[i]);
    }
    for (uint32_t i = 0; i < 4u; ++i) {
        SramPut(8u + i, (uint8_t)(g_md.at >> (8u * i)));
    }
    SramPut(12u, g_md.wrapped);
    SramPut(13u, 0u);
    SramPut(14u, 0u);
    SramPut(15u, 0u);
}

static void SramAppend(const char *s, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        SramPut(MD_LOG_HEAD + g_md.at, (uint8_t)s[i]);
        if (++g_md.at == MD_LOG_RING) {
            g_md.at = 0;
            g_md.wrapped = 1u;
        }
    }
}

void MdLogLine(const char *s) {
    SRAM_CTRL = 1u;
    if (!g_md.started) {
        g_md.started = 1;
        SramWriteHead();
    }
    size_t len = 0;
    while (s[len] != '\0') {
        ++len;
    }
    SramAppend(s, len);
    SramAppend("\n", 1u);
    SramWriteHead();
}

static char *AppendStr(char *p, const char *s) {
    while (*s != '\0') {
        *p++ = *s++;
    }
    return p;
}

static char *AppendHex(char *p, uint32_t v) {
    static const char HEX[] = "0123456789ABCDEF";
    *p++ = '0';
    *p++ = 'x';
    int started = 0;
    for (int shift = 28; shift >= 0; shift -= 4) {
        uint32_t d = (v >> (unsigned)shift) & 0xFu;
        if (d != 0u || started || shift == 0) {
            *p++ = HEX[d];
            started = 1;
        }
    }
    return p;
}

static char *AppendDec(char *p, uint32_t v) {
    static const uint32_t POW10[] = {
        1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
        10000u, 1000u, 100u, 10u, 1u
    };
    int started = 0;
    for (unsigned i = 0; i < 10u; ++i) {
        uint32_t d = 0;
        while (v >= POW10[i]) {
            v -= POW10[i];
            ++d;
        }
        if (d != 0u || started || i == 9u) {
            *p++ = (char)('0' + d);
            started = 1;
        }
    }
    return p;
}

void MdCheck(const char *suite, const char *name, int pass, uint32_t got, uint32_t want) {
    char buf[256];
    char *p = buf;
    if (pass) {
        ++g_md.passed;
    } else {
        ++g_md.failed;
    }
    p = AppendStr(p, "{\"type\":\"case\",\"suite\":\"");
    p = AppendStr(p, suite);
    p = AppendStr(p, "\",\"name\":\"");
    p = AppendStr(p, name);
    p = AppendStr(p, "\",\"status\":\"");
    p = AppendStr(p, pass ? "pass" : "fail");
    p = AppendStr(p, "\",\"got\":\"");
    p = AppendHex(p, got);
    p = AppendStr(p, "\",\"want\":\"");
    p = AppendHex(p, want);
    p = AppendStr(p, "\"}");
    *p = '\0';
    MdLogLine(buf);
}

void MdReportSummary(void) {
    char buf[192];
    char *p = buf;
    p = AppendStr(p, "{\"type\":\"summary\",\"passed\":");
    p = AppendDec(p, g_md.passed);
    p = AppendStr(p, ",\"failed\":");
    p = AppendDec(p, g_md.failed);
    p = AppendStr(p, ",\"skipped\":0,\"crashed\":0}");
    *p = '\0';
    MdLogLine(buf);

    p = buf;
    p = AppendStr(p, "AMBERLITH DONE passed=");
    p = AppendDec(p, g_md.passed);
    p = AppendStr(p, " failed=");
    p = AppendDec(p, g_md.failed);
    p = AppendStr(p, " skipped=0 crashed=0");
    *p = '\0';
    MdLogLine(buf);
}

uint32_t MdPassed(void) { return g_md.passed; }
uint32_t MdFailed(void) { return g_md.failed; }
