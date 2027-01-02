// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "codecref.h"

#include <math.h>
#include <string.h>

#include "cryptoref.h"

static uint16_t RdLe16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t RdLe32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t RdLe64(const uint8_t *p) {
    return (uint64_t)RdLe32(p) | ((uint64_t)RdLe32(p + 4u) << 32);
}

// ---- Opus packet framing (RFC 6716 §3 & RFC 8251 §4) ----------------------------------------

void CodecOpusTocDecode(uint8_t toc, uint32_t sample_rate, CodecOpusToc *out) {
    const uint8_t cfg = (uint8_t)(toc >> 3);
    // Frame duration in 0.1 ms units (25 = 2.5 ms, 50 = 5 ms, 100 = 10 ms, ..., 600 = 60 ms)
    uint32_t tenths_ms;
    if (cfg < 12u) {
        out->mode = CODEC_OPUS_SILK;
        out->bandwidth = (uint8_t)(cfg / 4u); // 0=NB, 1=MB, 2=WB
        static const uint32_t SILK_MS[4] = {100u, 200u, 400u, 600u};
        tenths_ms = SILK_MS[cfg & 3u];
    } else if (cfg < 16u) {
        out->mode = CODEC_OPUS_HYBRID;
        out->bandwidth = (uint8_t)(3u + ((cfg - 12u) >> 1)); // 3=SWB, 4=FB
        tenths_ms = (cfg & 1u) ? 200u : 100u;
    } else {
        out->mode = CODEC_OPUS_CELT;
        static const uint8_t CELT_BW[4] = {0u, 2u, 3u, 4u}; // NB, WB, SWB, FB
        out->bandwidth = CELT_BW[(cfg - 16u) >> 2];
        static const uint32_t CELT_MS[4] = {25u, 50u, 100u, 200u};
        tenths_ms = CELT_MS[cfg & 3u];
    }
    out->frame_samples = (sample_rate * tenths_ms) / 10000u;
    out->stereo = (toc & 0x04u) != 0u;
}

static bool OpusReadLen(const uint8_t *pkt, size_t end, size_t *pos, uint16_t *out) {
    if (*pos >= end) {
        return false;
    }
    const uint8_t b0 = pkt[(*pos)++];
    if (b0 < 252u) {
        *out = b0;
        return true;
    }
    if (*pos >= end) {
        return false;
    }
    const uint8_t b1 = pkt[(*pos)++];
    *out = (uint16_t)((uint32_t)b1 * 4u + b0);
    return true;
}

