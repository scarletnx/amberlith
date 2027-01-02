// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "presentmiscref.h"

#include <math.h>
#include <string.h>

// ---- 1. texfmt: BC7 Mode 6 --------------------------------------------------

static const uint8_t BC7_W4[16] = {
    0u, 4u, 9u, 13u, 17u, 21u, 26u, 30u,
    34u, 38u, 43u, 47u, 51u, 55u, 60u, 64u
};

static int32_t Bc7LsqClamp(int32_t num, int32_t den) {
    int32_t n = num + (den >> 1);
    if (n <= 0) {
        return 0;
    }
    int32_t q = n / den;
    return q > 255 ? 255 : q;
}

static void Bc7PackMode6(uint32_t r0, uint32_t g0, uint32_t b0, uint32_t a0, uint32_t p0,
                         uint32_t r1, uint32_t g1, uint32_t b1, uint32_t a1, uint32_t p1,
                         uint32_t idx_lo, uint32_t idx_hi, uint32_t out[4]) {
    out[0] = 0x40u | ((r0 & 127u) << 7) | ((r1 & 127u) << 14) |
             ((g0 & 127u) << 21) | ((g1 & 15u) << 28);
    out[1] = ((g1 & 127u) >> 4) | ((b0 & 127u) << 3) | ((b1 & 127u) << 10) |
             ((a0 & 127u) << 17) | ((a1 & 127u) << 24) | ((p0 & 1u) << 31);
    out[2] = (p1 & 1u) | ((idx_lo & 7u) << 1) | (idx_lo & 0xFFFFFFF0u);
    out[3] = idx_hi;
}

static void Bc7EncodeConst(uint32_t px0, uint32_t out[4]) {
    uint32_t r = px0 & 255u;
    uint32_t g = (px0 >> 8) & 255u;
    uint32_t b = (px0 >> 16) & 255u;
    uint32_t a = px0 >> 24;
    uint32_t odd_mask = (r & 1u) | ((g & 1u) << 1) | ((b & 1u) << 2) | ((a & 1u) << 3);
    if (odd_mask == 0u || odd_mask == 15u) {
        uint32_t p = r & 1u;
        Bc7PackMode6(r >> 1, g >> 1, b >> 1, a >> 1, p,
                     r >> 1, g >> 1, b >> 1, a >> 1, p, 0u, 0u, out);
    } else if ((r == 0u || g == 0u || b == 0u || a == 0u) &&
               r != 255u && g != 255u && b != 255u && a != 255u) {
        Bc7PackMode6(r >> 1, g >> 1, b >> 1, a >> 1, 0u,
                     (r >> 1) + (r & 1u), (g >> 1) + (g & 1u),
                     (b >> 1) + (b & 1u), (a >> 1) + (a & 1u),
                     1u, 0x55555555u, 0x55555555u, out);
    } else {
        uint32_t r1 = ((r & 1u) == 0u && r > 0u) ? (r >> 1) - 1u : (r >> 1);
        uint32_t g1 = ((g & 1u) == 0u && g > 0u) ? (g >> 1) - 1u : (g >> 1);
        uint32_t b1 = ((b & 1u) == 0u && b > 0u) ? (b >> 1) - 1u : (b >> 1);
        uint32_t a1 = ((a & 1u) == 0u && a > 0u) ? (a >> 1) - 1u : (a >> 1);
        Bc7PackMode6(r >> 1, g >> 1, b >> 1, a >> 1, 1u,
                     r1, g1, b1, a1, 0u, 0x55555555u, 0x55555555u, out);
    }
}

static uint32_t Bc7W64ToIdx4(uint32_t w) {
    uint32_t i0 = (((w & 255u) * 15u) + 32u) >> 6;
    uint32_t i1 = ((((w >> 8) & 255u) * 15u) + 32u) >> 6;
    uint32_t i2 = ((((w >> 16) & 255u) * 15u) + 32u) >> 6;
    uint32_t i3 = (((w >> 24) * 15u) + 32u) >> 6;
    return i0 | (i1 << 4) | (i2 << 8) | (i3 << 12);
}

void PmBc7EncodeDirectMode6(uint32_t e0, uint32_t e1,
                            uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3,
                            uint32_t out[4]) {
    if (e0 == e1) {
        Bc7EncodeConst(e0, out);
        return;
    }
    uint32_t lo0 = Bc7W64ToIdx4(w0) | (Bc7W64ToIdx4(w1) << 16);
    uint32_t hi0 = Bc7W64ToIdx4(w2) | (Bc7W64ToIdx4(w3) << 16);
    bool flip = (lo0 & 8u) != 0u;
    uint32_t lo = flip ? (lo0 ^ 0xFFFFFFFFu) : lo0;
    uint32_t hi = flip ? (hi0 ^ 0xFFFFFFFFu) : hi0;
    uint32_t ep0 = flip ? e1 : e0;
    uint32_t ep1 = flip ? e0 : e1;
    uint32_t r0 = ep0 & 255u, g0 = (ep0 >> 8) & 255u, b0 = (ep0 >> 16) & 255u, a0 = ep0 >> 24;
    uint32_t r1 = ep1 & 255u, g1 = (ep1 >> 8) & 255u, b1 = (ep1 >> 16) & 255u, a1 = ep1 >> 24;
    uint32_t p0, p1;
    if (a0 == 255u && a1 == 255u) {
        p0 = 1u;
        p1 = 1u;
    } else if (a0 == 0u && a1 == 0u) {
        p0 = 0u;
        p1 = 0u;
    } else {
        p0 = ((r0 & 1u) + (g0 & 1u) + (b0 & 1u) + (a0 & 1u)) >= 2u ? 1u : 0u;
        p1 = ((r1 & 1u) + (g1 & 1u) + (b1 & 1u) + (a1 & 1u)) >= 2u ? 1u : 0u;
    }
    Bc7PackMode6(r0 >> 1, g0 >> 1, b0 >> 1, a0 >> 1, p0,
                 r1 >> 1, g1 >> 1, b1 >> 1, a1 >> 1, p1, lo, hi, out);
}

