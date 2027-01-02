// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "nvdecvicref.h"

uint32_t Host1xSetClass(uint16_t class_id, uint16_t offset, uint8_t mask) {
    return (HOST1X_OP_SETCLASS << 28) |
           (((uint32_t)offset & 0xFFFu) << 16) |
           (((uint32_t)class_id & 0x3FFu) << 6) |
           ((uint32_t)mask & 0x3Fu);
}

uint32_t Host1xOpcodeCount(uint8_t opcode, uint16_t offset, uint16_t count) {
    return (((uint32_t)opcode & 0xFu) << 28) |
           (((uint32_t)offset & 0xFFFu) << 16) |
           (uint32_t)count;
}

uint32_t Host1xImm(uint16_t offset, uint16_t imm12) {
    return (HOST1X_OP_IMM << 28) |
           (((uint32_t)offset & 0xFFFu) << 16) |
           ((uint32_t)imm12 & 0xFFFu);
}

bool Host1xSyncptReached(uint32_t current, uint32_t threshold) {
    return (int32_t)(current - threshold) >= 0;
}

bool NvdecVicEncodeIova(uint64_t iova, uint32_t *out_arg) {
    if ((iova & 0xFFull) != 0ull) {
        return false;
    }
    const uint64_t shifted = iova >> 8;
    if (shifted > 0xFFFFFFFFull) {
        return false;
    }
    *out_arg = (uint32_t)shifted;
    return true;
}

uint32_t DcRgb565ToRgba(uint16_t h) {
    const uint32_t r5 = (uint32_t)((h >> 11) & 0x1Fu);
    const uint32_t g6 = (uint32_t)((h >> 5) & 0x3Fu);
    const uint32_t b5 = (uint32_t)(h & 0x1Fu);
    const uint32_t r = (r5 << 3) | (r5 >> 2);
    const uint32_t g = (g6 << 2) | (g6 >> 4);
    const uint32_t b = (b5 << 3) | (b5 >> 2);
    return r | (g << 8) | (b << 16) | 0xFF000000u;
}

uint8_t DcMul255(uint8_t a, uint8_t b) {
    const uint32_t x = (uint32_t)a * (uint32_t)b + 128u;
    return (uint8_t)((x + (x >> 8)) >> 8);
}

static uint8_t Clamp255(uint32_t v) {
    return v > 255u ? 255u : (uint8_t)v;
}

uint32_t DcBlendOver(uint32_t src, uint32_t dst, bool premult) {
    const uint8_t sr = (uint8_t)(src & 0xFFu);
    const uint8_t sg = (uint8_t)((src >> 8) & 0xFFu);
    const uint8_t sb = (uint8_t)((src >> 16) & 0xFFu);
    const uint8_t sa = (uint8_t)((src >> 24) & 0xFFu);
    const uint8_t dr = (uint8_t)(dst & 0xFFu);
    const uint8_t dg = (uint8_t)((dst >> 8) & 0xFFu);
    const uint8_t db = (uint8_t)((dst >> 16) & 0xFFu);
    const uint8_t inv = (uint8_t)(255u - sa);
    const uint8_t out_r = Clamp255((uint32_t)(premult ? sr : DcMul255(sr, sa)) + DcMul255(dr, inv));
    const uint8_t out_g = Clamp255((uint32_t)(premult ? sg : DcMul255(sg, sa)) + DcMul255(dg, inv));
    const uint8_t out_b = Clamp255((uint32_t)(premult ? sb : DcMul255(sb, sa)) + DcMul255(db, inv));
    return (uint32_t)out_r | ((uint32_t)out_g << 8) | ((uint32_t)out_b << 16) | ((uint32_t)sa << 24);
}

uint32_t DcBlendK1(uint32_t src, uint32_t dst, uint8_t k1) {
    const uint8_t inv = (uint8_t)(255u - k1);
    const uint8_t out_r = Clamp255((uint32_t)DcMul255((uint8_t)(src & 0xFFu), k1) +
                                   DcMul255((uint8_t)(dst & 0xFFu), inv));
    const uint8_t out_g = Clamp255((uint32_t)DcMul255((uint8_t)((src >> 8) & 0xFFu), k1) +
                                   DcMul255((uint8_t)((dst >> 8) & 0xFFu), inv));
    const uint8_t out_b = Clamp255((uint32_t)DcMul255((uint8_t)((src >> 16) & 0xFFu), k1) +
                                   DcMul255((uint8_t)((dst >> 16) & 0xFFu), inv));
    return (uint32_t)out_r | ((uint32_t)out_g << 8) | ((uint32_t)out_b << 16) | ((uint32_t)k1 << 24);
}

uint32_t DcHashRgbaWords(const uint32_t *pixels, size_t count) {
    uint32_t h = 0x811C9DC5u;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t p = pixels[i];
        for (uint32_t k = 0; k < 4u; ++k) {
            h = (h ^ ((p >> (8u * k)) & 0xFFu)) * 0x01000193u;
        }
    }
    return h;
}
