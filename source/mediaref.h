// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_MEDIAREF_H
#define AMBERLITH_MEDIAREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Portable video codec bitstream, header, scaling-list, DPB/POC/RPS, and packet-packing
// reference judges covering H.264, HEVC (H.265), AV1, VP8, and VP9. Self-contained C11 with
// no host decoder SDK or external media libraries.

#define MEDIA_OK              0
#define MEDIA_ERR_MALFORMED  -1
#define MEDIA_ERR_OVERFLOW   -2
#define MEDIA_ERR_UNSUPPORTED -3
#define MEDIA_SHOW_EXISTING   1

// MSB-first bit reader with strict bounds checking.
typedef struct {
    const uint8_t *data;
    uint32_t bit_len;
    uint32_t bit_pos;
    bool err;
} MediaBitReader;

// MSB-first bit writer for building synthetic test bitstreams.
typedef struct {
    uint8_t buf[512];
    uint32_t bit_pos;
} MediaBitWriter;

void MediaBrInit(MediaBitReader *r, const uint8_t *data, uint32_t byte_len);
uint32_t MediaBrReadBits(MediaBitReader *r, uint32_t n);
uint32_t MediaBrReadUe(MediaBitReader *r);
int32_t MediaBrReadSe(MediaBitReader *r);
uint32_t MediaBrReadLeb128(MediaBitReader *r);
uint32_t MediaBrReadUvlc(MediaBitReader *r);
uint32_t MediaBrReadNs(MediaBitReader *r, uint32_t n);
int32_t MediaBrReadSu(MediaBitReader *r, uint32_t n);

void MediaBwInit(MediaBitWriter *w);
void MediaBwWriteBits(MediaBitWriter *w, uint32_t v, uint32_t n);
void MediaBwWriteUe(MediaBitWriter *w, uint32_t v);
void MediaBwWriteSe(MediaBitWriter *w, int32_t v);
void MediaBwWriteNs(MediaBitWriter *w, uint32_t v, uint32_t n);
void MediaBwWriteSu(MediaBitWriter *w, int32_t v, uint32_t n);
void MediaBwAlignZero(MediaBitWriter *w);
void MediaBwRbspEnd(MediaBitWriter *w);
uint32_t MediaBwBytes(const MediaBitWriter *w);

// Annex-B start code scanner (3-byte and 4-byte) and RBSP unescaping (00 00 03 -> 00 00).
bool MediaAnnexBNext(const uint8_t *buf, uint32_t len, uint32_t *cursor,
                     uint32_t *nal_off, uint32_t *nal_len);
uint32_t MediaRbspUnescape(const uint8_t *src, uint32_t len, uint8_t *dst, uint32_t dst_cap);

// H.264 Annex-B -> AVCC framing, SPS/PPS state, scaling list Rule B, and POC/DPB.
typedef struct {
    bool has_sps;
    bool has_pps;
    bool param_changed;
    bool session_dirty;
    uint8_t sps_bytes[128];
    uint32_t sps_len;
    uint8_t pps_bytes[128];
    uint32_t pps_len;
    uint32_t profile_idc;
    uint32_t level_idc;
    uint32_t width;
    uint32_t height;
    uint32_t log2_max_frame_num;
    uint32_t poc_type;
    uint32_t num_ref_frames;
} MediaH264AvccState;

typedef struct {
    uint8_t seq_scaling_matrix_present;
    uint8_t seq_scaling_list_present[8];
    uint8_t seq_scaling_list[8][64];
} MediaH264SpsScale;

typedef struct {
    uint8_t pic_scaling_matrix_present;
    uint8_t transform_8x8_mode;
    uint8_t pic_scaling_list_present[8];
    uint8_t pic_scaling_list[8][64];
} MediaH264PpsScale;

typedef struct {
    uint8_t list4x4[6][16];
    uint8_t list8x8[2][64];
} MediaH264QMatrix;

void MediaH264AvccReset(MediaH264AvccState *st);
int MediaH264AnnexBToAvcc(MediaH264AvccState *st, const uint8_t *in, uint32_t in_len,
                          uint8_t *out, uint32_t out_cap, uint32_t *out_len,
                          uint32_t *vcl_count);
void MediaH264DeriveScaling(const MediaH264SpsScale *sps, const MediaH264PpsScale *pps,
                            MediaH264QMatrix *qm);