void PmBc7EncodeMode6(const uint32_t px[16], uint32_t out[4]) {
    int32_t min_r = 255, min_g = 255, min_b = 255, min_a = 255;
    int32_t max_r = 0, max_g = 0, max_b = 0, max_a = 0;
    int32_t sum_r = 0, sum_g = 0, sum_b = 0, sum_a = 0;
    for (uint32_t k = 0; k < 16u; ++k) {
        int32_t r = (int32_t)(px[k] & 255u);
        int32_t g = (int32_t)((px[k] >> 8) & 255u);
        int32_t b = (int32_t)((px[k] >> 16) & 255u);
        int32_t a = (int32_t)(px[k] >> 24);
        if (r < min_r) min_r = r;
        if (r > max_r) max_r = r;
        if (g < min_g) min_g = g;
        if (g > max_g) max_g = g;
        if (b < min_b) min_b = b;
        if (b > max_b) max_b = b;
        if (a < min_a) min_a = a;
        if (a > max_a) max_a = a;
        sum_r += r;
        sum_g += g;
        sum_b += b;
        sum_a += a;
    }
    if (min_r == max_r && min_g == max_g && min_b == max_b && min_a == max_a) {
        Bc7EncodeConst(px[0], out);
        return;
    }
    int32_t span_r = max_r - min_r, span_g = max_g - min_g;
    int32_t span_b = max_b - min_b, span_a = max_a - min_a;
    bool const_a = (span_a == 0);
    int32_t axis = 0, best_span = span_r;
    if (span_g > best_span) { axis = 1; best_span = span_g; }
    if (span_b > best_span) { axis = 2; best_span = span_b; }
    if (span_a > best_span) { axis = 3; best_span = span_a; }
    int32_t mr = (sum_r + 8) >> 4, mg = (sum_g + 8) >> 4;
    int32_t mb = (sum_b + 8) >> 4, ma = (sum_a + 8) >> 4;
    int32_t cov_r = 0, cov_g = 0, cov_b = 0, cov_a = 0;
    for (uint32_t k = 0; k < 16u; ++k) {
        int32_t dr = (int32_t)(px[k] & 255u) - mr;
        int32_t dg = (int32_t)((px[k] >> 8) & 255u) - mg;
        int32_t db = (int32_t)((px[k] >> 16) & 255u) - mb;
        int32_t da = const_a ? 0 : ((int32_t)(px[k] >> 24) - ma);
        int32_t dm = axis == 0 ? dr : (axis == 1 ? dg : (axis == 2 ? db : da));
        cov_r += dr * dm;
        cov_g += dg * dm;
        cov_b += db * dm;
        if (!const_a) cov_a += da * dm;
    }
    int32_t ir = span_r >> 4, ig = span_g >> 4, ib = span_b >> 4, ia = span_a >> 4;
    int32_t e0r = cov_r < 0 ? max_r - ir : min_r + ir;
    int32_t e1r = cov_r < 0 ? min_r + ir : max_r - ir;
    int32_t e0g = cov_g < 0 ? max_g - ig : min_g + ig;
    int32_t e1g = cov_g < 0 ? min_g + ig : max_g - ig;
    int32_t e0b = cov_b < 0 ? max_b - ib : min_b + ib;
    int32_t e1b = cov_b < 0 ? min_b + ib : max_b - ib;
    int32_t e0a = const_a ? min_a : (cov_a < 0 ? max_a - ia : min_a + ia);
    int32_t e1a = const_a ? min_a : (cov_a < 0 ? min_a + ia : max_a - ia);
    for (int iter = 0; iter < 2; ++iter) {
        int32_t dr = e1r - e0r, dg = e1g - e0g, db = e1b - e0b, da = e1a - e0a;
        int32_t len2 = dr * dr + dg * dg + db * db + da * da;
        if (len2 <= 0) break;
        int32_t inv = 0x3C000000 / len2;
        int32_t aa = 0, ab = 0, bb = 0;
        int32_t ar = 0, ag = 0, ab_c = 0, aa_c = 0;
        int32_t br = 0, bg = 0, bb_c = 0, ba_c = 0;
        for (uint32_t k = 0; k < 16u; ++k) {
            int32_t r = (int32_t)(px[k] & 255u);
            int32_t g = (int32_t)((px[k] >> 8) & 255u);
            int32_t b = (int32_t)((px[k] >> 16) & 255u);
            int32_t a = (int32_t)(px[k] >> 24);
            int32_t dot = (r - e0r) * dr + (g - e0g) * dg + (b - e0b) * db +
                          (const_a ? 0 : (a - e0a) * da);
            int32_t idx;
            if (dot <= 0) {
                idx = 0;
            } else if (dot >= len2) {
                idx = 15;
            } else {
                int32_t q = (int32_t)(((int64_t)dot * (int64_t)inv + 0x2000000LL) >> 26);
                idx = q > 15 ? 15 : q;
            }
            int32_t w = (idx * 273 + 32) >> 6;
            int32_t iw = 64 - w;
            aa += iw * iw;
            ab += iw * w;
            bb += w * w;
            ar += iw * r; ag += iw * g; ab_c += iw * b;
            br += w * r;  bg += w * g;  bb_c += w * b;
            if (!const_a) { aa_c += iw * a; ba_c += w * a; }
        }
        int32_t aa_s = (aa + 32) >> 6, ab_s = (ab + 32) >> 6, bb_s = (bb + 32) >> 6;
        int32_t det = aa_s * bb_s - ab_s * ab_s;
        if (det > 0) {
            e0r = Bc7LsqClamp(bb_s * ar - ab_s * br, det);
            e1r = Bc7LsqClamp(aa_s * br - ab_s * ar, det);
            e0g = Bc7LsqClamp(bb_s * ag - ab_s * bg, det);
            e1g = Bc7LsqClamp(aa_s * bg - ab_s * ag, det);
            e0b = Bc7LsqClamp(bb_s * ab_c - ab_s * bb_c, det);
            e1b = Bc7LsqClamp(aa_s * bb_c - ab_s * ab_c, det);
            if (!const_a) {
                e0a = Bc7LsqClamp(bb_s * aa_c - ab_s * ba_c, det);
                e1a = Bc7LsqClamp(aa_s * ba_c - ab_s * aa_c, det);
            }
        }
    }
    int32_t p0, p1;
    if (const_a && min_a == 255) {
        p0 = 1; p1 = 1;
    } else if (const_a && min_a == 0) {
        p0 = 0; p1 = 0;
    } else {
        p0 = ((e0r & 1) + (e0g & 1) + (e0b & 1) + (e0a & 1)) >= 2 ? 1 : 0;
        p1 = ((e1r & 1) + (e1g & 1) + (e1b & 1) + (e1a & 1)) >= 2 ? 1 : 0;
    }
    int32_t q0r = (e0r & 254) | p0, q0g = (e0g & 254) | p0;
    int32_t q0b = (e0b & 254) | p0, q0a = (e0a & 254) | p0;
    int32_t q1r = (e1r & 254) | p1, q1g = (e1g & 254) | p1;
    int32_t q1b = (e1b & 254) | p1, q1a = (e1a & 254) | p1;
    int32_t dr = q1r - q0r, dg = q1g - q0g, db = q1b - q0b, da = q1a - q0a;
    int32_t len2 = dr * dr + dg * dg + db * db + da * da;
    int32_t inv = len2 == 0 ? 0 : (0x3C000000 / len2);
    uint32_t idx_lo = 0u, idx_hi = 0u;
    if (len2 > 0) {
        for (uint32_t k = 0; k < 16u; ++k) {
            int32_t r = (int32_t)(px[k] & 255u);
            int32_t g = (int32_t)((px[k] >> 8) & 255u);
            int32_t b = (int32_t)((px[k] >> 16) & 255u);
            int32_t a = (int32_t)(px[k] >> 24);
            int32_t dot = (r - q0r) * dr + (g - q0g) * dg + (b - q0b) * db +
                          (const_a ? 0 : (a - q0a) * da);
            uint32_t idx;
            if (dot <= 0) {
                idx = 0u;
            } else if (dot >= len2) {
                idx = 15u;
            } else {
                int32_t q = (int32_t)(((int64_t)dot * (int64_t)inv + 0x2000000LL) >> 26);
                idx = q > 15 ? 15u : (uint32_t)q;
            }
            if (k < 8u) {
                idx_lo |= idx << (k << 2);
            } else {
                idx_hi |= idx << ((k - 8u) << 2);
            }
        }
    }
    if ((idx_lo & 8u) != 0u) {
        Bc7PackMode6((uint32_t)(q1r >> 1), (uint32_t)(q1g >> 1),
                     (uint32_t)(q1b >> 1), (uint32_t)(q1a >> 1), (uint32_t)p1,
                     (uint32_t)(q0r >> 1), (uint32_t)(q0g >> 1),
                     (uint32_t)(q0b >> 1), (uint32_t)(q0a >> 1), (uint32_t)p0,
                     idx_lo ^ 0xFFFFFFFFu, idx_hi ^ 0xFFFFFFFFu, out);
    } else {
        Bc7PackMode6((uint32_t)(q0r >> 1), (uint32_t)(q0g >> 1),
                     (uint32_t)(q0b >> 1), (uint32_t)(q0a >> 1), (uint32_t)p0,
                     (uint32_t)(q1r >> 1), (uint32_t)(q1g >> 1),
                     (uint32_t)(q1b >> 1), (uint32_t)(q1a >> 1), (uint32_t)p1,
                     idx_lo, idx_hi, out);
    }
}

