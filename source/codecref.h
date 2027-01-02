// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_CODECREF_H
#define AMBERLITH_CODECREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    CODEC_OK = 0,
    CODEC_E_FORMAT = -1,
    CODEC_E_SPACE = -2,
    CODEC_E_CHECK = -3,
};

// ---- Opus packet framing (RFC 6716 / RFC 8251) ----------------------------------------------

typedef enum {
    CODEC_OPUS_SILK = 0,
    CODEC_OPUS_HYBRID = 1,
    CODEC_OPUS_CELT = 2,
} CodecOpusMode;

typedef struct {
    CodecOpusMode mode;
    uint8_t bandwidth; // 0=NB, 1=MB, 2=WB, 3=SWB, 4=FB
    uint32_t frame_samples;
    bool stereo;
} CodecOpusToc;

typedef struct {
    uint8_t frame_count;
    uint16_t frame_size[48];
    uint32_t frame_off[48];
    uint32_t packet_end;
} CodecOpusPacket;

void CodecOpusTocDecode(uint8_t toc, uint32_t sample_rate, CodecOpusToc *out);
int32_t CodecOpusParse(const uint8_t *pkt, size_t len, bool self_delimited, CodecOpusPacket *out);
int32_t CodecOpusSamples(const uint8_t *pkt, size_t len, uint32_t sample_rate);

// ---- Vorbis IMDCT & Ogg framing (Vorbis I / RFC 3533) ---------------------------------------

void CodecVorbisImdct(const float *in, float *out, uint32_t n);

typedef struct {
    uint8_t header_type;
    uint64_t granule;
    uint32_t serial;
    uint32_t seqno;
    uint8_t segments;
    uint32_t payload_off;
    uint32_t payload_len;
} CodecOggPage;

int32_t CodecOggParsePage(const uint8_t *buf, size_t len, CodecOggPage *out);

// ---- FLAC frame decoder (RFC 9639) ----------------------------------------------------------

/// Decode one raw FLAC frame into 16-bit interleaved stereo PCM (BE or LE).
/// Returns decoded samples per channel (> 0) or negative CODEC_E_*.
int32_t CodecFlacDecodeFrame(const uint8_t *src, size_t src_len, uint8_t *pcm_out,
                             size_t max_samples, bool big_endian, size_t *consumed);

// ---- Still-image decoders (BMP / PNM -> RGBA8888) -------------------------------------------

int32_t CodecBmpDecode(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                       uint32_t pitch, uint32_t *out_w, uint32_t *out_h);

int32_t CodecPnmDecode(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                       uint32_t pitch, uint32_t *out_w, uint32_t *out_h);

#endif
