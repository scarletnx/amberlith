// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mediaref.h"

#include <string.h>

// ---------------------------------------------------------------------------
// Bitstream reader & writer primitives
// ---------------------------------------------------------------------------

void MediaBrInit(MediaBitReader *r, const uint8_t *data, uint32_t byte_len) {
    r->data = data;
    r->bit_len = byte_len * 8u;
    r->bit_pos = 0u;
    r->err = false;
}

uint32_t MediaBrReadBits(MediaBitReader *r, uint32_t n) {
    if (n == 0u) {
        return 0u;
    }
    if (n > 32u || r->bit_pos + n > r->bit_len) {
        r->err = true;
        return 0u;
    }
    uint32_t val = 0u;
    for (uint32_t i = 0u; i < n; ++i) {
        const uint32_t pos = r->bit_pos++;
        const uint32_t bit = (uint32_t)((r->data[pos >> 3] >> (7u - (pos & 7u))) & 1u);
        val = (val << 1) | bit;
    }
    return val;
}

uint32_t MediaBrReadUe(MediaBitReader *r) {
    uint32_t zeros = 0u;
    while (!r->err && MediaBrReadBits(r, 1u) == 0u) {
        ++zeros;
        if (zeros >= 32u) {
            r->err = true;
            return 0u;
        }
    }
    if (r->err) {
        return 0u;
    }
    if (zeros == 0u) {
        return 0u;
    }
    const uint32_t tail = MediaBrReadBits(r, zeros);
    if (r->err) {
        return 0u;
    }
    return ((1u << zeros) - 1u) + tail;
}

int32_t MediaBrReadSe(MediaBitReader *r) {
    const uint32_t code = MediaBrReadUe(r);
    if (r->err) {
        return 0;
    }
    if ((code & 1u) != 0u) {
        return (int32_t)((code + 1u) >> 1);
    }
    return -(int32_t)(code >> 1);
}

uint32_t MediaBrReadLeb128(MediaBitReader *r) {
    uint64_t value = 0u;
    for (uint32_t i = 0u; i < 8u; ++i) {
        const uint32_t byte = MediaBrReadBits(r, 8u);
        if (r->err) {
            return 0u;
        }
        value |= (uint64_t)(byte & 0x7Fu) << (i * 7u);
        if ((byte & 0x80u) == 0u) {
            if (value > 0xFFFFFFFFu) {
                r->err = true;
                return 0u;
            }
            return (uint32_t)value;
        }
    }
    r->err = true;
    return 0u;
}

uint32_t MediaBrReadUvlc(MediaBitReader *r) {
    uint32_t zeros = 0u;
    while (!r->err) {
        const uint32_t done = MediaBrReadBits(r, 1u);
        if (r->err) {
            return 0u;
        }
        if (done != 0u) {
            break;
        }
        ++zeros;
        if (zeros >= 32u) {
            return 0xFFFFFFFFu;
        }
    }
    if (zeros == 0u) {
        return 0u;
    }
    const uint32_t val = MediaBrReadBits(r, zeros);
    if (r->err) {
        return 0u;
    }
    return val + ((1u << zeros) - 1u);
}

uint32_t MediaBrReadNs(MediaBitReader *r, uint32_t n) {
    if (n <= 1u) {
        return 0u;
    }
    uint32_t w = 0u;
    uint32_t x = n;
    while (x > 0u) {
        x >>= 1;
        ++w;
    }
    const uint32_t m = (1u << w) - n;
    const uint32_t v = MediaBrReadBits(r, w - 1u);
    if (r->err || v < m) {
        return v;
    }
    const uint32_t extra = MediaBrReadBits(r, 1u);
    return (v << 1) - m + extra;
}

int32_t MediaBrReadSu(MediaBitReader *r, uint32_t n) {
    if (n == 0u || n > 32u) {
        r->err = true;
        return 0;
    }
    const uint32_t v = MediaBrReadBits(r, n);
    if (r->err) {
        return 0;
    }
    if (n == 32u) {
        return (int32_t)v;
    }
    const uint32_t sign_bit = 1u << (n - 1u);
    if ((v & sign_bit) != 0u) {
        return (int32_t)(v - (1u << n));
    }
    return (int32_t)v;
}

void MediaBwInit(MediaBitWriter *w) {
    memset(w, 0, sizeof(*w));
}

void MediaBwWriteBits(MediaBitWriter *w, uint32_t v, uint32_t n) {
    for (uint32_t i = 0u; i < n; ++i) {
        const uint32_t bit = (v >> (n - 1u - i)) & 1u;
        const uint32_t pos = w->bit_pos++;
        if ((pos >> 3) < sizeof(w->buf) && bit != 0u) {
            w->buf[pos >> 3] |= (uint8_t)(1u << (7u - (pos & 7u)));
        }
    }
}

void MediaBwWriteUe(MediaBitWriter *w, uint32_t v) {
    const uint32_t code = v + 1u;
    uint32_t bits = 0u;
    uint32_t t = code;
    while (t > 1u) {
        t >>= 1;
        ++bits;
    }
    MediaBwWriteBits(w, 0u, bits);
    MediaBwWriteBits(w, code, bits + 1u);
}

void MediaBwWriteSe(MediaBitWriter *w, int32_t v) {
    const uint32_t code = (v <= 0) ? (uint32_t)(-2 * v) : (uint32_t)(2 * v - 1);
    MediaBwWriteUe(w, code);
}

void MediaBwWriteNs(MediaBitWriter *w, uint32_t v, uint32_t n) {
    if (n <= 1u) {
        return;
    }
    uint32_t bits = 0u;
    uint32_t x = n;
    while (x > 0u) {
        x >>= 1;
        ++bits;
    }
    const uint32_t m = (1u << bits) - n;
    if (v < m) {
        MediaBwWriteBits(w, v, bits - 1u);
    } else {
        const uint32_t adj = v + m;
        MediaBwWriteBits(w, adj >> 1, bits - 1u);
        MediaBwWriteBits(w, adj & 1u, 1u);
    }
}

void MediaBwWriteSu(MediaBitWriter *w, int32_t v, uint32_t n) {
    const uint32_t mask = (n == 32u) ? 0xFFFFFFFFu : ((1u << n) - 1u);
    MediaBwWriteBits(w, (uint32_t)v & mask, n);
}

void MediaBwAlignZero(MediaBitWriter *w) {
    while ((w->bit_pos & 7u) != 0u) {
        MediaBwWriteBits(w, 0u, 1u);
    }
}

void MediaBwRbspEnd(MediaBitWriter *w) {
    MediaBwWriteBits(w, 1u, 1u);
    MediaBwAlignZero(w);
}