bool PmBc7DecodeMode6Texel(const uint32_t blk[4], uint32_t x, uint32_t y, uint32_t *rgba) {
    if ((blk[0] & 0x7Fu) != 0x40u || x >= 4u || y >= 4u) {
        return false;
    }
    uint32_t r0 = (blk[0] >> 7) & 127u;
    uint32_t r1 = (blk[0] >> 14) & 127u;
    uint32_t g0 = (blk[0] >> 21) & 127u;
    uint32_t g1 = ((blk[0] >> 28) & 15u) | ((blk[1] & 7u) << 4);
    uint32_t b0 = (blk[1] >> 3) & 127u;
    uint32_t b1 = (blk[1] >> 10) & 127u;
    uint32_t a0 = (blk[1] >> 17) & 127u;
    uint32_t a1 = (blk[1] >> 24) & 127u;
    uint32_t p0 = (blk[1] >> 31) & 1u;
    uint32_t p1 = blk[2] & 1u;
    r0 = (r0 << 1) | p0; r1 = (r1 << 1) | p1;
    g0 = (g0 << 1) | p0; g1 = (g1 << 1) | p1;
    b0 = (b0 << 1) | p0; b1 = (b1 << 1) | p1;
    a0 = (a0 << 1) | p0; a1 = (a1 << 1) | p1;

    uint32_t k = y * 4u + x;
    uint32_t idx;
    if (k == 0u) {
        idx = (blk[2] >> 1) & 7u;
    } else if (k < 8u) {
        idx = (blk[2] >> (k * 4u)) & 15u;
    } else {
        idx = (blk[3] >> ((k - 8u) * 4u)) & 15u;
    }
    uint32_t w = BC7_W4[idx];
    uint32_t iw = 64u - w;
    uint32_t r = (r0 * iw + r1 * w + 32u) >> 6;
    uint32_t g = (g0 * iw + g1 * w + 32u) >> 6;
    uint32_t b = (b0 * iw + b1 * w + 32u) >> 6;
    uint32_t a = (a0 * iw + a1 * w + 32u) >> 6;
    *rgba = r | (g << 8) | (b << 16) | (a << 24);
    return true;
}