int32_t CodecOpusParse(const uint8_t *pkt, size_t len, bool self_delimited, CodecOpusPacket *out) {
    if (len == 0u) {
        return CODEC_E_FORMAT;
    }
    const uint8_t toc = pkt[0];
    const uint8_t code = toc & 3u;
    CodecOpusToc info;
    CodecOpusTocDecode(toc, 48000u, &info);

    size_t pos = 1u;
    size_t data_end = len;
    uint8_t nframes = 0;

    if (code == 0u) {
        nframes = 1u;
        uint16_t sz = 0;
        if (self_delimited) {
            if (!OpusReadLen(pkt, data_end, &pos, &sz) || sz > 1275u || pos + sz > data_end) {
                return CODEC_E_FORMAT;
            }
            out->frame_off[0] = (uint32_t)pos;
            out->frame_size[0] = sz;
            pos += sz;
        } else {
            const size_t rem = data_end - pos;
            if (rem > 1275u) {
                return CODEC_E_FORMAT;
            }
            out->frame_off[0] = (uint32_t)pos;
            out->frame_size[0] = (uint16_t)rem;
            pos = data_end;
        }
    } else if (code == 1u) {
        nframes = 2u;
        if (self_delimited) {
            uint16_t sz = 0;
            if (!OpusReadLen(pkt, data_end, &pos, &sz) || sz > 1275u ||
                pos + (size_t)sz * 2u > data_end) {
                return CODEC_E_FORMAT;
            }
            out->frame_off[0] = (uint32_t)pos;
            out->frame_size[0] = sz;
            out->frame_off[1] = (uint32_t)(pos + sz);
            out->frame_size[1] = sz;
            pos += (size_t)sz * 2u;
        } else {
            const size_t rem = data_end - pos;
            if ((rem & 1u) != 0u || (rem / 2u) > 1275u) {
                return CODEC_E_FORMAT;
            }
            const uint16_t sz = (uint16_t)(rem / 2u);
            out->frame_off[0] = (uint32_t)pos;
            out->frame_size[0] = sz;
            out->frame_off[1] = (uint32_t)(pos + sz);
            out->frame_size[1] = sz;
            pos = data_end;
        }
    } else if (code == 2u) {
        nframes = 2u;
        uint16_t sz0 = 0;
        if (!OpusReadLen(pkt, data_end, &pos, &sz0) || sz0 > 1275u) {
            return CODEC_E_FORMAT;
        }
        uint16_t sz1 = 0;
        if (self_delimited) {
            if (!OpusReadLen(pkt, data_end, &pos, &sz1) || sz1 > 1275u ||
                pos + sz0 + sz1 > data_end) {
                return CODEC_E_FORMAT;
            }
            out->frame_off[0] = (uint32_t)pos;
            out->frame_size[0] = sz0;
            out->frame_off[1] = (uint32_t)(pos + sz0);
            out->frame_size[1] = sz1;
            pos += (size_t)sz0 + sz1;
        } else {
            if (pos + sz0 > data_end) {
                return CODEC_E_FORMAT;
            }
            const size_t rem = data_end - (pos + sz0);
            if (rem > 1275u) {
                return CODEC_E_FORMAT;
            }
            out->frame_off[0] = (uint32_t)pos;
            out->frame_size[0] = sz0;
            out->frame_off[1] = (uint32_t)(pos + sz0);
            out->frame_size[1] = (uint16_t)rem;
            pos = data_end;
        }
    } else {
        if (pos >= data_end) {
            return CODEC_E_FORMAT;
        }
        const uint8_t ch = pkt[pos++];
        const bool vbr = (ch & 0x80u) != 0u;
        const bool pad = (ch & 0x40u) != 0u;
        nframes = ch & 0x3Fu;
        if (nframes == 0u || (uint32_t)nframes * info.frame_samples > 5760u) {
            return CODEC_E_FORMAT;
        }
        size_t pad_bytes = 0;
        if (pad) {
            uint8_t p;
            do {
                if (pos >= data_end) {
                    return CODEC_E_FORMAT;
                }
                p = pkt[pos++];
                const size_t add = (p == 255u) ? 254u : (size_t)p;
                // RFC 8251 §4: header + pad bytes cannot exceed packet length
                if (pad_bytes + add > data_end - pos) {
                    return CODEC_E_FORMAT;
                }
                pad_bytes += add;
            } while (p == 255u);
            data_end -= pad_bytes;
        }
        if (vbr) {
            const uint8_t explicit_n = self_delimited ? nframes : (uint8_t)(nframes - 1u);
            size_t sum = 0;
            for (uint8_t i = 0; i < explicit_n; ++i) {
                uint16_t sz = 0;
                if (!OpusReadLen(pkt, data_end, &pos, &sz) || sz > 1275u) {
                    return CODEC_E_FORMAT;
                }
                out->frame_size[i] = sz;
                sum += sz;
            }
            if (pos + sum > data_end) {
                return CODEC_E_FORMAT;
            }
            if (!self_delimited) {
                const size_t last_sz = data_end - (pos + sum);
                if (last_sz > 1275u) {
                    return CODEC_E_FORMAT;
                }
                out->frame_size[nframes - 1u] = (uint16_t)last_sz;
                sum += last_sz;
            }
            for (uint8_t i = 0; i < nframes; ++i) {
                out->frame_off[i] = (uint32_t)pos;
                pos += out->frame_size[i];
            }
            pos += pad_bytes;
        } else {
            uint16_t sz = 0;
            if (self_delimited) {
                if (!OpusReadLen(pkt, data_end, &pos, &sz) || sz > 1275u ||
                    pos + (size_t)sz * nframes > data_end) {
                    return CODEC_E_FORMAT;
                }
            } else {
                const size_t rem = data_end - pos;
                if ((rem % nframes) != 0u || (rem / nframes) > 1275u) {
                    return CODEC_E_FORMAT;
                }
                sz = (uint16_t)(rem / nframes);
            }
            for (uint8_t i = 0; i < nframes; ++i) {
                out->frame_off[i] = (uint32_t)pos;
                out->frame_size[i] = sz;
                pos += sz;
            }
            pos += pad_bytes;
        }
    }
    out->frame_count = nframes;
    out->packet_end = (uint32_t)pos;
    return (int32_t)nframes;
}