uint32_t MediaBwBytes(const MediaBitWriter *w) {
    return (w->bit_pos + 7u) >> 3;
}

// ---------------------------------------------------------------------------
// Annex-B scanner & RBSP unescaping
// ---------------------------------------------------------------------------

static bool FindStartCode(const uint8_t *buf, uint32_t len, uint32_t from,
                          uint32_t *sc_off, uint32_t *sc_len) {
    for (uint32_t i = from; i + 2u < len; ++i) {
        if (buf[i] == 0u && buf[i + 1u] == 0u) {
            if (buf[i + 2u] == 1u) {
                *sc_off = i;
                *sc_len = 3u;
                return true;
            }
            if (i + 3u < len && buf[i + 2u] == 0u && buf[i + 3u] == 1u) {
                *sc_off = i;
                *sc_len = 4u;
                return true;
            }
        }
    }
    return false;
}

bool MediaAnnexBNext(const uint8_t *buf, uint32_t len, uint32_t *cursor,
                     uint32_t *nal_off, uint32_t *nal_len) {
    uint32_t sc_off = 0u;
    uint32_t sc_len = 0u;
    if (!FindStartCode(buf, len, *cursor, &sc_off, &sc_len)) {
        *cursor = len;
        return false;
    }
    const uint32_t start = sc_off + sc_len;
    uint32_t next_off = len;
    uint32_t next_len = 0u;
    if (!FindStartCode(buf, len, start, &next_off, &next_len)) {
        next_off = len;
    }
    *nal_off = start;
    *nal_len = (next_off > start) ? (next_off - start) : 0u;
    *cursor = next_off;
    return true;
}

uint32_t MediaRbspUnescape(const uint8_t *src, uint32_t len, uint8_t *dst, uint32_t dst_cap) {
    uint32_t out = 0u;
    uint32_t zeros = 0u;
    for (uint32_t i = 0u; i < len; ++i) {
        const uint8_t b = src[i];
        if (zeros >= 2u && b == 3u) {
            zeros = 0u;
            continue;
        }
        if (out < dst_cap) {
            dst[out] = b;
        }
        ++out;
        zeros = (b == 0u) ? (zeros + 1u) : 0u;
    }
    return out;
}

// ---------------------------------------------------------------------------
// H.264 Annex-B -> AVCC, SPS parser, scaling lists, POC type 0
// ---------------------------------------------------------------------------

void MediaH264AvccReset(MediaH264AvccState *st) {
    memset(st, 0, sizeof(*st));
}

static bool ParseH264SpsBasic(const uint8_t *nal, uint32_t len, MediaH264AvccState *st) {
    if (len < 4u) {
        return false;
    }
    uint8_t rbsp[128];
    const uint32_t rlen = MediaRbspUnescape(nal + 1u, len - 1u, rbsp, sizeof(rbsp));
    if (rlen > sizeof(rbsp)) {
        return false;
    }
    MediaBitReader br;
    MediaBrInit(&br, rbsp, rlen);
    const uint32_t profile_idc = MediaBrReadBits(&br, 8u);
    (void)MediaBrReadBits(&br, 8u); // constraint flags
    const uint32_t level_idc = MediaBrReadBits(&br, 8u);
    (void)MediaBrReadUe(&br); // sps_id
    uint32_t chroma_idc = 1u;
    if (profile_idc == 100u || profile_idc == 110u || profile_idc == 122u ||
        profile_idc == 244u || profile_idc == 44u) {
        chroma_idc = MediaBrReadUe(&br);
        if (chroma_idc == 3u) {
            (void)MediaBrReadBits(&br, 1u);
        }
        (void)MediaBrReadUe(&br);
        (void)MediaBrReadUe(&br);
        (void)MediaBrReadBits(&br, 1u);
        if (MediaBrReadBits(&br, 1u) != 0u) {
            return false;
        }
    }
    const uint32_t log2_max_frame_num = MediaBrReadUe(&br) + 4u;
    const uint32_t poc_type = MediaBrReadUe(&br);
    if (poc_type == 0u) {
        (void)MediaBrReadUe(&br);
    } else if (poc_type == 1u) {
        (void)MediaBrReadBits(&br, 1u);
        (void)MediaBrReadSe(&br);
        (void)MediaBrReadSe(&br);
        const uint32_t nref = MediaBrReadUe(&br);
        for (uint32_t i = 0u; i < nref && !br.err; ++i) {
            (void)MediaBrReadSe(&br);
        }
    }
    const uint32_t num_ref = MediaBrReadUe(&br);
    (void)MediaBrReadBits(&br, 1u); // gaps_in_frame_num
    const uint32_t pic_w_mbs = MediaBrReadUe(&br) + 1u;
    const uint32_t pic_h_map = MediaBrReadUe(&br) + 1u;
    const uint32_t frame_mbs_only = MediaBrReadBits(&br, 1u);
    if (frame_mbs_only == 0u) {
        (void)MediaBrReadBits(&br, 1u);
    }
    (void)MediaBrReadBits(&br, 1u); // direct_8x8
    uint32_t cl = 0u, cr = 0u, ct = 0u, cb = 0u;
    if (MediaBrReadBits(&br, 1u) != 0u) {
        cl = MediaBrReadUe(&br);
        cr = MediaBrReadUe(&br);
        ct = MediaBrReadUe(&br);
        cb = MediaBrReadUe(&br);
    }
    if (br.err) {
        return false;
    }
    const uint32_t crop_ux = (chroma_idc == 1u || chroma_idc == 2u) ? 2u : 1u;
    const uint32_t crop_uy = ((chroma_idc == 1u) ? 2u : 1u) * (2u - frame_mbs_only);
    st->profile_idc = profile_idc;
    st->level_idc = level_idc;
    st->log2_max_frame_num = log2_max_frame_num;
    st->poc_type = poc_type;
    st->num_ref_frames = num_ref;
    st->width = pic_w_mbs * 16u - (cl + cr) * crop_ux;
    st->height = pic_h_map * 16u * (2u - frame_mbs_only) - (ct + cb) * crop_uy;
    return true;
}