// ---- 2. present: fit, unorm, viewport/scissor, clearmask, depth/blend -------

PmRect16 PmPresentFitRect(uint32_t surf_w, uint32_t surf_h,
                          uint32_t aspect_w, uint32_t aspect_h) {
    PmRect16 out = { 0u, 0u, 0u, 0u };
    if (surf_w == 0u || surf_h == 0u || aspect_w == 0u || aspect_h == 0u) {
        return out;
    }
    uint64_t lhs = (uint64_t)surf_w * (uint64_t)aspect_h;
    uint64_t rhs = (uint64_t)surf_h * (uint64_t)aspect_w;
    if (lhs > rhs) {
        uint64_t w = (rhs + (uint64_t)aspect_h / 2u) / (uint64_t)aspect_h;
        if (w > surf_w) w = surf_w;
        out.x = (uint16_t)((surf_w - (uint32_t)w) / 2u);
        out.y = 0u;
        out.w = (uint16_t)w;
        out.h = (uint16_t)surf_h;
    } else if (lhs < rhs) {
        uint64_t h = (lhs + (uint64_t)aspect_w / 2u) / (uint64_t)aspect_w;
        if (h > surf_h) h = surf_h;
        out.x = 0u;
        out.y = (uint16_t)((surf_h - (uint32_t)h) / 2u);
        out.w = (uint16_t)surf_w;
        out.h = (uint16_t)h;
    } else {
        out.x = 0u;
        out.y = 0u;
        out.w = (uint16_t)surf_w;
        out.h = (uint16_t)surf_h;
    }
    return out;
}

uint32_t PmSwUnormInt(float v, uint32_t bits) {
    if (bits == 0u || bits > 24u) {
        return 0u;
    }
    uint32_t max_val = (1u << bits) - 1u;
    if (!(v > 0.0f)) {
        return 0u;
    }
    if (v >= 1.0f) {
        return max_val;
    }
    double scaled = (double)v * (double)max_val + 0.5;
    uint32_t q = (uint32_t)scaled;
    return q > max_val ? max_val : q;
}