int32_t CodecOpusSamples(const uint8_t *pkt, size_t len, uint32_t sample_rate) {
    if (len == 0u) {
        return CODEC_E_FORMAT;
    }
    CodecOpusToc info;
    CodecOpusTocDecode(pkt[0], sample_rate, &info);
    const uint8_t code = pkt[0] & 3u;
    uint32_t nframes;
    if (code == 0u) {
        nframes = 1u;
    } else if (code == 1u || code == 2u) {
        nframes = 2u;
    } else {
        if (len < 2u) {
            return CODEC_E_FORMAT;
        }
        nframes = pkt[1] & 0x3Fu;
        if (nframes == 0u) {
            return CODEC_E_FORMAT;
        }
    }
    const uint32_t total = nframes * info.frame_samples;
    if (total > (sample_rate * 120u) / 1000u) {
        return CODEC_E_FORMAT;
    }
    return (int32_t)total;
}

// ---- Vorbis IMDCT & Ogg page framing --------------------------------------------------------

void CodecVorbisImdct(const float *in, float *out, uint32_t n) {
    static const double PI = 3.14159265358979323846;
    const uint32_t m = n / 2u;
    const double scale = PI / (double)(4u * m);
    for (uint32_t i = 0; i < n; ++i) {
        double sum = 0.0;
        const uint32_t a = 2u * i + 1u + m;
        for (uint32_t k = 0; k < m; ++k) {
            const uint32_t turn = (a * (2u * k + 1u)) % (8u * m);
            sum += (double)in[k] * cos(scale * (double)turn);
        }
        out[i] = (float)sum;
    }
}

int32_t CodecOggParsePage(const uint8_t *buf, size_t len, CodecOggPage *out) {
    if (len < 27u || memcmp(buf, "OggS", 4u) != 0 || buf[4] != 0u) {
        return CODEC_E_FORMAT;
    }
    const uint8_t nseg = buf[26];
    if (27u + (size_t)nseg > len) {
        return CODEC_E_FORMAT;
    }
    uint32_t payload = 0;
    for (uint8_t i = 0; i < nseg; ++i) {
        payload += buf[27u + i];
    }
    const size_t total = 27u + (size_t)nseg + (size_t)payload;
    if (total > len) {
        return CODEC_E_FORMAT;
    }
    const uint32_t want_crc = RdLe32(buf + 22u);
    const CryptoCrcSpec ogg_crc = {32u, false, 0x04C11DB7u, 0x00000000u, 0x00000000u};
    uint32_t crc = CryptoCrcCompute(&ogg_crc, buf, 22u);
    static const uint8_t ZERO4[4] = {0, 0, 0, 0};
    crc = CryptoCrcUpdate(&ogg_crc, crc, ZERO4, 4u);
    crc = CryptoCrcUpdate(&ogg_crc, crc, buf + 26u, total - 26u);
    if (crc != want_crc) {
        return CODEC_E_CHECK;
    }
    out->header_type = buf[5];
    out->granule = RdLe64(buf + 6u);
    out->serial = RdLe32(buf + 14u);
    out->seqno = RdLe32(buf + 18u);
    out->segments = nseg;
    out->payload_off = 27u + (uint32_t)nseg;
    out->payload_len = payload;
    return (int32_t)total;
}

// ---- FLAC raw frame decoder (RFC 9639) ------------------------------------------------------

typedef struct {
    const uint8_t *src;
    size_t len;
    size_t bit_pos;
} FlacBits;

static bool FbRead(FlacBits *b, uint32_t n, uint32_t *out) {
    if (b->bit_pos + n > b->len * 8u) {
        return false;
    }
    uint32_t v = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const size_t bp = b->bit_pos++;
        v = (v << 1) | ((b->src[bp >> 3] >> (7u - (bp & 7u))) & 1u);
    }
    *out = v;
    return true;
}