int MediaH264AnnexBToAvcc(MediaH264AvccState *st, const uint8_t *in, uint32_t in_len,
                          uint8_t *out, uint32_t out_cap, uint32_t *out_len,
                          uint32_t *vcl_count) {
    uint32_t cursor = 0u;
    uint32_t nal_off = 0u;
    uint32_t nal_len = 0u;
    uint32_t pos = 0u;
    uint32_t vcl = 0u;
    st->param_changed = false;

    while (MediaAnnexBNext(in, in_len, &cursor, &nal_off, &nal_len)) {
        if (nal_len == 0u) {
            continue;
        }
        const uint8_t hdr = in[nal_off];
        if ((hdr & 0x80u) != 0u) {
            return MEDIA_ERR_MALFORMED;
        }
        const uint8_t ntype = hdr & 0x1Fu;
        if (ntype == 7u) {
            if (nal_len > sizeof(st->sps_bytes) || !ParseH264SpsBasic(in + nal_off, nal_len, st)) {
                return MEDIA_ERR_MALFORMED;
            }
            if (!st->has_sps || st->sps_len != nal_len ||
                memcmp(st->sps_bytes, in + nal_off, nal_len) != 0) {
                memcpy(st->sps_bytes, in + nal_off, nal_len);
                st->sps_len = nal_len;
                st->has_sps = true;
                st->param_changed = true;
                st->session_dirty = true;
            }
            continue;
        }
        if (ntype == 8u) {
            if (nal_len > sizeof(st->pps_bytes)) {
                return MEDIA_ERR_MALFORMED;
            }
            if (!st->has_pps || st->pps_len != nal_len ||
                memcmp(st->pps_bytes, in + nal_off, nal_len) != 0) {
                memcpy(st->pps_bytes, in + nal_off, nal_len);
                st->pps_len = nal_len;
                st->has_pps = true;
                st->param_changed = true;
                st->session_dirty = true;
            }
            continue;
        }
        if (ntype == 9u || ntype == 12u) {
            continue; // Strip AUD and filler from AVCC VCL payload.
        }
        if (pos + 4u + nal_len > out_cap) {
            return MEDIA_ERR_OVERFLOW;
        }
        out[pos + 0u] = (uint8_t)(nal_len >> 24);
        out[pos + 1u] = (uint8_t)(nal_len >> 16);
        out[pos + 2u] = (uint8_t)(nal_len >> 8);
        out[pos + 3u] = (uint8_t)(nal_len);
        memcpy(out + pos + 4u, in + nal_off, nal_len);
        pos += 4u + nal_len;
        if (ntype >= 1u && ntype <= 5u) {
            ++vcl;
        }
    }
    *out_len = pos;
    *vcl_count = vcl;
    return MEDIA_OK;
}

static const uint8_t H264_DEFAULT_4X4_INTRA[16] = {
    6, 13, 20, 28, 13, 20, 28, 32, 20, 28, 32, 37, 28, 32, 37, 42
};
static const uint8_t H264_DEFAULT_4X4_INTER[16] = {
    10, 14, 20, 24, 14, 20, 24, 27, 20, 24, 27, 30, 24, 27, 30, 34
};

void MediaH264DeriveScaling(const MediaH264SpsScale *sps, const MediaH264PpsScale *pps,
                            MediaH264QMatrix *qm) {
    uint8_t seq4[6][16];
    uint8_t seq8[2][64];
    for (uint32_t i = 0u; i < 6u; ++i) {
        if (!sps->seq_scaling_matrix_present) {
            memset(seq4[i], 16, 16u);
        } else if (sps->seq_scaling_list_present[i]) {
            memcpy(seq4[i], sps->seq_scaling_list[i], 16u);
        } else if (i == 0u) {
            memcpy(seq4[i], H264_DEFAULT_4X4_INTRA, 16u);
        } else if (i == 3u) {
            memcpy(seq4[i], H264_DEFAULT_4X4_INTER, 16u);
        } else {
            memcpy(seq4[i], seq4[i - 1u], 16u);
        }
    }
    for (uint32_t i = 0u; i < 2u; ++i) {
        if (!sps->seq_scaling_matrix_present) {
            memset(seq8[i], 16, 64u);
        } else if (sps->seq_scaling_list_present[6u + i]) {
            memcpy(seq8[i], sps->seq_scaling_list[6u + i], 64u);
        } else {
            memset(seq8[i], 16, 64u);
        }
    }
    if (!pps->pic_scaling_matrix_present) {
        memcpy(qm->list4x4, seq4, sizeof(qm->list4x4));
        memcpy(qm->list8x8, seq8, sizeof(qm->list8x8));
        return;
    }
    // ITU-T H.264 Table 7-2 Fall-back Rule B when SPS scaling matrix is present.
    for (uint32_t i = 0u; i < 6u; ++i) {
        if (pps->pic_scaling_list_present[i]) {
            memcpy(qm->list4x4[i], pps->pic_scaling_list[i], 16u);
        } else if (i == 0u || i == 3u) {
            memcpy(qm->list4x4[i], seq4[i], 16u);
        } else {
            memcpy(qm->list4x4[i], qm->list4x4[i - 1u], 16u);
        }
    }
    for (uint32_t i = 0u; i < 2u; ++i) {
        if (pps->transform_8x8_mode && pps->pic_scaling_list_present[6u + i]) {
            memcpy(qm->list8x8[i], pps->pic_scaling_list[6u + i], 64u);
        } else {
            memcpy(qm->list8x8[i], seq8[i], 64u);
        }
    }
}

int32_t MediaH264PocType0(int32_t prev_poc_msb, uint32_t prev_poc_lsb,
                          uint32_t cur_poc_lsb, uint32_t max_poc_lsb,
                          int32_t *out_poc_msb) {
    int32_t msb = prev_poc_msb;
    const uint32_t half = max_poc_lsb >> 1;
    if (cur_poc_lsb < prev_poc_lsb && (prev_poc_lsb - cur_poc_lsb) >= half) {
        msb = prev_poc_msb + (int32_t)max_poc_lsb;
    } else if (cur_poc_lsb > prev_poc_lsb && (cur_poc_lsb - prev_poc_lsb) > half) {
        msb = prev_poc_msb - (int32_t)max_poc_lsb;
    }
    if (out_poc_msb != NULL) {
        *out_poc_msb = msb;
    }
    return msb + (int32_t)cur_poc_lsb;
}

// ---------------------------------------------------------------------------
// HEVC (H.265) NAL, profile guard, scaling lists, POC/RPS/DPB
// ---------------------------------------------------------------------------

int MediaHevcParseNalHdr(const uint8_t *raw, uint32_t len, MediaHevcNalHdr *out) {
    if (len < 2u) {
        return MEDIA_ERR_MALFORMED;
    }
    if ((raw[0] & 0x80u) != 0u) {
        return MEDIA_ERR_MALFORMED;
    }
    const uint8_t tid = raw[1] & 0x07u;
    if (tid == 0u) {
        return MEDIA_ERR_MALFORMED;
    }
    out->nal_unit_type = (uint8_t)((raw[0] >> 1) & 0x3Fu);
    out->nuh_layer_id = (uint8_t)(((raw[0] & 0x01u) << 5) | ((raw[1] >> 3) & 0x1Fu));
    out->nuh_temporal_id_plus1 = tid;
    return MEDIA_OK;
}