static int32_t ClampI32(int32_t v, int32_t lo, int32_t hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

PmClipRect PmViewportScissorRect(float qx0, float qy0, float qx1, float qy1,
                                 float scale_x, float scale_y,
                                 float offset_x, float offset_y,
                                 PmClipRect scissor) {
    float wx0 = qx0 * scale_x + offset_x;
    float wy0 = qy0 * scale_y + offset_y;
    float wx1 = qx1 * scale_x + offset_x;
    float wy1 = qy1 * scale_y + offset_y;
    if (wx0 > wx1) { float t = wx0; wx0 = wx1; wx1 = t; }
    if (wy0 > wy1) { float t = wy0; wy0 = wy1; wy1 = t; }
    int32_t x0 = ClampI32((int32_t)floorf(wx0), scissor.x0, scissor.x1);
    int32_t y0 = ClampI32((int32_t)floorf(wy0), scissor.y0, scissor.y1);
    int32_t x1 = ClampI32((int32_t)ceilf(wx1), scissor.x0, scissor.x1);
    int32_t y1 = ClampI32((int32_t)ceilf(wy1), scissor.y0, scissor.y1);
    if (x0 >= x1 || y0 >= y1) {
        PmClipRect empty = { 0, 0, 0, 0 };
        return empty;
    }
    PmClipRect r = { x0, y0, x1, y1 };
    return r;
}

float PmViewportDepth(float z, float scale_z, float offset_z) {
    float d = z * scale_z + offset_z;
    if (d < 0.0f) return 0.0f;
    if (d > 1.0f) return 1.0f;
    return d;
}

void PmClearSurfaceMasked(uint32_t *buf, uint32_t stride,
                          uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh,
                          uint32_t argb, uint32_t chan_mask) {
    uint32_t keep = ~chan_mask;
    uint32_t put = argb & chan_mask;
    for (uint32_t y = ry; y < ry + rh; ++y) {
        uint32_t *row = buf + (size_t)y * (size_t)stride;
        for (uint32_t x = rx; x < rx + rw; ++x) {
            row[x] = (row[x] & keep) | put;
        }
    }
}

bool PmDepthCompare(PmCompareOp op, uint32_t src, uint32_t dst) {
    switch (op) {
    case PM_CMP_NEVER:    return false;
    case PM_CMP_LESS:     return src < dst;
    case PM_CMP_EQUAL:    return src == dst;
    case PM_CMP_LEQUAL:   return src <= dst;
    case PM_CMP_GREATER:  return src > dst;
    case PM_CMP_NOTEQUAL: return src != dst;
    case PM_CMP_GEQUAL:   return src >= dst;
    case PM_CMP_ALWAYS:   return true;
    default:              return false;
    }
}

uint32_t PmBlendSrcOver8(uint32_t src_rgba, uint32_t dst_rgba) {
    uint32_t sr = src_rgba & 255u;
    uint32_t sg = (src_rgba >> 8) & 255u;
    uint32_t sb = (src_rgba >> 16) & 255u;
    uint32_t sa = src_rgba >> 24;
    uint32_t dr = dst_rgba & 255u;
    uint32_t dg = (dst_rgba >> 8) & 255u;
    uint32_t db = (dst_rgba >> 16) & 255u;
    uint32_t da = dst_rgba >> 24;
    uint32_t inv = 255u - sa;
    uint32_t r = (sr * sa + dr * inv + 127u) / 255u;
    uint32_t g = (sg * sa + dg * inv + 127u) / 255u;
    uint32_t b = (sb * sa + db * inv + 127u) / 255u;
    uint32_t a = (sa * 255u + da * inv + 127u) / 255u;
    return r | (g << 8) | (b << 16) | (a << 24);
}

// ---- 3. emummc: GPT, CRC-16, FAT12/FAT32, partition alignment ---------------

static uint16_t RdLe16(const uint8_t *p) {
    return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8));
}

static uint32_t RdLe32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t RdLe64(const uint8_t *p) {
    return (uint64_t)RdLe32(p) | ((uint64_t)RdLe32(p + 4) << 32);
}

static void WrLe16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)(v >> 8);
}

static void WrLe32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)(v >> 24);
}

static void WrLe64(uint8_t *p, uint64_t v) {
    WrLe32(p, (uint32_t)v);
    WrLe32(p + 4, (uint32_t)(v >> 32));
}

