// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../patchref.h"
#include "../report.h"
#include "tests.h"

// Portable binary and text patcher reference checks: IPS (24-bit), IPS32 (32-bit) with
// header-skip straddling and atomic OOB refusal, and PCHTXT (@nsobid-, @enabled/@disabled,
// @flag offset_shift, @little/@big, quoted escapes, @stop, and atomic OOB refusal).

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

static bool AllEq(const uint8_t *p, size_t n, uint8_t val) {
    for (size_t i = 0; i < n; ++i) {
        if (p[i] != val) {
            return false;
        }
    }
    return true;
}

static void CheckIps(void) {
    uint8_t mem[0x200];
    uint8_t p1[25];
    DecodeHex("504154434800001000041122334400002000000006AA454F46", p1, 25u);
    memset(mem, 0, sizeof(mem));
    const bool flat_ok = PatchIpsApply(p1, 25u, mem, sizeof(mem), 0u) == 0 &&
                         mem[0x10] == 0x11u && mem[0x11] == 0x22u && mem[0x12] == 0x33u &&
                         mem[0x13] == 0x44u && mem[0x14] == 0u && AllEq(mem + 0x20, 6u, 0xAAu) &&
                         mem[0x26] == 0u && mem[0] == 0u;

    // IPS with header-skip 0x100: skipped header write, straddle at 0xFE..0x101, standard, RLE
    uint8_t p2[41];
    DecodeHex("50415443480000400002DEAD0000FE00041122334400010400041F2003D500011000000003AA454F46",
              p2, 41u);
    memset(mem, 0, sizeof(mem));
    const bool skip_ok = PatchIpsApply(p2, 41u, mem, sizeof(mem), 0x100u) == 0 &&
                         mem[0] == 0x33u && mem[1] == 0x44u && mem[2] == 0u &&
                         mem[4] == 0x1Fu && mem[5] == 0x20u && mem[6] == 0x03u &&
                         mem[7] == 0xD5u && AllEq(mem + 0x10, 3u, 0xAAu) && mem[0x40] == 0u;

    // IPS32 with header-skip 0x100 and 0
    uint8_t p3[27];
    DecodeHex("4950533332000001200003A1B2C300000130000000045545454F46", p3, 27u);
    memset(mem, 0, sizeof(mem));
    const bool ips32_skip = PatchIpsApply(p3, 27u, mem, sizeof(mem), 0x100u) == 0 &&
                            mem[0x20] == 0xA1u && mem[0x21] == 0xB2u && mem[0x22] == 0xC3u &&
                            AllEq(mem + 0x30, 4u, 0x55u);
    memset(mem, 0, sizeof(mem));
    const bool ips32_flat = PatchIpsApply(p3, 27u, mem, sizeof(mem), 0u) == 0 &&
                            mem[0x120] == 0xA1u && mem[0x121] == 0xB2u && mem[0x122] == 0xC3u &&
                            AllEq(mem + 0x130, 4u, 0x55u);

    // OOB atomicity: earlier record must not be written
    uint8_t p4[24];
    DecodeHex("50415443480000100002CAFE0001FF000401020304454F46", p4, 24u);
    memset(mem, 0, sizeof(mem));
    const bool oob_ok = PatchIpsApply(p4, 24u, mem, sizeof(mem), 0u) == -1 &&
                        AllEq(mem, sizeof(mem), 0u);

    CHECK_TRUE(SUITE, "patch: IPS and IPS32 standard, RLE, header-skip straddle and OOB atomicity",
               CHECK_NONE, flat_ok && skip_ok && ips32_skip && ips32_flat && oob_ok,
               "flat=%d skip=%d ips32=%d/%d oob=%d", (int)flat_ok, (int)skip_ok, (int)ips32_skip,
               (int)ips32_flat, (int)oob_ok);
}

static void CheckPchtxt(void) {
    static const char DOC[] =
        "@nsobid-0123456789ABCDEF\n"
        "@flag print_values\n"
        "@flag offset_shift 0x100\n"
        "@little\n"
        "@disabled\n"
        "00000040 DEADBEEF // disabled must not write\n"
        "@enabled\n"
        "00000050 11223344 # comment\n"
        "00000050 55667788 // overwrites same offset (little-endian)\n"
        "@big\n"
        "@flag offset_shift -0x10\n"
        "00000170 \"hi\\n\"\n"
        "@stop\n"
        "00000050 FFFFFFFF\n"
        "@invalid_after_stop\n";
    uint8_t bid[32];
    const int32_t bid_rc = PatchPchtxtBuildId((const uint8_t *)DOC, sizeof(DOC) - 1u, bid);
    const bool bid_ok = bid_rc == 1 && bid[0] == 0x01u && bid[7] == 0xEFu && bid[8] == 0u &&
                        bid[31] == 0u;

    uint8_t mem[0x200];
    memset(mem, 0, sizeof(mem));
    const int32_t rc = PatchPchtxtApply((const uint8_t *)DOC, sizeof(DOC) - 1u, mem, sizeof(mem),
                                        0x100u);
    // @little reverses 55667788 -> 88 77 66 55 at 0x50 + 0x100 - 0x100 = 0x50;
    // string "hi\n" at 0x170 - 0x10 - 0x100 = 0x60
    const bool doc_ok = rc == 0 && AllEq(mem + 0x40, 4u, 0u) &&
                        mem[0x50] == 0x88u && mem[0x51] == 0x77u && mem[0x52] == 0x66u &&
                        mem[0x53] == 0x55u && mem[0x54] == 0u &&
                        mem[0x60] == 'h' && mem[0x61] == 'i' && mem[0x62] == '\n' &&
                        mem[0x63] == 0u;

    // Flat PCHTXT without build ID + OOB atomicity
    static const char FLAT[] = "@enabled\n00000008 AABB\n0000000A CCDD\n";
    static const char OOB[] = "@enabled\n00000160 CAFE\n00000300 BEEF\n";
    const bool nobid_ok = PatchPchtxtBuildId((const uint8_t *)FLAT, sizeof(FLAT) - 1u, bid) == 0;
    memset(mem, 0, sizeof(mem));
    const bool flat_ok = PatchPchtxtApply((const uint8_t *)FLAT, sizeof(FLAT) - 1u, mem,
                                          sizeof(mem), 0u) == 0 &&
                         mem[8] == 0xAAu && mem[9] == 0xBBu && mem[10] == 0xCCu &&
                         mem[11] == 0xDDu && mem[12] == 0u;
    memset(mem, 0, sizeof(mem));
    const bool oob_ok = PatchPchtxtApply((const uint8_t *)OOB, sizeof(OOB) - 1u, mem, sizeof(mem),
                                         0u) == -1 &&
                        AllEq(mem, sizeof(mem), 0u);

    CHECK_TRUE(SUITE, "patch: PCHTXT build ID, flags, endianness, strings, @stop and OOB atomicity",
               CHECK_NONE, bid_ok && doc_ok && nobid_ok && flat_ok && oob_ok,
               "bid=%d doc=%d nobid=%d flat=%d oob=%d", (int)bid_ok, (int)doc_ok, (int)nobid_ok,
               (int)flat_ok, (int)oob_ok);
}

void RunReferencePatch(void) {
    CheckIps();
    CheckPchtxt();
}