int MediaHevcSpsSupported(const MediaHevcSps *sps) {
    if (sps->chroma_format_idc != 1u) {
        return MEDIA_ERR_UNSUPPORTED;
    }
    if (sps->bit_depth_luma_minus8 != 0u || sps->bit_depth_chroma_minus8 != 0u) {
        return MEDIA_ERR_UNSUPPORTED;
    }
    return MEDIA_OK;
}

static const uint8_t HEVC_DEFAULT_INTRA_8X8[64] = {
    16, 16, 16, 16, 17, 18, 21, 24, 16, 16, 16, 16, 17, 19, 22, 25,
    16, 16, 17, 18, 20, 22, 25, 29, 16, 16, 18, 21, 24, 27, 31, 36,
    17, 17, 20, 24, 30, 35, 41, 47, 18, 19, 22, 27, 35, 44, 54, 65,
    21, 22, 25, 31, 41, 54, 70, 88, 24, 25, 29, 36, 47, 65, 88, 115
};
static const uint8_t HEVC_DEFAULT_INTER_8X8[64] = {
    16, 16, 16, 16, 17, 18, 20, 24, 16, 16, 16, 17, 18, 20, 24, 25,
    16, 16, 17, 18, 20, 24, 25, 28, 16, 17, 18, 20, 24, 25, 28, 33,
    17, 18, 20, 24, 25, 28, 33, 41, 18, 20, 24, 25, 28, 33, 41, 54,
    20, 24, 25, 28, 33, 41, 54, 71, 24, 25, 28, 33, 41, 54, 71, 91
};

void MediaHevcDeriveScaling(const MediaHevcSps *sps, const MediaHevcPpsScale *pps,
                            MediaHevcQMatrix *qm) {
    memset(qm, 16, sizeof(*qm));
    if (!sps->scaling_list_enabled) {
        return;
    }
    for (uint32_t m = 0u; m < 6u; ++m) {
        const uint8_t *def = (m < 3u) ? HEVC_DEFAULT_INTRA_8X8 : HEVC_DEFAULT_INTER_8X8;
        memcpy(qm->list1[m], def, 64u);
        memcpy(qm->list2[m], def, 64u);
        qm->dc_size2[m] = 16u;
    }
    memcpy(qm->list3[0], HEVC_DEFAULT_INTRA_8X8, 64u);
    memcpy(qm->list3[1], HEVC_DEFAULT_INTER_8X8, 64u);
    qm->dc_size3[0] = 16u;
    qm->dc_size3[1] = 16u;

    if (!pps->pps_scaling_list_present) {
        return;
    }
    for (uint32_t sid = 0u; sid < 4u; ++sid) {
        const uint32_t count = (sid == 3u) ? 2u : 6u;
        const uint32_t sz = (sid == 0u) ? 16u : 64u;
        for (uint32_t mid = 0u; mid < count; ++mid) {
            uint8_t *dst = (sid == 0u) ? qm->list0[mid]
                         : (sid == 1u) ? qm->list1[mid]
                         : (sid == 2u) ? qm->list2[mid]
                                       : qm->list3[mid];
            if (pps->pred_mode_flag[sid][mid] != 0u) {
                memcpy(dst, pps->scaling_list[sid][mid], sz);
                if (sid == 2u) {
                    qm->dc_size2[mid] = (uint8_t)(pps->dc_coef_minus8[sid][mid] + 8u);
                } else if (sid == 3u) {
                    qm->dc_size3[mid] = (uint8_t)(pps->dc_coef_minus8[sid][mid] + 8u);
                }
            } else if (pps->pred_matrix_id_delta[sid][mid] != 0u &&
                       pps->pred_matrix_id_delta[sid][mid] <= mid) {
                const uint32_t ref_mid = mid - pps->pred_matrix_id_delta[sid][mid];
                const uint8_t *src = (sid == 0u) ? qm->list0[ref_mid]
                                   : (sid == 1u) ? qm->list1[ref_mid]
                                   : (sid == 2u) ? qm->list2[ref_mid]
                                                 : qm->list3[ref_mid];
                memcpy(dst, src, sz);
                if (sid == 2u) {
                    qm->dc_size2[mid] = qm->dc_size2[ref_mid];
                } else if (sid == 3u) {
                    qm->dc_size3[mid] = qm->dc_size3[ref_mid];
                }
            }
        }
    }
}

void MediaHevcDpbInit(MediaHevcDpb *dpb, uint32_t max_poc_lsb) {
    memset(dpb, 0, sizeof(*dpb));
    dpb->max_poc_lsb = (max_poc_lsb > 0u) ? max_poc_lsb : 16u;
}

int32_t MediaHevcCalcPoc(MediaHevcDpb *dpb, uint32_t poc_lsb, bool is_idr, uint8_t tid) {
    if (is_idr) {
        dpb->prev_tid0_poc_msb = 0;
        dpb->prev_tid0_poc_lsb = 0u;
        return 0;
    }
    int32_t msb = dpb->prev_tid0_poc_msb;
    const uint32_t half = dpb->max_poc_lsb >> 1;
    if (poc_lsb < dpb->prev_tid0_poc_lsb && (dpb->prev_tid0_poc_lsb - poc_lsb) >= half) {
        msb = dpb->prev_tid0_poc_msb + (int32_t)dpb->max_poc_lsb;
    } else if (poc_lsb > dpb->prev_tid0_poc_lsb && (poc_lsb - dpb->prev_tid0_poc_lsb) > half) {
        msb = dpb->prev_tid0_poc_msb - (int32_t)dpb->max_poc_lsb;
    }
    if (tid == 0u) {
        dpb->prev_tid0_poc_msb = msb;
        dpb->prev_tid0_poc_lsb = poc_lsb;
    }
    return msb + (int32_t)poc_lsb;
}

int MediaHevcDpbInsertAndRps(MediaHevcDpb *dpb, int32_t cur_poc,
                             const int32_t *delta_pocs, uint32_t num_refs,
                             int32_t *st_before, uint32_t *n_before,
                             int32_t *st_after, uint32_t *n_after) {
    uint32_t nb = 0u;
    uint32_t na = 0u;
    for (uint32_t i = 0u; i < num_refs; ++i) {
        const int32_t ref_poc = cur_poc + delta_pocs[i];
        bool found = false;
        for (uint32_t s = 0u; s < 16u; ++s) {
            if (dpb->slots[s].active && dpb->slots[s].poc == ref_poc) {
                found = true;
                break;
            }
        }
        if (!found) {
            continue;
        }
        if (delta_pocs[i] < 0) {
            st_before[nb++] = ref_poc;
        } else if (delta_pocs[i] > 0) {
            st_after[na++] = ref_poc;
        }
    }
    *n_before = nb;
    *n_after = na;

    for (uint32_t s = 0u; s < 16u; ++s) {
        if (!dpb->slots[s].active) {
            dpb->slots[s].active = true;
            dpb->slots[s].output_pending = true;
            dpb->slots[s].poc = cur_poc;
            return (int)s;
        }
    }
    return MEDIA_ERR_OVERFLOW;
}