uint32_t PmCrc32Ieee(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

uint16_t PmCrc16Nibbles(const uint8_t *data, size_t len) {
    static const uint16_t TBL[16] = {
        0x0000u, 0xCC01u, 0xD801u, 0x1400u, 0xF001u, 0x3C00u, 0x2800u, 0xE401u,
        0xA001u, 0x6C00u, 0x7800u, 0xB401u, 0x5000u, 0x9C01u, 0x8801u, 0x4400u
    };
    uint16_t crc = 0x55AAu;
    for (size_t i = 0; i < len; ++i) {
        uint8_t v = data[i];
        crc = (uint16_t)(((crc >> 4) & 0x0FFFu) ^ TBL[crc & 0xFu] ^ TBL[v & 0xFu]);
        crc = (uint16_t)(((crc >> 4) & 0x0FFFu) ^ TBL[crc & 0xFu] ^ TBL[(v >> 4) & 0xFu]);
    }
    return crc;
}

void PmGptBuild(uint8_t primary_hdr[512], uint8_t backup_hdr[512],
                uint8_t entries[128 * 128], uint64_t total_sectors,
                const PmGptPartSpec *parts, size_t part_count) {
    memset(primary_hdr, 0, 512u);
    memset(backup_hdr, 0, 512u);
    memset(entries, 0, 128u * 128u);

    for (size_t i = 0; i < part_count && i < 128u; ++i) {
        uint8_t *e = entries + i * 128u;
        // Synthetic non-zero type & unique GUID bytes
        e[0] = 0xA2u; e[15] = (uint8_t)(i + 1u);
        e[16] = 0xB4u; e[31] = (uint8_t)(i + 1u);
        WrLe64(e + 32, parts[i].first_lba);
        WrLe64(e + 40, parts[i].last_lba);
        if (parts[i].name != NULL) {
            for (size_t c = 0; c < 36u && parts[i].name[c] != '\0'; ++c) {
                WrLe16(e + 56u + c * 2u, (uint16_t)(uint8_t)parts[i].name[c]);
            }
        }
    }
    uint32_t entries_crc = PmCrc32Ieee(entries, 128u * 128u);

    memcpy(primary_hdr, "EFI PART", 8u);
    WrLe32(primary_hdr + 8, 0x00010000u);
    WrLe32(primary_hdr + 12, 92u);
    WrLe64(primary_hdr + 24, 1u);
    WrLe64(primary_hdr + 32, total_sectors - 1u);
    WrLe64(primary_hdr + 40, 34u);
    WrLe64(primary_hdr + 48, total_sectors - 34u);
    WrLe64(primary_hdr + 72, 2u);
    WrLe32(primary_hdr + 80, 128u);
    WrLe32(primary_hdr + 84, 128u);
    WrLe32(primary_hdr + 88, entries_crc);
    WrLe32(primary_hdr + 16, PmCrc32Ieee(primary_hdr, 92u));

    memcpy(backup_hdr, primary_hdr, 92u);
    WrLe32(backup_hdr + 16, 0u);
    WrLe64(backup_hdr + 24, total_sectors - 1u);
    WrLe64(backup_hdr + 32, 1u);
    WrLe64(backup_hdr + 72, total_sectors - 33u);
    WrLe32(backup_hdr + 16, PmCrc32Ieee(backup_hdr, 92u));
}

static bool GptHeaderCrcOk(const uint8_t hdr[512]) {
    if (memcmp(hdr, "EFI PART", 8u) != 0) return false;
    uint32_t sz = RdLe32(hdr + 12);
    if (sz < 92u || sz > 512u) return false;
    uint8_t copy[512];
    memcpy(copy, hdr, sz);
    memset(copy + 16, 0, 4u);
    return PmCrc32Ieee(copy, sz) == RdLe32(hdr + 16);
}

bool PmGptValidate(const uint8_t primary_hdr[512], const uint8_t backup_hdr[512],
                   const uint8_t entries[128 * 128], uint64_t total_sectors) {
    if (!GptHeaderCrcOk(primary_hdr) || !GptHeaderCrcOk(backup_hdr)) {
        return false;
    }
    if (RdLe64(primary_hdr + 24) != 1u ||
        RdLe64(primary_hdr + 32) != total_sectors - 1u) {
        return false;
    }
    if (RdLe64(backup_hdr + 24) != total_sectors - 1u ||
        RdLe64(backup_hdr + 32) != 1u) {
        return false;
    }
    if (RdLe32(primary_hdr + 80) != 128u || RdLe32(primary_hdr + 84) != 128u) {
        return false;
    }
    uint32_t entries_crc = PmCrc32Ieee(entries, 128u * 128u);
    return entries_crc == RdLe32(primary_hdr + 88) &&
           entries_crc == RdLe32(backup_hdr + 88);
}

bool PmFat12BootAndEmptyFatOk(const uint8_t *boot, const uint8_t *fat0,
                              const uint8_t *fat1, uint64_t part_sectors) {
    if (RdLe16(boot + 510) != 0xAA55u) return false;
    if (RdLe16(boot + 11) != 512u) return false;
    if (memcmp(boot + 54, "FAT12", 5u) != 0) return false;
    uint32_t tot = RdLe16(boot + 19);
    if (tot == 0u) tot = RdLe32(boot + 32);
    if ((uint64_t)tot != part_sectors) return false;
    if (fat0[0] != boot[21] || fat0[1] != 0xFFu || fat0[2] != 0xFFu || fat0[3] != 0x00u) {
        return false;
    }
    return memcmp(fat0, fat1, 512u) == 0;
}

bool PmFat32ChainWalkOk(const uint32_t *fat, uint32_t cluster_count,
                        uint32_t start_cluster, uint32_t *chain_len) {
    if (start_cluster < 2u || start_cluster >= cluster_count + 2u) {
        return false;
    }
    uint32_t cur = start_cluster;
    uint32_t steps = 0u;
    while (steps <= cluster_count) {
        ++steps;
        uint32_t next = fat[cur] & 0x0FFFFFFFu;
        if (next >= 0x0FFFFFF8u) {
            *chain_len = steps;
            return true;
        }
        if (next < 2u || next >= cluster_count + 2u) {
            return false;
        }
        cur = next;
    }
    return false;
}

bool PmPartitionsAlignedNonOverlapping(uint64_t raw_offset_bytes,
                                       uint64_t first_usable_lba,
                                       uint64_t last_usable_lba,
                                       const PmGptPartSpec *parts,
                                       size_t part_count) {
    if ((raw_offset_bytes % (16ull << 20)) != 0u) {
        return false;
    }
    uint64_t prev_end = 0u;
    for (size_t i = 0; i < part_count; ++i) {
        if (parts[i].first_lba < first_usable_lba ||
            parts[i].last_lba > last_usable_lba ||
            parts[i].first_lba > parts[i].last_lba) {
            return false;
        }
        if (i > 0u && parts[i].first_lba <= prev_end) {
            return false;
        }
        prev_end = parts[i].last_lba;
    }
    return true;
}

// ---- 4. dos: VBE fields, MZ header, PSP/FAT 8.3, freestanding helpers -------

static void VbeChanSet(PmVbeChan *c, uint8_t size, uint8_t pos) {
    if (size == 0u || pos >= 32u) {
        c->pos = 0u;
        c->rshift = 0u;
        c->lshift = 0u;
        c->size = 0u;
        c->mask = 0u;
        return;
    }
    uint8_t avail = (uint8_t)(32u - pos);
    uint8_t bits = size < avail ? size : avail;
    c->pos = pos;
    c->size = bits;
    if (bits <= 8u) {
        c->rshift = (uint8_t)(8u - bits);
        c->lshift = 0u;
    } else {
        c->rshift = 0u;
        c->lshift = (uint8_t)(bits - 8u);
    }
    c->mask = bits >= 32u ? 0xFFFFFFFFu : ((1u << bits) - 1u);
}

void PmVbeModeFmt(PmVbeFmt *fmt, const uint8_t *mode_info,
                  uint32_t bpp, uint16_t vbe_ver, bool linear) {
    uint8_t rs = 0u, rp = 0u, gs = 0u, gp = 0u, bs = 0u, bp = 0u;
    if (mode_info != NULL) {
        if (bpp == 0u) bpp = mode_info[25];
        if (linear && vbe_ver >= 0x0300u &&
            (mode_info[52] | mode_info[54] | mode_info[56]) != 0u) {
            rs = mode_info[52]; rp = mode_info[53];
            gs = mode_info[54]; gp = mode_info[55];
            bs = mode_info[56]; bp = mode_info[57];
        } else {
            rs = mode_info[31]; rp = mode_info[32];
            gs = mode_info[33]; gp = mode_info[34];
            bs = mode_info[35]; bp = mode_info[36];
        }
    }
    if ((rs | gs | bs) == 0u) {
        if (bpp == 15u) {
            rs = 5u; rp = 10u; gs = 5u; gp = 5u; bs = 5u; bp = 0u;
        } else if (bpp == 16u) {
            rs = 5u; rp = 11u; gs = 6u; gp = 5u; bs = 5u; bp = 0u;
        } else {
            rs = 8u; rp = 16u; gs = 8u; gp = 8u; bs = 8u; bp = 0u;
        }
    }
    fmt->bpp = bpp != 0u ? bpp : 32u;
    fmt->bytes = fmt->bpp == 32u ? 4u : (fmt->bpp == 24u ? 3u : 2u);
    VbeChanSet(&fmt->r, rs, rp);
    VbeChanSet(&fmt->g, gs, gp);
    VbeChanSet(&fmt->b, bs, bp);
}

static uint32_t VbePackChan(uint32_t val8, const PmVbeChan *c) {
    return ((((val8 >> c->rshift) << c->lshift) & c->mask) << c->pos);
}

uint32_t PmVbePack(const PmVbeFmt *fmt, uint32_t rgba) {
    return VbePackChan(rgba & 0xFFu, &fmt->r) |
           VbePackChan((rgba >> 8) & 0xFFu, &fmt->g) |
           VbePackChan((rgba >> 16) & 0xFFu, &fmt->b);
}

void PmVbeStore(uint8_t *dst, const PmVbeFmt *fmt, uint32_t rgba) {
    uint32_t px = PmVbePack(fmt, rgba);
    if (fmt->bytes == 4u) {
        WrLe32(dst, px);
    } else if (fmt->bytes == 3u) {
        dst[0] = (uint8_t)(px & 0xFFu);
        dst[1] = (uint8_t)((px >> 8) & 0xFFu);
        dst[2] = (uint8_t)((px >> 16) & 0xFFu);
    } else {
        WrLe16(dst, (uint16_t)px);
    }
}

bool PmMzImageSize(const uint8_t hdr[28], uint32_t file_size, uint32_t *image_bytes) {
    if (hdr[0] != 'M' || hdr[1] != 'Z') {
        return false;
    }
    uint32_t cblp = RdLe16(hdr + 2);
    uint32_t cp = RdLe16(hdr + 4);
    uint32_t cparhdr = RdLe16(hdr + 8);
    if (cp == 0u || cblp >= 512u) {
        return false;
    }
    uint32_t exe_bytes = cp * 512u - (cblp != 0u ? (512u - cblp) : 0u);
    uint32_t hdr_bytes = cparhdr * 16u;
    if (exe_bytes > file_size || hdr_bytes > exe_bytes) {
        return false;
    }
    *image_bytes = exe_bytes - hdr_bytes;
    return true;
}

bool PmMzRelocInBounds(uint16_t rel_seg, uint16_t rel_off, uint32_t image_bytes) {
    uint32_t linear = ((uint32_t)rel_seg << 4) + (uint32_t)rel_off;
    return linear + 2u <= image_bytes;
}

bool PmPspValidate(const uint8_t psp[256], uint8_t *tail_len) {
    if (psp[0] != 0xCDu || psp[1] != 0x20u) {
        return false;
    }
    uint8_t len = psp[0x80];
    if (len > 126u) {
        return false;
    }
    if (psp[0x81u + len] != 0x0Du) {
        return false;
    }
    *tail_len = len;
    return true;
}

static bool Fat83CharOk(char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
        return true;
    }
    return c == '_' || c == '-' || c == '$' || c == '~' || c == '!';
}