static bool FbReadSigned(FlacBits *b, uint32_t n, int32_t *out) {
    uint32_t u = 0;
    if (!FbRead(b, n, &u)) {
        return false;
    }
    if (n < 32u && (u & (1u << (n - 1u))) != 0u) {
        u |= (~0u << n);
    }
    *out = (int32_t)u;
    return true;
}

static bool FbReadUnary(FlacBits *b, uint32_t *out) {
    uint32_t cnt = 0;
    for (;;) {
        uint32_t bit = 0;
        if (!FbRead(b, 1u, &bit)) {
            return false;
        }
        if (bit != 0u) {
            *out = cnt;
            return true;
        }
        ++cnt;
    }
}

static bool FbReadUtf8(FlacBits *b, uint64_t *out) {
    uint32_t b0 = 0;
    if (!FbRead(b, 8u, &b0)) {
        return false;
    }
    if ((b0 & 0x80u) == 0u) {
        *out = b0;
        return true;
    }
    uint32_t extra = 0;
    uint64_t v = 0;
    if ((b0 & 0xE0u) == 0xC0u) {
        extra = 1u;
        v = b0 & 0x1Fu;
    } else if ((b0 & 0xF0u) == 0xE0u) {
        extra = 2u;
        v = b0 & 0x0Fu;
    } else if ((b0 & 0xF8u) == 0xF0u) {
        extra = 3u;
        v = b0 & 0x07u;
    } else if ((b0 & 0xFCu) == 0xF8u) {
        extra = 4u;
        v = b0 & 0x03u;
    } else if ((b0 & 0xFEu) == 0xFCu) {
        extra = 5u;
        v = b0 & 0x01u;
    } else if (b0 == 0xFEu) {
        extra = 6u;
        v = 0u;
    } else {
        return false;
    }
    for (uint32_t i = 0; i < extra; ++i) {
        uint32_t bx = 0;
        if (!FbRead(b, 8u, &bx) || (bx & 0xC0u) != 0x80u) {
            return false;
        }
        v = (v << 6) | (bx & 0x3Fu);
    }
    *out = v;
    return true;
}

static bool FlacDecodeResidual(FlacBits *b, uint32_t blocksize, uint32_t order, int32_t *out) {
    uint32_t method = 0, porder = 0;
    if (!FbRead(b, 2u, &method) || method > 1u || !FbRead(b, 4u, &porder)) {
        return false;
    }
    const uint32_t nparts = 1u << porder;
    const uint32_t pbits = (method == 0u) ? 4u : 5u;
    const uint32_t esc = (1u << pbits) - 1u;
    if ((blocksize % nparts) != 0u) {
        return false;
    }
    const uint32_t part_len = blocksize / nparts;
    uint32_t idx = order;
    for (uint32_t p = 0; p < nparts; ++p) {
        uint32_t k = 0;
        if (!FbRead(b, pbits, &k)) {
            return false;
        }
        const uint32_t count = (p == 0u) ? (part_len - order) : part_len;
        if (k == esc) {
            uint32_t raw_bits = 0;
            if (!FbRead(b, 5u, &raw_bits)) {
                return false;
            }
            for (uint32_t i = 0; i < count; ++i) {
                int32_t v = 0;
                if (raw_bits > 0u && !FbReadSigned(b, raw_bits, &v)) {
                    return false;
                }
                out[idx++] = v;
            }
        } else {
            for (uint32_t i = 0; i < count; ++i) {
                uint32_t q = 0, r = 0;
                if (!FbReadUnary(b, &q) || (k > 0u && !FbRead(b, k, &r))) {
                    return false;
                }
                const uint32_t u = (q << k) | r;
                out[idx++] = (u & 1u) ? -(int32_t)((u >> 1) + 1u) : (int32_t)(u >> 1);
            }
        }
    }
    return true;
}