int MediaHevcDpbPopDisplay(MediaHevcDpb *dpb, int32_t *out_poc) {
    int best = -1;
    for (uint32_t s = 0u; s < 16u; ++s) {
        if (dpb->slots[s].active && dpb->slots[s].output_pending) {
            if (best < 0 || dpb->slots[s].poc < dpb->slots[best].poc) {
                best = (int)s;
            }
        }
    }
    if (best < 0) {
        return MEDIA_ERR_MALFORMED;
    }
    dpb->slots[best].output_pending = false;
    *out_poc = dpb->slots[best].poc;
    return best;
}

// ---------------------------------------------------------------------------
// AV1 OBU framing, sequence header, profile guard & 8-slot DPB
// ---------------------------------------------------------------------------

int MediaAv1ObuNext(const uint8_t *buf, uint32_t len, uint32_t *cursor, MediaAv1Obu *out) {
    if (*cursor >= len) {
        return MEDIA_ERR_MALFORMED;
    }
    uint32_t pos = *cursor;
    const uint8_t hdr = buf[pos++];
    if ((hdr & 0x80u) != 0u) {
        return MEDIA_ERR_MALFORMED; // obu_forbidden_bit must be 0
    }
    const uint8_t obu_type = (uint8_t)((hdr >> 3) & 0x0Fu);
    const bool has_ext = (hdr & 0x04u) != 0u;
    const bool has_size = (hdr & 0x02u) != 0u;
    uint8_t tid = 0u;
    uint8_t sid = 0u;
    if (has_ext) {
        if (pos >= len) {
            return MEDIA_ERR_MALFORMED;
        }
        const uint8_t ext = buf[pos++];
        tid = (uint8_t)((ext >> 5) & 0x07u);
        sid = (uint8_t)((ext >> 3) & 0x03u);
    }
    uint32_t plen = 0u;
    if (has_size) {
        MediaBitReader br;
        MediaBrInit(&br, buf + pos, len - pos);
        plen = MediaBrReadLeb128(&br);
        if (br.err) {
            return MEDIA_ERR_MALFORMED;
        }
        pos += br.bit_pos >> 3;
        if (plen > len - pos) {
            return MEDIA_ERR_MALFORMED;
        }
    } else {
        plen = len - pos;
    }
    out->obu_type = obu_type;
    out->has_extension = has_ext;
    out->temporal_id = tid;
    out->spatial_id = sid;
    out->payload_off = pos;
    out->payload_len = plen;
    *cursor = pos + plen;
    return MEDIA_OK;
}

uint32_t MediaAv1WrapObu(uint8_t *dst, uint8_t obu_type, const uint8_t *pay, uint32_t plen) {
    uint32_t o = 0u;
    uint32_t v = plen;
    dst[o++] = (uint8_t)(((uint32_t)obu_type << 3) | 0x02u);
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v != 0u) {
            b |= 0x80u;
        }
        dst[o++] = b;
    } while (v != 0u);
    if (plen > 0u) {
        memcpy(dst + o, pay, plen);
    }
    return o + plen;
}

int MediaAv1ParseSeqHdr(const uint8_t *pay, uint32_t plen, MediaAv1SeqHdr *out) {
    memset(out, 0, sizeof(*out));
    MediaBitReader br;
    MediaBrInit(&br, pay, plen);
    out->seq_profile = (uint8_t)MediaBrReadBits(&br, 3u);
    (void)MediaBrReadBits(&br, 1u); // still_picture
    const uint32_t reduced = MediaBrReadBits(&br, 1u);
    if (reduced == 0u) {
        if (MediaBrReadBits(&br, 1u) != 0u) {
            return MEDIA_ERR_UNSUPPORTED; // timing_info omitted in compact profile
        }
        const uint32_t init_delay = MediaBrReadBits(&br, 1u);
        const uint32_t ops = MediaBrReadBits(&br, 5u) + 1u;
        for (uint32_t i = 0u; i < ops && !br.err; ++i) {
            (void)MediaBrReadBits(&br, 12u);
            const uint32_t lvl = MediaBrReadBits(&br, 5u);
            if (lvl > 7u) {
                (void)MediaBrReadBits(&br, 1u);
            }
            if (init_delay != 0u && MediaBrReadBits(&br, 1u) != 0u) {
                (void)MediaBrReadBits(&br, 4u);
            }
        }
    } else {
        (void)MediaBrReadBits(&br, 5u);
    }
    const uint32_t wbits = MediaBrReadBits(&br, 4u) + 1u;
    const uint32_t hbits = MediaBrReadBits(&br, 4u) + 1u;
    out->max_width = MediaBrReadBits(&br, wbits) + 1u;
    out->max_height = MediaBrReadBits(&br, hbits) + 1u;
    if (reduced == 0u) {
        if (MediaBrReadBits(&br, 1u) != 0u) {
            (void)MediaBrReadBits(&br, 4u);
            (void)MediaBrReadBits(&br, 3u);
        }
    }
    (void)MediaBrReadBits(&br, 1u); // use_128x128_superblock
    (void)MediaBrReadBits(&br, 1u); // enable_filter_intra
    (void)MediaBrReadBits(&br, 1u); // enable_intra_edge_filter
    if (reduced == 0u) {
        (void)MediaBrReadBits(&br, 4u); // interintra/masked/warped/dual
        out->enable_order_hint = MediaBrReadBits(&br, 1u) != 0u;
        if (out->enable_order_hint) {
            (void)MediaBrReadBits(&br, 2u); // jnt_comp, ref_frame_mvs
        }
        if (MediaBrReadBits(&br, 1u) == 0u) {
            (void)MediaBrReadBits(&br, 1u);
        }
        if (MediaBrReadBits(&br, 1u) == 0u) {
            (void)MediaBrReadBits(&br, 1u);
        }
        if (out->enable_order_hint) {
            (void)MediaBrReadBits(&br, 3u); // order_hint_bits_minus_1
        }
    }
    (void)MediaBrReadBits(&br, 3u); // superres, cdef, restoration
    // Color config
    const uint32_t high_bd = MediaBrReadBits(&br, 1u);
    if (out->seq_profile == 2u && high_bd != 0u) {
        out->bit_depth = MediaBrReadBits(&br, 1u) != 0u ? 12u : 10u;
    } else {
        out->bit_depth = (high_bd != 0u) ? 10u : 8u;
    }
    out->mono_chrome = (out->seq_profile == 1u) ? false : (MediaBrReadBits(&br, 1u) != 0u);
    if (MediaBrReadBits(&br, 1u) != 0u) {
        (void)MediaBrReadBits(&br, 24u);
    }
    if (out->mono_chrome) {
        (void)MediaBrReadBits(&br, 1u); // color_range
        out->subsampling_x = true;
        out->subsampling_y = true;
    } else {
        (void)MediaBrReadBits(&br, 1u); // color_range
        if (out->seq_profile == 0u) {
            out->subsampling_x = true;
            out->subsampling_y = true;
        } else if (out->seq_profile == 1u) {
            out->subsampling_x = false;
            out->subsampling_y = false;
        } else {
            out->subsampling_x = MediaBrReadBits(&br, 1u) != 0u;
            out->subsampling_y = out->subsampling_x ? (MediaBrReadBits(&br, 1u) != 0u) : false;
        }
        if (out->subsampling_x && out->subsampling_y) {
            (void)MediaBrReadBits(&br, 2u); // chroma_sample_position
        }
    }
    (void)MediaBrReadBits(&br, 1u); // separate_uv_delta_q
    out->film_grain_present = MediaBrReadBits(&br, 1u) != 0u;
    return br.err ? MEDIA_ERR_MALFORMED : MEDIA_OK;
}