static char ToUpperAscii(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

bool PmFat83Canonical(const char *src, char out[11]) {
    if (src == NULL || src[0] == '\0' || src[0] == '.') {
        return false;
    }
    memset(out, ' ', 11u);
    size_t i = 0u, stem = 0u;
    while (src[i] != '\0' && src[i] != '.') {
        if (stem >= 8u || !Fat83CharOk(src[i])) {
            return false;
        }
        out[stem++] = ToUpperAscii(src[i++]);
    }
    if (stem == 0u) {
        return false;
    }
    if (src[i] == '.') {
        ++i;
        size_t ext = 0u;
        while (src[i] != '\0') {
            if (ext >= 3u || !Fat83CharOk(src[i])) {
                return false;
            }
            out[8u + ext++] = ToUpperAscii(src[i++]);
        }
    }
    return true;
}

void *PmMemmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0u) {
        return dst;
    }
    if (d < s) {
        for (size_t i = 0; i < n; ++i) d[i] = s[i];
    } else {
        for (size_t i = n; i > 0u; --i) d[i - 1u] = s[i - 1u];
    }
    return dst;
}

int PmMemcmp(const void *a, const void *b, size_t n) {
    const uint8_t *p = (const uint8_t *)a;
    const uint8_t *q = (const uint8_t *)b;
    for (size_t i = 0; i < n; ++i) {
        if (p[i] != q[i]) {
            return (int)p[i] - (int)q[i];
        }
    }
    return 0;
}

