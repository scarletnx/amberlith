// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dreamcast platform log and JSONL reporter: writes every line both to the
// SH-4 SCIF serial port (57600 8N1) and into the AMBRLOG1 64 KiB uncached
// P2 RAM ring buffer at 0xACFF0000..0xACFFFFFF.

#include <stddef.h>
#include <stdint.h>

#include "dc_io.h"

/* Freestanding memory helpers required by GCC -O2 zero/copy lowering under -nostdlib. */
[[gnu::used]] void *memset(void *dst, int ch, size_t n) {
    uint8_t *out = (uint8_t *)dst;
    const uint8_t byte = (uint8_t)ch;
    for (size_t i = 0u; i < n; ++i) {
        out[i] = byte;
    }
    return dst;
}

[[gnu::used]] void *memcpy(void *restrict dst, const void *restrict src, size_t n) {
    uint8_t *out = (uint8_t *)dst;
    const uint8_t *in = (const uint8_t *)src;
    for (size_t i = 0u; i < n; ++i) {
        out[i] = in[i];
    }
    return dst;
}

constexpr uint16_t SCIF_TDFE = 0x0020u;
constexpr uint16_t SCIF_TEND = 0x0040u;
constexpr uint32_t SCIF_SPIN_LIMIT = 65536u;
constexpr size_t DC_LINE_MAX = 384u;

static const char DC_LOG_MARK[8] = { 'A', 'M', 'B', 'R', 'L', 'O', 'G', '1' };

static struct {
    bool started;
    uint32_t at;
    bool wrapped;
    uint32_t passed;
    uint32_t failed;
    uint32_t skipped;
} g_platform_dc;

typedef struct {
    char *buf;
    size_t cap;
    size_t len;
} DcBuf;

static void ScifInit(void) {
    SH4_SCSCR2 = 0x0000u;
    SH4_SCFCR2 = 0x0006u;
    SH4_SCSMR2 = 0x0000u;
    SH4_SCBRR2 = 26u; // 57600 bps at Pphi = 50 MHz
    for (volatile uint32_t i = 0; i < 4096u; ++i) {
    }
    SH4_SCFCR2 = 0x0000u;
    SH4_SCSPTR2 = 0x0000u;
    [[maybe_unused]] const uint16_t fsr_read = SH4_SCFSR2;
    SH4_SCFSR2 = 0x0060u;
    [[maybe_unused]] const uint16_t lsr_read = SH4_SCLSR2;
    SH4_SCLSR2 = 0x0000u;
    SH4_SCSCR2 = 0x0030u; // TE | RE
}

static void ScifPutChar(uint8_t ch) {
    for (uint32_t i = 0; i < SCIF_SPIN_LIMIT; ++i) {
        if ((SH4_SCFSR2 & SCIF_TDFE) != 0u) {
            break;
        }
    }
    SH4_SCFTDR2 = ch;
    SH4_SCFSR2 &= (uint16_t)~(SCIF_TDFE | SCIF_TEND);
}

static void ScifFlush(void) {
    for (uint32_t i = 0; i < SCIF_SPIN_LIMIT; ++i) {
        if ((SH4_SCFSR2 & SCIF_TEND) != 0u) {
            break;
        }
    }
}

static void RamLogWriteHead(void) {
    for (uint32_t i = 0; i < 8u; ++i) {
        DC_RAM_LOG_BASE[i] = (uint8_t)DC_LOG_MARK[i];
    }
    for (uint32_t i = 0; i < 4u; ++i) {
        DC_RAM_LOG_BASE[8u + i] = (uint8_t)(g_platform_dc.at >> (8u * i));
    }
    DC_RAM_LOG_BASE[12] = g_platform_dc.wrapped ? 1u : 0u;
    DC_RAM_LOG_BASE[13] = 0u;
    DC_RAM_LOG_BASE[14] = 0u;
    DC_RAM_LOG_BASE[15] = 0u;
}

static void RamLogAppend(const char *bytes, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        DC_RAM_LOG_BASE[DC_RAM_LOG_HEAD + g_platform_dc.at] = (uint8_t)bytes[i];
        if (++g_platform_dc.at == DC_RAM_LOG_RING) {
            g_platform_dc.at = 0u;
            g_platform_dc.wrapped = true;
        }
    }
}

void DcLogLine(const char *line) {
    if (line == nullptr) {
        return;
    }
    if (!g_platform_dc.started) {
        g_platform_dc.started = true;
        ScifInit();
        RamLogWriteHead();
    }
    size_t len = 0;
    while (line[len] != '\0') {
        ScifPutChar((uint8_t)line[len]);
        ++len;
    }
    ScifPutChar('\n');
    ScifFlush();
    RamLogAppend(line, len);
    RamLogAppend("\n", 1u);
    RamLogWriteHead();
}

static void BufPutChar(DcBuf *out, char ch) {
    if (out->len + 1u < out->cap) {
        out->buf[out->len++] = ch;
        out->buf[out->len] = '\0';
    }
}

static void BufPutRaw(DcBuf *out, const char *s) {
    if (s == nullptr) {
        return;
    }
    for (size_t i = 0; s[i] != '\0'; ++i) {
        BufPutChar(out, s[i]);
    }
}