static bool FlacDecodeSubframe(FlacBits *b, uint32_t blocksize, uint32_t bps, int32_t *out) {
    uint32_t zero = 0, type = 0, wasted_flag = 0;
    if (!FbRead(b, 1u, &zero) || zero != 0u || !FbRead(b, 6u, &type) ||
        !FbRead(b, 1u, &wasted_flag)) {
        return false;
    }
    uint32_t wasted = 0;
    if (wasted_flag != 0u) {
        uint32_t u = 0;
        if (!FbReadUnary(b, &u)) {
            return false;
        }
        wasted = u + 1u;
        if (wasted >= bps) {
            return false;
        }
        bps -= wasted;
    }
    if (type == 0u) {
        int32_t v = 0;
        if (!FbReadSigned(b, bps, &v)) {
            return false;
        }
        for (uint32_t i = 0; i < blocksize; ++i) {
            out[i] = v;
        }
    } else if (type == 1u) {
        for (uint32_t i = 0; i < blocksize; ++i) {
            if (!FbReadSigned(b, bps, &out[i])) {
                return false;
            }
        }
    } else if (type >= 8u && type <= 12u) {
        const uint32_t order = type - 8u;
        for (uint32_t i = 0; i < order; ++i) {
            if (!FbReadSigned(b, bps, &out[i])) {
                return false;
            }
        }
        if (!FlacDecodeResidual(b, blocksize, order, out)) {
            return false;
        }
        for (uint32_t i = order; i < blocksize; ++i) {
            int64_t pred = 0;
            if (order == 1u) {
                pred = out[i - 1u];
            } else if (order == 2u) {
                pred = 2 * (int64_t)out[i - 1u] - out[i - 2u];
            } else if (order == 3u) {
                pred = 3 * (int64_t)out[i - 1u] - 3 * (int64_t)out[i - 2u] + out[i - 3u];
            } else if (order == 4u) {
                pred = 4 * (int64_t)out[i - 1u] - 6 * (int64_t)out[i - 2u] +
                       4 * (int64_t)out[i - 3u] - out[i - 4u];
            }
            out[i] = (int32_t)(pred + out[i]);
        }
    } else if (type >= 32u) {
        const uint32_t order = (type - 32u) + 1u;
        for (uint32_t i = 0; i < order; ++i) {
            if (!FbReadSigned(b, bps, &out[i])) {
                return false;
            }
        }
        uint32_t prec = 0;
        int32_t shift = 0;
        if (!FbRead(b, 4u, &prec) || prec == 15u || !FbReadSigned(b, 5u, &shift) || shift < 0) {
            return false;
        }
        prec += 1u;
        int32_t coeffs[32];
        for (uint32_t i = 0; i < order; ++i) {
            if (!FbReadSigned(b, prec, &coeffs[i])) {
                return false;
            }
        }
        if (!FlacDecodeResidual(b, blocksize, order, out)) {
            return false;
        }
        for (uint32_t i = order; i < blocksize; ++i) {
            int64_t sum = 0;
            for (uint32_t j = 0; j < order; ++j) {
                sum += (int64_t)coeffs[j] * (int64_t)out[i - 1u - j];
            }
            out[i] = (int32_t)((sum >> shift) + out[i]);
        }
    } else {
        return false;
    }
    if (wasted > 0u) {
        for (uint32_t i = 0; i < blocksize; ++i) {
            out[i] = (int32_t)((uint32_t)out[i] << wasted);
        }
    }
    return true;
}