int32_t MediaH264PocType0(int32_t prev_poc_msb, uint32_t prev_poc_lsb,
                          uint32_t cur_poc_lsb, uint32_t max_poc_lsb,
                          int32_t *out_poc_msb);

// HEVC (H.265) NAL header, profile guard, scaling list derivation, POC/RPS/DPB.
typedef struct {
    uint8_t nal_unit_type;
    uint8_t nuh_layer_id;
    uint8_t nuh_temporal_id_plus1;
} MediaHevcNalHdr;

typedef struct {
    uint8_t profile_idc;
    uint8_t chroma_format_idc;
    uint8_t bit_depth_luma_minus8;
    uint8_t bit_depth_chroma_minus8;
    uint8_t scaling_list_enabled;
} MediaHevcSps;

typedef struct {
    uint8_t pps_scaling_list_present;
    uint8_t pred_mode_flag[4][6];
    uint8_t pred_matrix_id_delta[4][6];
    uint8_t dc_coef_minus8[4][6];
    uint8_t scaling_list[4][6][64];
} MediaHevcPpsScale;

typedef struct {
    uint8_t list0[6][16];
    uint8_t list1[6][64];
    uint8_t list2[6][64];
    uint8_t list3[2][64];
    uint8_t dc_size2[6];
    uint8_t dc_size3[2];
} MediaHevcQMatrix;

typedef struct {
    int32_t poc;
    bool active;
    bool output_pending;
} MediaHevcDpbSlot;

typedef struct {
    MediaHevcDpbSlot slots[16];
    int32_t prev_tid0_poc_msb;
    uint32_t prev_tid0_poc_lsb;
    uint32_t max_poc_lsb;
} MediaHevcDpb;

int MediaHevcParseNalHdr(const uint8_t *raw, uint32_t len, MediaHevcNalHdr *out);
int MediaHevcSpsSupported(const MediaHevcSps *sps);
void MediaHevcDeriveScaling(const MediaHevcSps *sps, const MediaHevcPpsScale *pps,
                            MediaHevcQMatrix *qm);
void MediaHevcDpbInit(MediaHevcDpb *dpb, uint32_t max_poc_lsb);
int32_t MediaHevcCalcPoc(MediaHevcDpb *dpb, uint32_t poc_lsb, bool is_idr, uint8_t tid);
int MediaHevcDpbInsertAndRps(MediaHevcDpb *dpb, int32_t cur_poc,
                             const int32_t *delta_pocs, uint32_t num_refs,
                             int32_t *st_before, uint32_t *n_before,
                             int32_t *st_after, uint32_t *n_after);
int MediaHevcDpbPopDisplay(MediaHevcDpb *dpb, int32_t *out_poc);

// AV1 OBU framing, sequence/frame headers, profile guard, multi-tile & 8-slot DPB.
typedef struct {
    uint8_t obu_type;
    bool has_extension;
    uint8_t temporal_id;
    uint8_t spatial_id;
    uint32_t payload_off;
    uint32_t payload_len;
} MediaAv1Obu;

typedef struct {
    uint8_t seq_profile;
    uint32_t max_width;
    uint32_t max_height;
    uint8_t bit_depth;
    bool mono_chrome;
    bool subsampling_x;
    bool subsampling_y;
    bool enable_order_hint;
    bool film_grain_present;
} MediaAv1SeqHdr;

typedef struct {
    bool show_existing_frame;
    uint8_t frame_to_show_map_idx;
    uint8_t frame_type;
    bool show_frame;
    uint32_t width;
    uint32_t height;
    uint8_t refresh_frame_flags;
    uint8_t ref_frame_idx[7];
    uint8_t tile_cols;
    uint8_t tile_rows;
    bool apply_grain;
    uint16_t grain_seed;
} MediaAv1FrameHdr;

typedef struct {
    bool has_seq;
    MediaAv1SeqHdr seq;
    int32_t ref_map[8];
    uint32_t next_slot;
} MediaAv1Dpb;