int MediaAv1SeqSupported(const MediaAv1SeqHdr *seq) {
    if (seq->seq_profile != 0u || seq->bit_depth != 8u || seq->mono_chrome ||
        !seq->subsampling_x || !seq->subsampling_y) {
        return MEDIA_ERR_UNSUPPORTED;
    }
    return MEDIA_OK;
}

void MediaAv1DpbInit(MediaAv1Dpb *dpb) {
    memset(dpb, 0, sizeof(*dpb));
    for (uint32_t i = 0u; i < 8u; ++i) {
        dpb->ref_map[i] = -1;
    }
}

int MediaAv1DpbStep(MediaAv1Dpb *dpb, const MediaAv1FrameHdr *fh,
                    int32_t *out_decode_slot, int32_t *out_display_slot, bool *needs_decode) {
    if (fh->show_existing_frame) {
        if (fh->frame_to_show_map_idx >= 8u || dpb->ref_map[fh->frame_to_show_map_idx] < 0) {
            return MEDIA_ERR_MALFORMED;
        }
        *out_decode_slot = -1;
        *out_display_slot = dpb->ref_map[fh->frame_to_show_map_idx];
        *needs_decode = false;
        return MEDIA_SHOW_EXISTING;
    }
    const int32_t slot = (int32_t)(dpb->next_slot & 7u);
    dpb->next_slot++;
    const uint8_t mask = (fh->frame_type == 0u) ? 0xFFu : fh->refresh_frame_flags;
    for (uint32_t i = 0u; i < 8u; ++i) {
        if ((mask & (1u << i)) != 0u) {
            dpb->ref_map[i] = slot;
        }
    }
    *out_decode_slot = slot;
    *out_display_slot = fh->show_frame ? slot : -1;
    *needs_decode = true;
    return MEDIA_OK;
}

// ---------------------------------------------------------------------------
// VP8 RFC 6386 boolean coder, header parser & 3-slot DPB
// ---------------------------------------------------------------------------

void MediaVp8BencInit(MediaVp8BoolEnc *e) {
    memset(e, 0, sizeof(*e));
    e->range = 255u;
    e->count = -24;
}

void MediaVp8BencBit(MediaVp8BoolEnc *e, uint32_t bit, uint8_t prob) {
    const uint32_t split = 1u + (((e->range - 1u) * (uint32_t)prob) >> 8);
    if (bit != 0u) {
        e->low += split;
        e->range -= split;
    } else {
        e->range = split;
    }
    while (e->range < 128u) {
        e->range <<= 1;
        if ((e->low & (1u << 31)) != 0u) {
            uint32_t i = e->pos;
            while (i > 0u) {
                --i;
                if (e->buf[i] != 0xFFu) {
                    e->buf[i]++;
                    break;
                }
                e->buf[i] = 0u;
            }
        }
        e->low <<= 1;
        if (++e->count == 0) {
            e->count = -8;
            if (e->pos < sizeof(e->buf)) {
                e->buf[e->pos++] = (uint8_t)(e->low >> 24);
            }
            e->low &= 0x00FFFFFFu;
        }
    }
}

void MediaVp8BencLit(MediaVp8BoolEnc *e, uint32_t v, int bits) {
    while (bits-- > 0) {
        MediaVp8BencBit(e, (v >> bits) & 1u, 128u);
    }
}

uint32_t MediaVp8BencFinish(MediaVp8BoolEnc *e) {
    for (int i = 0; i < 32; ++i) {
        MediaVp8BencBit(e, 0u, 128u);
    }
    return e->pos;
}

void MediaVp8BdecInit(MediaVp8BoolDec *d, const uint8_t *buf, uint32_t len) {
    memset(d, 0, sizeof(*d));
    d->buf = buf;
    d->len = len;
    d->range = 255u;
    if (len < 2u) {
        d->err = true;
        return;
    }
    d->value = ((uint32_t)buf[0] << 8) | (uint32_t)buf[1];
    d->pos = 2u;
    d->count = 0;
}

uint32_t MediaVp8BdecBit(MediaVp8BoolDec *d, uint8_t prob) {
    if (d->err) {
        return 0u;
    }
    const uint32_t split = 1u + (((d->range - 1u) * (uint32_t)prob) >> 8);
    const uint32_t bigsplit = split << 8;
    uint32_t bit = 0u;
    if (d->value >= bigsplit) {
        d->range -= split;
        d->value -= bigsplit;
        bit = 1u;
    } else {
        d->range = split;
    }
    while (d->range < 128u) {
        d->range <<= 1;
        d->value <<= 1;
        if (++d->count == 8) {
            d->count = 0;
            if (d->pos < d->len) {
                d->value |= d->buf[d->pos++];
            }
        }
    }
    return bit;
}

uint32_t MediaVp8BdecLit(MediaVp8BoolDec *d, int bits) {
    uint32_t v = 0u;
    while (bits-- > 0) {
        v = (v << 1) | MediaVp8BdecBit(d, 128u);
    }
    return v;
}