int32_t CodecFlacDecodeFrame(const uint8_t *src, size_t src_len, uint8_t *pcm_out,
                             size_t max_samples, bool big_endian, size_t *consumed) {
    FlacBits b = {src, src_len, 0};
    uint32_t sync = 0, res0 = 0, strat = 0, bs_code = 0, sr_code = 0, ch_code = 0, ss_code = 0,
             res1 = 0;
    if (!FbRead(&b, 14u, &sync) || sync != 0x3FFEu || !FbRead(&b, 1u, &res0) || res0 != 0u ||
        !FbRead(&b, 1u, &strat) || !FbRead(&b, 4u, &bs_code) || !FbRead(&b, 4u, &sr_code) ||
        !FbRead(&b, 4u, &ch_code) || !FbRead(&b, 3u, &ss_code) || !FbRead(&b, 1u, &res1) ||
        res1 != 0u) {
        return CODEC_E_FORMAT;
    }
    uint64_t frame_num = 0;
    if (!FbReadUtf8(&b, &frame_num)) {
        return CODEC_E_FORMAT;
    }
    uint32_t blocksize = 0;
    if (bs_code == 1u) {
        blocksize = 192u;
    } else if (bs_code >= 2u && bs_code <= 5u) {
        blocksize = 576u << (bs_code - 2u);
    } else if (bs_code == 6u) {
        uint32_t v = 0;
        if (!FbRead(&b, 8u, &v)) {
            return CODEC_E_FORMAT;
        }
        blocksize = v + 1u;
    } else if (bs_code == 7u) {
        uint32_t v = 0;
        if (!FbRead(&b, 16u, &v)) {
            return CODEC_E_FORMAT;
        }
        blocksize = v + 1u;
    } else if (bs_code >= 8u) {
        blocksize = 256u << (bs_code - 8u);
    } else {
        return CODEC_E_FORMAT;
    }
    if (sr_code == 12u) {
        uint32_t skip = 0;
        if (!FbRead(&b, 8u, &skip)) {
            return CODEC_E_FORMAT;
        }
    } else if (sr_code == 13u || sr_code == 14u) {
        uint32_t skip = 0;
        if (!FbRead(&b, 16u, &skip)) {
            return CODEC_E_FORMAT;
        }
    }
    const size_t hdr_bytes = b.bit_pos / 8u;
    uint32_t hdr_crc = 0;
    if (!FbRead(&b, 8u, &hdr_crc)) {
        return CODEC_E_FORMAT;
    }
    const CryptoCrcSpec crc8_spec = {8u, false, 0x07u, 0x00u, 0x00u};
    if (CryptoCrcCompute(&crc8_spec, src, hdr_bytes) != hdr_crc) {
        return CODEC_E_CHECK;
    }
    if (blocksize > max_samples || blocksize > 1024u) {
        return CODEC_E_SPACE;
    }
    const uint32_t bps = (ss_code == 4u) ? 16u : 16u;
    static int32_t ch0[1024], ch1[1024];
    const uint32_t bps0 = (ch_code == 9u) ? (bps + 1u) : bps;
    const uint32_t bps1 = (ch_code == 8u || ch_code == 10u) ? (bps + 1u) : bps;
    if (!FlacDecodeSubframe(&b, blocksize, bps0, ch0) ||
        !FlacDecodeSubframe(&b, blocksize, bps1, ch1)) {
        return CODEC_E_FORMAT;
    }
    // Zero-pad to byte boundary
    while ((b.bit_pos & 7u) != 0u) {
        uint32_t z = 0;
        if (!FbRead(&b, 1u, &z) || z != 0u) {
            return CODEC_E_FORMAT;
        }
    }
    const size_t frame_bytes = b.bit_pos / 8u;
    uint32_t want_crc16 = 0;
    if (!FbRead(&b, 16u, &want_crc16)) {
        return CODEC_E_FORMAT;
    }
    const CryptoCrcSpec crc16_spec = {16u, false, 0x8005u, 0x0000u, 0x0000u};
    if (CryptoCrcCompute(&crc16_spec, src, frame_bytes) != want_crc16) {
        return CODEC_E_CHECK;
    }
    // Stereo decorrelation
    for (uint32_t i = 0; i < blocksize; ++i) {
        int32_t l = ch0[i], r = ch1[i];
        if (ch_code == 8u) {
            r = l - r;
        } else if (ch_code == 9u) {
            l = l + r;
        } else if (ch_code == 10u) {
            const int32_t side = r;
            const int32_t mid = (l << 1) | (side & 1);
            l = (mid + side) >> 1;
            r = (mid - side) >> 1;
        }
        const uint16_t ul = (uint16_t)(int16_t)l;
        const uint16_t ur = (uint16_t)(int16_t)r;
        uint8_t *p = pcm_out + (size_t)i * 4u;
        if (big_endian) {
            p[0] = (uint8_t)(ul >> 8);
            p[1] = (uint8_t)ul;
            p[2] = (uint8_t)(ur >> 8);
            p[3] = (uint8_t)ur;
        } else {
            p[0] = (uint8_t)ul;
            p[1] = (uint8_t)(ul >> 8);
            p[2] = (uint8_t)ur;
            p[3] = (uint8_t)(ur >> 8);
        }
    }
    if (consumed) {
        *consumed = frame_bytes + 2u;
    }
    return (int32_t)blocksize;
}

// ---- Still-image decoders (BMP & PNM -> RGBA8888) -------------------------------------------