static uint32_t F32Bits(float f) {
    uint32_t u = 0u;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static float BitsF32(uint32_t u) {
    float f = 0.0f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

float PmFabsf(float x) {
    return BitsF32(F32Bits(x) & 0x7FFFFFFFu);
}

float PmCopysignf(float mag, float sgn) {
    return BitsF32((F32Bits(mag) & 0x7FFFFFFFu) | (F32Bits(sgn) & 0x80000000u));
}

float PmTruncf(float x) {
    uint32_t u = F32Bits(x);
    int32_t exp = (int32_t)((u >> 23) & 0xFFu) - 127;
    if (exp >= 23) {
        return x;
    }
    if (exp < 0) {
        return BitsF32(u & 0x80000000u);
    }
    uint32_t frac_mask = (1u << (23 - exp)) - 1u;
    return BitsF32(u & ~frac_mask);
}

float PmFloorf(float x) {
    float t = PmTruncf(x);
    if (t > x) {
        return t - 1.0f;
    }
    return t;
}

// ---- 5. input: gameport axis, deadzone, PS/2 set-1 HID, button/trigger ------

int32_t PmGameportAxis(uint64_t raw, uint64_t lo, uint64_t mid, uint64_t hi) {
    if (raw == 0u || lo >= mid || hi <= mid) {
        return 0;
    }
    if (raw < mid) {
        uint64_t clamped = raw < lo ? lo : raw;
        uint64_t mag = ((mid - clamped) * 32768ull) / (mid - lo);
        if (mag > 32768ull) mag = 32768ull;
        return -(int32_t)mag;
    }
    uint64_t clamped = raw > hi ? hi : raw;
    uint64_t mag = ((clamped - mid) * 32767ull) / (hi - mid);
    if (mag > 32767ull) mag = 32767ull;
    return (int32_t)mag;
}

uint64_t PmGameportLo(uint64_t mid) {
    return (mid * 242ull) / 5742ull;
}

uint64_t PmGameportHi(uint64_t mid) {
    return (mid * 11242ull) / 5742ull;
}

int16_t PmDeadzoneAxial(int16_t v, int16_t dz) {
    int32_t iv = (int32_t)v;
    int32_t idz = dz < 0 ? 0 : (int32_t)dz;
    int32_t mag = iv < 0 ? -iv : iv;
    if (mag <= idz || idz >= 32767) {
        return 0;
    }
    int32_t num = (mag - idz) * 32767;
    int32_t den = 32767 - idz;
    int32_t scaled = (num + den / 2) / den;
    if (scaled > 32767) scaled = 32767;
    return (int16_t)(iv < 0 ? -scaled : scaled);
}

void PmDeadzoneRadial(int16_t ix, int16_t iy, int16_t dz, int16_t *ox, int16_t *oy) {
    double x = (double)ix;
    double y = (double)iy;
    double d = dz < 0 ? 0.0 : (double)dz;
    double r = sqrt(x * x + y * y);
    if (r <= d || d >= 32767.0) {
        *ox = 0;
        *oy = 0;
        return;
    }
    double nr = (r - d) / (32767.0 - d);
    if (nr > 1.0) nr = 1.0;
    double scale = (nr * 32767.0) / r;
    int32_t rx = (int32_t)llround(x * scale);
    int32_t ry = (int32_t)llround(y * scale);
    if (rx > 32767) rx = 32767;
    if (rx < -32767) rx = -32767;
    if (ry > 32767) ry = 32767;
    if (ry < -32767) ry = -32767;
    *ox = (int16_t)rx;
    *oy = (int16_t)ry;
}

bool PmSet1Feed(PmSet1Decoder *dec, uint8_t byte, uint16_t *usage, bool *down) {
    if (byte == 0xE0u) {
        dec->e0 = true;
        return false;
    }
    bool ext = dec->e0;
    dec->e0 = false;
    bool is_down = (byte & 0x80u) == 0u;
    uint8_t code = byte & 0x7Fu;
    uint16_t u = 0u;
    if (!ext) {
        switch (code) {
        case 0x01u: u = 0x29u; break; // Escape
        case 0x1Cu: u = 0x28u; break; // Enter
        case 0x1Eu: u = 0x04u; break; // A
        case 0x30u: u = 0x05u; break; // B
        case 0x48u: u = 0x60u; break; // Keypad 8
        case 0x50u: u = 0x5Au; break; // Keypad 2
        default:    u = 0u;    break;
        }
    } else {
        switch (code) {
        case 0x48u: u = 0x52u; break; // Up Arrow
        case 0x50u: u = 0x51u; break; // Down Arrow
        case 0x4Bu: u = 0x50u; break; // Left Arrow
        case 0x4Du: u = 0x4Fu; break; // Right Arrow
        case 0x1Cu: u = 0x58u; break; // Keypad Enter
        default:    u = 0u;    break;
        }
    }
    if (u == 0u) {
        return false;
    }
    *usage = u;
    *down = is_down;
    return true;
}

uint32_t PmPermuteButtons16(uint32_t bits, const uint8_t map[16]) {
    uint32_t out = 0u;
    for (uint32_t i = 0; i < 16u; ++i) {
        if ((bits & (1u << i)) != 0u && map[i] < 32u) {
            out |= 1u << map[i];
        }
    }
    return out;
}

bool PmTriggerDigital(int16_t axis, int16_t threshold) {
    return axis >= threshold;
}

int16_t PmDigitalTrigger(bool pressed) {
    return pressed ? 32767 : 0;
}