int MediaVp8ParseFrameHdr(const uint8_t *pkt, uint32_t len, MediaVp8FrameHdr *out) {
    memset(out, 0, sizeof(*out));
    if (len < 3u) {
        return MEDIA_ERR_MALFORMED;
    }
    const uint32_t tag = (uint32_t)pkt[0] | ((uint32_t)pkt[1] << 8) | ((uint32_t)pkt[2] << 16);
    out->is_keyframe = (tag & 1u) == 0u;
    out->version = (uint8_t)((tag >> 1) & 7u);
    out->show_frame = ((tag >> 4) & 1u) != 0u;
    out->first_part_size = tag >> 5;
    uint32_t off = 3u;
    if (out->is_keyframe) {
        if (len < 10u || pkt[3] != 0x9Du || pkt[4] != 0x01u || pkt[5] != 0x2Au) {
            return MEDIA_ERR_MALFORMED;
        }
        const uint16_t raw_w = (uint16_t)((uint32_t)pkt[6] | ((uint32_t)pkt[7] << 8));
        const uint16_t raw_h = (uint16_t)((uint32_t)pkt[8] | ((uint32_t)pkt[9] << 8));
        out->width = raw_w & 0x3FFFu;
        out->height = raw_h & 0x3FFFu;
        if (out->width == 0u || out->height == 0u) {
            return MEDIA_ERR_MALFORMED;
        }
        off = 10u;
    }
    if (out->first_part_size == 0u || off + out->first_part_size > len) {
        return MEDIA_ERR_MALFORMED;
    }
    MediaVp8BoolDec d;
    MediaVp8BdecInit(&d, pkt + off, out->first_part_size);
    if (out->is_keyframe) {
        out->color_space = (uint8_t)MediaVp8BdecLit(&d, 1);
        out->clamp_type = (uint8_t)MediaVp8BdecLit(&d, 1);
    }
    if (MediaVp8BdecLit(&d, 1) != 0u) {
        return MEDIA_ERR_UNSUPPORTED; // segmentation
    }
    out->filter_type = (uint8_t)MediaVp8BdecLit(&d, 1);
    out->filter_level = (uint8_t)MediaVp8BdecLit(&d, 6);
    out->sharpness_level = (uint8_t)MediaVp8BdecLit(&d, 3);
    if (MediaVp8BdecLit(&d, 1) != 0u) {
        return MEDIA_ERR_UNSUPPORTED; // lf deltas
    }
    (void)MediaVp8BdecLit(&d, 2); // log2_nbr_of_dct_partitions
    out->base_qindex = (uint8_t)MediaVp8BdecLit(&d, 7);
    for (int i = 0; i < 5; ++i) {
        if (MediaVp8BdecLit(&d, 1) != 0u) {
            (void)MediaVp8BdecLit(&d, 5);
        }
    }
    if (out->is_keyframe) {
        out->refresh_entropy_probs = MediaVp8BdecLit(&d, 1) != 0u;
        out->refresh_last = true;
        out->refresh_golden = true;
        out->refresh_altref = true;
    } else {
        out->refresh_golden = MediaVp8BdecLit(&d, 1) != 0u;
        out->refresh_altref = MediaVp8BdecLit(&d, 1) != 0u;
        if (!out->refresh_golden) {
            (void)MediaVp8BdecLit(&d, 2);
        }
        if (!out->refresh_altref) {
            (void)MediaVp8BdecLit(&d, 2);
        }
        (void)MediaVp8BdecLit(&d, 2); // sign biases
        out->refresh_entropy_probs = MediaVp8BdecLit(&d, 1) != 0u;
        out->refresh_last = MediaVp8BdecLit(&d, 1) != 0u;
    }
    out->mb_no_skip_coeff = MediaVp8BdecLit(&d, 1) != 0u;
    if (out->mb_no_skip_coeff) {
        out->prob_skip_false = (uint8_t)MediaVp8BdecLit(&d, 8);
    }
    return d.err ? MEDIA_ERR_MALFORMED : MEDIA_OK;
}

void MediaVp8DpbInit(MediaVp8Dpb *dpb) {
    dpb->last_slot = -1;
    dpb->golden_slot = -1;
    dpb->altref_slot = -1;
    dpb->next_slot = 0;
}

int MediaVp8DpbCommit(MediaVp8Dpb *dpb, const MediaVp8FrameHdr *fh, int32_t *out_slot) {
    if (!fh->is_keyframe && dpb->last_slot < 0) {
        return MEDIA_ERR_MALFORMED;
    }
    const int32_t slot = dpb->next_slot;
    dpb->next_slot = (dpb->next_slot + 1) & 3;
    if (fh->refresh_last) {
        dpb->last_slot = slot;
    }
    if (fh->refresh_golden) {
        dpb->golden_slot = slot;
    }
    if (fh->refresh_altref) {
        dpb->altref_slot = slot;
    }
    *out_slot = slot;
    return MEDIA_OK;
}

// ---------------------------------------------------------------------------
// VP9 uncompressed header, superframe splitter & 8-slot DPB
// ---------------------------------------------------------------------------