int32_t CodecBmpDecode(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                       uint32_t pitch, uint32_t *out_w, uint32_t *out_h) {
    if (src_len < 54u || src[0] != 'B' || src[1] != 'M') {
        return CODEC_E_FORMAT;
    }
    const uint32_t pix_off = RdLe32(src + 10u);
    const uint32_t dib_sz = RdLe32(src + 14u);
    const int32_t sw = (int32_t)RdLe32(src + 18u);
    const int32_t sh = (int32_t)RdLe32(src + 22u);
    const uint16_t planes = RdLe16(src + 26u);
    const uint16_t bpp = RdLe16(src + 28u);
    const uint32_t comp = RdLe32(src + 30u);
    if (dib_sz < 40u || sw <= 0 || sh == 0 || planes != 1u || comp != 0u) {
        return CODEC_E_FORMAT;
    }
    if (bpp != 24u && bpp != 32u && bpp != 8u) {
        return CODEC_E_FORMAT;
    }
    const uint32_t w = (uint32_t)sw;
    const bool top_down = sh < 0;
    const uint32_t h = top_down ? (uint32_t)(-sh) : (uint32_t)sh;
    if (pitch < w * 4u || (size_t)pitch * (h - 1u) + (size_t)w * 4u > dst_cap) {
        return CODEC_E_SPACE;
    }
    const uint32_t row_bytes = ((w * (uint32_t)bpp + 31u) / 32u) * 4u;
    if (pix_off > src_len || (size_t)row_bytes * h > src_len - pix_off) {
        return CODEC_E_FORMAT;
    }
    const uint8_t *pal = src + 14u + dib_sz;
    if (bpp == 8u && (14u + (size_t)dib_sz + 1024u > pix_off)) {
        return CODEC_E_FORMAT;
    }
    for (uint32_t y = 0; y < h; ++y) {
        const uint32_t sy = top_down ? y : (h - 1u - y);
        const uint8_t *srow = src + pix_off + (size_t)sy * row_bytes;
        uint8_t *drow = dst + (size_t)y * pitch;
        for (uint32_t x = 0; x < w; ++x) {
            if (bpp == 24u) {
                drow[x * 4u + 0u] = srow[x * 3u + 2u];
                drow[x * 4u + 1u] = srow[x * 3u + 1u];
                drow[x * 4u + 2u] = srow[x * 3u + 0u];
                drow[x * 4u + 3u] = 255u;
            } else if (bpp == 32u) {
                drow[x * 4u + 0u] = srow[x * 4u + 2u];
                drow[x * 4u + 1u] = srow[x * 4u + 1u];
                drow[x * 4u + 2u] = srow[x * 4u + 0u];
                drow[x * 4u + 3u] = srow[x * 4u + 3u];
            } else {
                const uint8_t idx = srow[x];
                drow[x * 4u + 0u] = pal[idx * 4u + 2u];
                drow[x * 4u + 1u] = pal[idx * 4u + 1u];
                drow[x * 4u + 2u] = pal[idx * 4u + 0u];
                drow[x * 4u + 3u] = 255u;
            }
        }
    }
    if (out_w) {
        *out_w = w;
    }
    if (out_h) {
        *out_h = h;
    }
    return CODEC_OK;
}

static bool PnmSkipWs(const uint8_t *s, size_t len, size_t *pos) {
    while (*pos < len) {
        const uint8_t c = s[*pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            (*pos)++;
        } else if (c == '#') {
            while (*pos < len && s[*pos] != '\n') {
                (*pos)++;
            }
        } else {
            break;
        }
    }
    return *pos < len;
}

static bool PnmReadUint(const uint8_t *s, size_t len, size_t *pos, uint32_t *out) {
    if (!PnmSkipWs(s, len, pos)) {
        return false;
    }
    if (s[*pos] < '0' || s[*pos] > '9') {
        return false;
    }
    uint32_t v = 0;
    while (*pos < len && s[*pos] >= '0' && s[*pos] <= '9') {
        v = v * 10u + (uint32_t)(s[*pos] - '0');
        (*pos)++;
    }
    *out = v;
    return true;
}