int MediaAv1ObuNext(const uint8_t *buf, uint32_t len, uint32_t *cursor, MediaAv1Obu *out);
uint32_t MediaAv1WrapObu(uint8_t *dst, uint8_t obu_type, const uint8_t *pay, uint32_t plen);
int MediaAv1ParseSeqHdr(const uint8_t *pay, uint32_t plen, MediaAv1SeqHdr *out);
int MediaAv1SeqSupported(const MediaAv1SeqHdr *seq);
void MediaAv1DpbInit(MediaAv1Dpb *dpb);
int MediaAv1DpbStep(MediaAv1Dpb *dpb, const MediaAv1FrameHdr *fh,
                    int32_t *out_decode_slot, int32_t *out_display_slot, bool *needs_decode);

// VP8 RFC 6386 boolean coder, keyframe/interframe header & 3-slot reference DPB.
typedef struct {
    uint8_t buf[512];
    uint32_t pos;
    uint32_t low;
    uint32_t range;
    int count;
} MediaVp8BoolEnc;

typedef struct {
    const uint8_t *buf;
    uint32_t len;
    uint32_t pos;
    uint32_t value;
    uint32_t range;
    int count;
    bool err;
} MediaVp8BoolDec;

typedef struct {
    bool is_keyframe;
    uint8_t version;
    bool show_frame;
    uint32_t first_part_size;
    uint32_t width;
    uint32_t height;
    uint8_t color_space;
    uint8_t clamp_type;
    uint8_t filter_type;
    uint8_t filter_level;
    uint8_t sharpness_level;
    uint8_t base_qindex;
    bool refresh_entropy_probs;
    bool refresh_last;
    bool refresh_golden;
    bool refresh_altref;
    bool mb_no_skip_coeff;
    uint8_t prob_skip_false;
} MediaVp8FrameHdr;

typedef struct {
    int32_t last_slot;
    int32_t golden_slot;
    int32_t altref_slot;
    int32_t next_slot;
} MediaVp8Dpb;

void MediaVp8BencInit(MediaVp8BoolEnc *e);
void MediaVp8BencBit(MediaVp8BoolEnc *e, uint32_t bit, uint8_t prob);
void MediaVp8BencLit(MediaVp8BoolEnc *e, uint32_t v, int bits);
uint32_t MediaVp8BencFinish(MediaVp8BoolEnc *e);

void MediaVp8BdecInit(MediaVp8BoolDec *d, const uint8_t *buf, uint32_t len);
uint32_t MediaVp8BdecBit(MediaVp8BoolDec *d, uint8_t prob);
uint32_t MediaVp8BdecLit(MediaVp8BoolDec *d, int bits);

int MediaVp8ParseFrameHdr(const uint8_t *pkt, uint32_t len, MediaVp8FrameHdr *out);
void MediaVp8DpbInit(MediaVp8Dpb *dpb);
int MediaVp8DpbCommit(MediaVp8Dpb *dpb, const MediaVp8FrameHdr *fh, int32_t *out_slot);

// VP9 uncompressed header, superframe index splitter, profile guard & 8-slot DPB.
typedef struct {
    uint8_t profile;
    bool show_existing_frame;
    uint8_t frame_to_show_map_idx;
    uint8_t frame_type;
    bool show_frame;
    bool error_resilient_mode;
    uint8_t bit_depth;
    uint8_t subsampling_x;
    uint8_t subsampling_y;
    uint32_t width;
    uint32_t height;
    uint8_t refresh_frame_flags;
    uint8_t ref_frame_idx[3];
} MediaVp9FrameHdr;

typedef struct {
    int32_t ref_map[8];
    uint32_t slot_w[10];
    uint32_t slot_h[10];
    uint32_t num_slots;
    uint32_t next_slot;
} MediaVp9Dpb;

typedef struct {
    uint32_t off;
    uint32_t len;
} MediaVp9Span;

int MediaVp9ParseFrameHdr(const uint8_t *pkt, uint32_t len, MediaVp9FrameHdr *out);
int MediaVp9SplitSuperframe(const uint8_t *pkt, uint32_t len, MediaVp9Span *spans,
                            uint32_t max_spans, uint32_t *out_count);
void MediaVp9DpbInit(MediaVp9Dpb *dpb, uint32_t num_slots);
int MediaVp9DpbStep(MediaVp9Dpb *dpb, const MediaVp9FrameHdr *fh, bool decode_order,
                    int32_t *cur_slot, int32_t *out_slot, bool *needs_submit);

#endif // AMBERLITH_MEDIAREF_H