int MediaVp9ParseFrameHdr(const uint8_t *pkt, uint32_t len, MediaVp9FrameHdr *out) {
    memset(out, 0, sizeof(*out));
    if (len < 1u) {
        return MEDIA_ERR_MALFORMED;
    }
    MediaBitReader br;
    MediaBrInit(&br, pkt, len);
    const uint32_t marker = MediaBrReadBits(&br, 2u);
    if (marker != 2u) {
        return MEDIA_ERR_MALFORMED;
    }
    const uint32_t p_lo = MediaBrReadBits(&br, 1u);
    const uint32_t p_hi = MediaBrReadBits(&br, 1u);
    out->profile = (uint8_t)(p_lo | (p_hi << 1));
    if (out->profile == 3u) {
        (void)MediaBrReadBits(&br, 1u); // reserved_zero
    }
    out->show_existing_frame = MediaBrReadBits(&br, 1u) != 0u;
    if (out->show_existing_frame) {
        out->frame_to_show_map_idx = (uint8_t)MediaBrReadBits(&br, 3u);
        return br.err ? MEDIA_ERR_MALFORMED : MEDIA_SHOW_EXISTING;
    }
    out->frame_type = (uint8_t)MediaBrReadBits(&br, 1u);
    out->show_frame = MediaBrReadBits(&br, 1u) != 0u;
    out->error_resilient_mode = MediaBrReadBits(&br, 1u) != 0u;

    if (out->frame_type == 0u) {
        const uint32_t s0 = MediaBrReadBits(&br, 8u);
        const uint32_t s1 = MediaBrReadBits(&br, 8u);
        const uint32_t s2 = MediaBrReadBits(&br, 8u);
        if (br.err || s0 != 0x49u || s1 != 0x83u || s2 != 0x42u) {
            return MEDIA_ERR_MALFORMED;
        }
        if (out->profile >= 2u) {
            out->bit_depth = MediaBrReadBits(&br, 1u) != 0u ? 12u : 10u;
        } else {
            out->bit_depth = 8u;
        }
        const uint32_t cs = MediaBrReadBits(&br, 3u);
        if (cs != 7u) {
            (void)MediaBrReadBits(&br, 1u); // color_range
            if (out->profile == 1u || out->profile == 3u) {
                out->subsampling_x = (uint8_t)MediaBrReadBits(&br, 1u);
                out->subsampling_y = (uint8_t)MediaBrReadBits(&br, 1u);
                (void)MediaBrReadBits(&br, 1u);
            } else {
                out->subsampling_x = 1u;
                out->subsampling_y = 1u;
            }
        } else {
            out->subsampling_x = 0u;
            out->subsampling_y = 0u;
        }
        out->width = MediaBrReadBits(&br, 16u) + 1u;
        out->height = MediaBrReadBits(&br, 16u) + 1u;
        out->refresh_frame_flags = 0xFFu;
    } else {
        out->bit_depth = (out->profile >= 2u) ? 10u : 8u;
        out->subsampling_x = 1u;
        out->subsampling_y = 1u;
        uint32_t intra_only = 0u;
        if (!out->show_frame) {
            intra_only = MediaBrReadBits(&br, 1u);
        }
        if (!out->error_resilient_mode) {
            (void)MediaBrReadBits(&br, 2u); // reset_frame_context
        }
        if (intra_only != 0u) {
            const uint32_t s0 = MediaBrReadBits(&br, 8u);
            const uint32_t s1 = MediaBrReadBits(&br, 8u);
            const uint32_t s2 = MediaBrReadBits(&br, 8u);
            if (br.err || s0 != 0x49u || s1 != 0x83u || s2 != 0x42u) {
                return MEDIA_ERR_MALFORMED;
            }
            out->refresh_frame_flags = (uint8_t)MediaBrReadBits(&br, 8u);
            out->width = MediaBrReadBits(&br, 16u) + 1u;
            out->height = MediaBrReadBits(&br, 16u) + 1u;
        } else {
            out->refresh_frame_flags = (uint8_t)MediaBrReadBits(&br, 8u);
            for (uint32_t i = 0u; i < 3u; ++i) {
                out->ref_frame_idx[i] = (uint8_t)MediaBrReadBits(&br, 3u);
                (void)MediaBrReadBits(&br, 1u); // ref_frame_sign_bias
            }
        }
    }
    if (br.err) {
        return MEDIA_ERR_MALFORMED;
    }
    if (out->profile >= 2u) {
        return MEDIA_ERR_UNSUPPORTED;
    }
    return MEDIA_OK;
}

int MediaVp9SplitSuperframe(const uint8_t *pkt, uint32_t len, MediaVp9Span *spans,
                            uint32_t max_spans, uint32_t *out_count) {
    if (len == 0u || max_spans == 0u) {
        return MEDIA_ERR_MALFORMED;
    }
    const uint8_t marker = pkt[len - 1u];
    if ((marker & 0xE0u) != 0xC0u) {
        spans[0].off = 0u;
        spans[0].len = len;
        *out_count = 1u;
        return MEDIA_OK;
    }
    const uint32_t bytes_per_sz = ((uint32_t)(marker >> 3) & 3u) + 1u;
    const uint32_t frames = (uint32_t)(marker & 7u) + 1u;
    const uint32_t idx_size = 2u + frames * bytes_per_sz;
    if (idx_size > len || pkt[len - idx_size] != marker) {
        return MEDIA_ERR_MALFORMED;
    }
    if (frames > max_spans) {
        return MEDIA_ERR_OVERFLOW;
    }
    uint32_t off = 0u;
    const uint8_t *idx = pkt + (len - idx_size) + 1u;
    for (uint32_t i = 0u; i < frames; ++i) {
        uint32_t sz = 0u;
        for (uint32_t b = 0u; b < bytes_per_sz; ++b) {
            sz |= (uint32_t)idx[i * bytes_per_sz + b] << (b * 8u);
        }
        if (off + sz > len - idx_size) {
            return MEDIA_ERR_MALFORMED;
        }
        spans[i].off = off;
        spans[i].len = sz;
        off += sz;
    }
    *out_count = frames;
    return MEDIA_OK;
}

void MediaVp9DpbInit(MediaVp9Dpb *dpb, uint32_t num_slots) {
    memset(dpb, 0, sizeof(*dpb));
    dpb->num_slots = (num_slots > 0u && num_slots <= 10u) ? num_slots : 10u;
    for (uint32_t i = 0u; i < 8u; ++i) {
        dpb->ref_map[i] = -1;
    }
}

int MediaVp9DpbStep(MediaVp9Dpb *dpb, const MediaVp9FrameHdr *fh, bool decode_order,
                    int32_t *cur_slot, int32_t *out_slot, bool *needs_submit) {
    if (fh->show_existing_frame) {
        if (fh->frame_to_show_map_idx >= 8u || dpb->ref_map[fh->frame_to_show_map_idx] < 0) {
            return MEDIA_ERR_MALFORMED;
        }
        *cur_slot = -1;
        *out_slot = dpb->ref_map[fh->frame_to_show_map_idx];
        *needs_submit = false;
        return MEDIA_SHOW_EXISTING;
    }
    // Allocate a slot not currently pinned in ref_map if available.
    int32_t chosen = -1;
    for (uint32_t attempt = 0u; attempt < dpb->num_slots; ++attempt) {
        const int32_t cand = (int32_t)((dpb->next_slot + attempt) % dpb->num_slots);
        bool pinned = false;
        for (uint32_t r = 0u; r < 8u; ++r) {
            if (dpb->ref_map[r] == cand) {
                pinned = true;
                break;
            }
        }
        if (!pinned) {
            chosen = cand;
            break;
        }
    }
    if (chosen < 0) {
        chosen = (int32_t)(dpb->next_slot % dpb->num_slots);
    }
    dpb->next_slot = (uint32_t)(chosen + 1) % dpb->num_slots;
    if (fh->width > 0u && fh->height > 0u) {
        dpb->slot_w[chosen] = fh->width;
        dpb->slot_h[chosen] = fh->height;
    }
    for (uint32_t r = 0u; r < 8u; ++r) {
        if ((fh->refresh_frame_flags & (1u << r)) != 0u) {
            dpb->ref_map[r] = chosen;
        }
    }
    *cur_slot = chosen;
    *out_slot = (fh->show_frame || decode_order) ? chosen : -1;
    *needs_submit = true;
    return MEDIA_OK;
}