int32_t CodecPnmDecode(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                       uint32_t pitch, uint32_t *out_w, uint32_t *out_h) {
    if (src_len < 3u || src[0] != 'P' || src[1] < '1' || src[1] > '6') {
        return CODEC_E_FORMAT;
    }
    const uint8_t kind = (uint8_t)(src[1] - '0');
    size_t pos = 2u;
    uint32_t w = 0, h = 0, maxv = 255u;
    if (!PnmReadUint(src, src_len, &pos, &w) || !PnmReadUint(src, src_len, &pos, &h) || w == 0u ||
        h == 0u) {
        return CODEC_E_FORMAT;
    }
    if (kind != 1u && kind != 4u) {
        if (!PnmReadUint(src, src_len, &pos, &maxv) || maxv == 0u || maxv > 255u) {
            return CODEC_E_FORMAT;
        }
    }
    if (pitch < w * 4u || (size_t)pitch * (h - 1u) + (size_t)w * 4u > dst_cap) {
        return CODEC_E_SPACE;
    }
    if (kind >= 4u) {
        if (pos >= src_len || (src[pos] != ' ' && src[pos] != '\t' && src[pos] != '\r' &&
                               src[pos] != '\n')) {
            return CODEC_E_FORMAT;
        }
        ++pos;
    }
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t *drow = dst + (size_t)y * pitch;
        if (kind == 4u) {
            const uint32_t rb = (w + 7u) / 8u;
            if (pos + rb > src_len) {
                return CODEC_E_FORMAT;
            }
            for (uint32_t x = 0; x < w; ++x) {
                const uint8_t bit = (src[pos + (x >> 3)] >> (7u - (x & 7u))) & 1u;
                const uint8_t v = bit ? 0u : 255u;
                drow[x * 4u + 0u] = v;
                drow[x * 4u + 1u] = v;
                drow[x * 4u + 2u] = v;
                drow[x * 4u + 3u] = 255u;
            }
            pos += rb;
        } else if (kind == 5u) {
            if (pos + w > src_len) {
                return CODEC_E_FORMAT;
            }
            for (uint32_t x = 0; x < w; ++x) {
                const uint8_t v = (uint8_t)((src[pos++] * 255u + maxv / 2u) / maxv);
                drow[x * 4u + 0u] = v;
                drow[x * 4u + 1u] = v;
                drow[x * 4u + 2u] = v;
                drow[x * 4u + 3u] = 255u;
            }
        } else if (kind == 6u) {
            if (pos + (size_t)w * 3u > src_len) {
                return CODEC_E_FORMAT;
            }
            for (uint32_t x = 0; x < w; ++x) {
                drow[x * 4u + 0u] = (uint8_t)((src[pos++] * 255u + maxv / 2u) / maxv);
                drow[x * 4u + 1u] = (uint8_t)((src[pos++] * 255u + maxv / 2u) / maxv);
                drow[x * 4u + 2u] = (uint8_t)((src[pos++] * 255u + maxv / 2u) / maxv);
                drow[x * 4u + 3u] = 255u;
            }
        } else if (kind == 1u || kind == 2u) {
            for (uint32_t x = 0; x < w; ++x) {
                uint32_t raw = 0;
                if (!PnmReadUint(src, src_len, &pos, &raw)) {
                    return CODEC_E_FORMAT;
                }
                const uint8_t v = (kind == 1u)
                                      ? (raw ? 0u : 255u)
                                      : (uint8_t)((raw * 255u + maxv / 2u) / maxv);
                drow[x * 4u + 0u] = v;
                drow[x * 4u + 1u] = v;
                drow[x * 4u + 2u] = v;
                drow[x * 4u + 3u] = 255u;
            }
        } else {
            for (uint32_t x = 0; x < w; ++x) {
                uint32_t r = 0, g = 0, bv = 0;
                if (!PnmReadUint(src, src_len, &pos, &r) ||
                    !PnmReadUint(src, src_len, &pos, &g) ||
                    !PnmReadUint(src, src_len, &pos, &bv)) {
                    return CODEC_E_FORMAT;
                }
                drow[x * 4u + 0u] = (uint8_t)((r * 255u + maxv / 2u) / maxv);
                drow[x * 4u + 1u] = (uint8_t)((g * 255u + maxv / 2u) / maxv);
                drow[x * 4u + 2u] = (uint8_t)((bv * 255u + maxv / 2u) / maxv);
                drow[x * 4u + 3u] = 255u;
            }
        }
    }
    if (out_w) {
        *out_w = w;
    }
    if (out_h) {
        *out_h = h;
    }
    return CODEC_OK;
}