static void BufPutJsonStr(DcBuf *out, const char *s) {
    if (s == nullptr) {
        return;
    }
    for (size_t i = 0; s[i] != '\0'; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') {
            BufPutChar(out, '\\');
            BufPutChar(out, (char)c);
        } else if (c == '\n') {
            BufPutChar(out, '\\');
            BufPutChar(out, 'n');
        } else if (c < 0x20u) {
            BufPutChar(out, ' ');
        } else {
            BufPutChar(out, (char)c);
        }
    }
}

static void BufPutHex(DcBuf *out, uint32_t v) {
    static const char HEX[] = "0123456789ABCDEF";
    BufPutRaw(out, "0x");
    bool started = false;
    for (uint32_t step = 0; step < 8u; ++step) {
        const uint32_t shift = (7u - step) * 4u;
        const uint32_t digit = (v >> shift) & 0xFu;
        if (digit != 0u || started || step == 7u) {
            BufPutChar(out, HEX[digit]);
            started = true;
        }
    }
}

static void BufPutDec(DcBuf *out, uint32_t v) {
    static const uint32_t POW10[] = {
        1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
        10000u, 1000u, 100u, 10u, 1u,
    };
    bool started = false;
    for (size_t i = 0; i < sizeof(POW10) / sizeof(POW10[0]); ++i) {
        uint32_t d = 0u;
        while (v >= POW10[i]) {
            v -= POW10[i];
            ++d;
        }
        if (d != 0u || started || i == 9u) {
            BufPutChar(out, (char)('0' + d));
            started = true;
        }
    }
}

void DcNote(const char *text) {
    char raw[DC_LINE_MAX] = { 0 };
    DcBuf b = { .buf = raw, .cap = sizeof(raw), .len = 0u };
    BufPutRaw(&b, "{\"type\":\"note\",\"text\":\"");
    BufPutJsonStr(&b, text);
    BufPutRaw(&b, "\"}");
    DcLogLine(raw);
}

void DcCheckTier(const char *suite, const char *name, const char *tier, bool pass,
                 uint32_t got, uint32_t want) {
    if (pass) {
        ++g_platform_dc.passed;
    } else {
        ++g_platform_dc.failed;
    }
    char raw[DC_LINE_MAX] = { 0 };
    DcBuf b = { .buf = raw, .cap = sizeof(raw), .len = 0u };
    BufPutRaw(&b, "{\"type\":\"case\",\"suite\":\"");
    BufPutJsonStr(&b, suite);
    BufPutRaw(&b, "\",\"name\":\"");
    BufPutJsonStr(&b, name);
    BufPutRaw(&b, "\",\"tier\":\"");
    BufPutJsonStr(&b, tier != nullptr ? tier : "exact");
    BufPutRaw(&b, "\",\"expected_from\":\"spec\",\"result\":\"");
    BufPutRaw(&b, pass ? "pass" : "fail");
    BufPutRaw(&b, "\",\"detail\":\"got=");
    BufPutHex(&b, got);
    BufPutRaw(&b, " want=");
    BufPutHex(&b, want);
    BufPutRaw(&b, "\"}");
    DcLogLine(raw);
}

void DcCheck(const char *suite, const char *name, bool pass, uint32_t got, uint32_t want) {
    DcCheckTier(suite, name, "exact", pass, got, want);
}

void DcSkip(const char *suite, const char *name, const char *reason, const char *detail) {
    ++g_platform_dc.skipped;
    char raw[DC_LINE_MAX] = { 0 };
    DcBuf b = { .buf = raw, .cap = sizeof(raw), .len = 0u };
    BufPutRaw(&b, "{\"type\":\"case\",\"suite\":\"");
    BufPutJsonStr(&b, suite);
    BufPutRaw(&b, "\",\"name\":\"");
    BufPutJsonStr(&b, name);
    BufPutRaw(&b, "\",\"tier\":\"none\",\"result\":\"skip\",\"reason\":\"");
    BufPutJsonStr(&b, reason != nullptr ? reason : "unavailable");
    BufPutRaw(&b, "\",\"detail\":\"");
    BufPutJsonStr(&b, detail != nullptr ? detail : "");
    BufPutRaw(&b, "\"}");
    DcLogLine(raw);
}

void DcReportSummary(void) {
    char raw[DC_LINE_MAX] = { 0 };
    DcBuf b = { .buf = raw, .cap = sizeof(raw), .len = 0u };
    BufPutRaw(&b, "{\"type\":\"summary\",\"passed\":");
    BufPutDec(&b, g_platform_dc.passed);
    BufPutRaw(&b, ",\"failed\":");
    BufPutDec(&b, g_platform_dc.failed);
    BufPutRaw(&b, ",\"skipped\":");
    BufPutDec(&b, g_platform_dc.skipped);
    BufPutRaw(&b, ",\"crashed\":0}");
    DcLogLine(raw);

    raw[0] = '\0';
    b.len = 0u;
    BufPutRaw(&b, "AMBERLITH DONE passed=");
    BufPutDec(&b, g_platform_dc.passed);
    BufPutRaw(&b, " failed=");
    BufPutDec(&b, g_platform_dc.failed);
    BufPutRaw(&b, " skipped=");
    BufPutDec(&b, g_platform_dc.skipped);
    BufPutRaw(&b, " crashed=0");
    DcLogLine(raw);
}

uint32_t DcPassed(void) {
    return g_platform_dc.passed;
}

uint32_t DcFailed(void) {
    return g_platform_dc.failed;
}

uint32_t DcSkipped(void) {
    return g_platform_dc.skipped;
}
