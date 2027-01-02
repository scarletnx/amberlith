// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../check.h"
#include "../mediaref.h"
#include "../report.h"
#include "tests.h"

// Portable video codec bitstream, header, scaling-list, DPB/POC/RPS, and packet-packing
// reference judges covering H.264, HEVC (H.265), AV1, VP8, and VP9.

static const char *const SUITE = "reference";

static uint32_t ReadBe32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint32_t BuildAv1SeqObu(uint8_t *dst, uint32_t profile, uint32_t w, uint32_t h,
                               uint32_t high_bd, uint32_t mono, uint32_t enable_oh,
                               uint32_t film_grain) {
    MediaBitWriter b;
    MediaBwInit(&b);
    MediaBwWriteBits(&b, profile, 3u);
    MediaBwWriteBits(&b, 0u, 1u); // still_picture
    MediaBwWriteBits(&b, 0u, 1u); // reduced_still_picture_header
    MediaBwWriteBits(&b, 0u, 1u); // timing_info_present_flag
    MediaBwWriteBits(&b, 0u, 1u); // initial_display_delay_present_flag
    MediaBwWriteBits(&b, 0u, 5u); // operating_points_cnt_minus_1
    MediaBwWriteBits(&b, 0u, 12u); // operating_point_idc[0]
    MediaBwWriteBits(&b, 4u, 5u); // seq_level_idx[0]
    MediaBwWriteBits(&b, 15u, 4u); // frame_width_bits_minus_1
    MediaBwWriteBits(&b, 15u, 4u); // frame_height_bits_minus_1
    MediaBwWriteBits(&b, w - 1u, 16u);
    MediaBwWriteBits(&b, h - 1u, 16u);
    MediaBwWriteBits(&b, 0u, 1u); // frame_id_numbers_present_flag
    MediaBwWriteBits(&b, 0u, 1u); // use_128x128_superblock
    MediaBwWriteBits(&b, 1u, 1u); // enable_filter_intra
    MediaBwWriteBits(&b, 1u, 1u); // enable_intra_edge_filter
    MediaBwWriteBits(&b, 0u, 4u); // interintra/masked/warped/dual
    MediaBwWriteBits(&b, enable_oh, 1u);
    if (enable_oh != 0u) {
        MediaBwWriteBits(&b, 0u, 2u); // jnt_comp, ref_frame_mvs
    }
    MediaBwWriteBits(&b, 1u, 1u); // seq_choose_screen_content_tools
    MediaBwWriteBits(&b, 1u, 1u); // seq_choose_integer_mv
    if (enable_oh != 0u) {
        MediaBwWriteBits(&b, 6u, 3u); // order_hint_bits_minus_1
    }
    MediaBwWriteBits(&b, 0u, 3u); // superres, cdef, restoration
    // Color config
    MediaBwWriteBits(&b, high_bd, 1u);
    if (profile != 1u) {
        MediaBwWriteBits(&b, mono, 1u);
    }
    MediaBwWriteBits(&b, 0u, 1u); // color_description_present_flag
    MediaBwWriteBits(&b, 0u, 1u); // color_range
    if (mono == 0u && profile == 0u) {
        MediaBwWriteBits(&b, 0u, 2u); // chroma_sample_position
    }
    MediaBwWriteBits(&b, 0u, 1u); // separate_uv_delta_q
    MediaBwWriteBits(&b, film_grain, 1u);
    MediaBwRbspEnd(&b);
    return MediaAv1WrapObu(dst, 1u, b.buf, MediaBwBytes(&b));
}

static uint32_t BuildVp8Keyframe(uint8_t *dst, uint32_t w, uint32_t h) {
    MediaVp8BoolEnc e;
    MediaVp8BencInit(&e);
    MediaVp8BencLit(&e, 0u, 1);  // color_space
    MediaVp8BencLit(&e, 1u, 1);  // clamp_type
    MediaVp8BencLit(&e, 0u, 1);  // segmentation_enabled
    MediaVp8BencLit(&e, 0u, 1);  // filter_type
    MediaVp8BencLit(&e, 12u, 6); // filter_level
    MediaVp8BencLit(&e, 3u, 3);  // sharpness_level
    MediaVp8BencLit(&e, 0u, 1);  // mode_ref_lf_delta_enabled
    MediaVp8BencLit(&e, 0u, 2);  // log2_nbr_of_dct_partitions
    MediaVp8BencLit(&e, 42u, 7); // base_qindex
    for (int i = 0; i < 5; ++i) {
        MediaVp8BencLit(&e, 0u, 1);
    }
    MediaVp8BencLit(&e, 1u, 1);   // refresh_entropy_probs
    MediaVp8BencLit(&e, 1u, 1);   // mb_no_skip_coeff
    MediaVp8BencLit(&e, 180u, 8); // prob_skip_false
    const uint32_t fp_len = MediaVp8BencFinish(&e);
    const uint32_t tag = (0u) | (0u << 1) | (1u << 4) | (fp_len << 5);
    dst[0] = (uint8_t)(tag & 0xFFu);
    dst[1] = (uint8_t)((tag >> 8) & 0xFFu);
    dst[2] = (uint8_t)((tag >> 16) & 0xFFu);
    dst[3] = 0x9Du;
    dst[4] = 0x01u;
    dst[5] = 0x2Au;
    dst[6] = (uint8_t)(w & 0xFFu);
    dst[7] = (uint8_t)((w >> 8) & 0x3Fu);
    dst[8] = (uint8_t)(h & 0xFFu);
    dst[9] = (uint8_t)((h >> 8) & 0x3Fu);
    memcpy(dst + 10u, e.buf, fp_len);
    return 10u + fp_len;
}

static uint32_t BuildVp8Interframe(uint8_t *dst) {
    MediaVp8BoolEnc e;
    MediaVp8BencInit(&e);
    MediaVp8BencLit(&e, 0u, 1);  // segmentation_enabled
    MediaVp8BencLit(&e, 0u, 1);  // filter_type
    MediaVp8BencLit(&e, 18u, 6); // filter_level
    MediaVp8BencLit(&e, 1u, 3);  // sharpness_level
    MediaVp8BencLit(&e, 0u, 1);  // mode_ref_lf_delta_enabled
    MediaVp8BencLit(&e, 0u, 2);  // log2_nbr_of_dct_partitions
    MediaVp8BencLit(&e, 55u, 7); // base_qindex
    for (int i = 0; i < 5; ++i) {
        MediaVp8BencLit(&e, 0u, 1);
    }
    MediaVp8BencLit(&e, 0u, 1); // refresh_golden = 0
    MediaVp8BencLit(&e, 1u, 1); // refresh_altref = 1
    MediaVp8BencLit(&e, 0u, 2); // copy_buffer_to_golden
    MediaVp8BencLit(&e, 0u, 2); // sign biases
    MediaVp8BencLit(&e, 0u, 1); // refresh_entropy_probs = 0
    MediaVp8BencLit(&e, 1u, 1); // refresh_last = 1
    MediaVp8BencLit(&e, 0u, 1); // mb_no_skip_coeff = 0
    const uint32_t fp_len = MediaVp8BencFinish(&e);
    const uint32_t tag = (1u) | (0u << 1) | (1u << 4) | (fp_len << 5);
    dst[0] = (uint8_t)(tag & 0xFFu);
    dst[1] = (uint8_t)((tag >> 8) & 0xFFu);
    dst[2] = (uint8_t)((tag >> 16) & 0xFFu);
    memcpy(dst + 3u, e.buf, fp_len);
    return 3u + fp_len;
}

void RunReferenceMedia(void) {
    // 1. Bitstream primitives: ue/se, leb128, uvlc, ns, su, and overflow/truncation rejection.
    {
        MediaBitWriter bw;
        MediaBwInit(&bw);
        MediaBwWriteUe(&bw, 0u);
        MediaBwWriteUe(&bw, 17u);
        MediaBwWriteSe(&bw, -9);
        MediaBwWriteSe(&bw, 12);
        MediaBwWriteNs(&bw, 0u, 5u);
        MediaBwWriteNs(&bw, 4u, 5u);
        MediaBwWriteSu(&bw, -7, 4u);
        MediaBwWriteSu(&bw, 5, 4u);
        MediaBwAlignZero(&bw);

        MediaBitReader br;
        MediaBrInit(&br, bw.buf, MediaBwBytes(&bw));
        const bool ok_vals =
            MediaBrReadUe(&br) == 0u &&
            MediaBrReadUe(&br) == 17u &&
            MediaBrReadSe(&br) == -9 &&
            MediaBrReadSe(&br) == 12 &&
            MediaBrReadNs(&br, 5u) == 0u &&
            MediaBrReadNs(&br, 5u) == 4u &&
            MediaBrReadSu(&br, 4u) == -7 &&
            MediaBrReadSu(&br, 4u) == 5 &&
            !br.err;

        // Overlong/overflowing LEB128 (>32-bit value) and truncated LEB128 must set err.
        static const uint8_t LEB_GOOD[] = { 0xACu, 0x02u }; // 300
        static const uint8_t LEB_OVF[] = { 0x80u, 0x80u, 0x80u, 0x80u, 0x10u }; // 2^32
        static const uint8_t LEB_TRUNC[] = { 0x80u, 0x80u };
        MediaBitReader r_good, r_ovf, r_trunc;
        MediaBrInit(&r_good, LEB_GOOD, sizeof(LEB_GOOD));
        MediaBrInit(&r_ovf, LEB_OVF, sizeof(LEB_OVF));
        MediaBrInit(&r_trunc, LEB_TRUNC, sizeof(LEB_TRUNC));
        const uint32_t v_good = MediaBrReadLeb128(&r_good);
        (void)MediaBrReadLeb128(&r_ovf);
        (void)MediaBrReadLeb128(&r_trunc);

        CHECK_TRUE(SUITE, "media: bitstream ue, se, ns, su and leb128 round-trip and refuse overflow",
                   CHECK_NONE,
                   ok_vals && !r_good.err && v_good == 300u && r_ovf.err && r_trunc.err,
                   "ok_vals=%d good=%u ovf_err=%d trunc_err=%d",
                   (int)ok_vals, (unsigned)v_good, (int)r_ovf.err, (int)r_trunc.err);
    }

    // 2. H.264 Annex-B -> AVCC framing, SPS/PPS latching, and malformed/overflow rejection.
    {
        static const uint8_t AU1[] = {
            0x00, 0x00, 0x01, 0x09, 0x10,
            0x00, 0x00, 0x00, 0x01, 0x67, 0x42, 0xC0, 0x1E, 0xF4, 0xF2,
            0x00, 0x00, 0x01, 0x68, 0xCE, 0x3C, 0x80,
            0x00, 0x00, 0x00, 0x01, 0x65, 0x88, 0x84, 0x00, 0x00, 0x03, 0x01, 0xFF
        };
        static const uint8_t AU2[] = {
            0x00, 0x00, 0x00, 0x01, 0x67, 0x42, 0xC0, 0x1E, 0xF4, 0xF2,
            0x00, 0x00, 0x01, 0x68, 0xCE, 0x3C, 0x80,
            0x00, 0x00, 0x01, 0x41, 0x9A, 0x22, 0x33
        };
        static const uint8_t BAD_FORBIDDEN[] = { 0x00, 0x00, 0x01, 0x85, 0x11, 0x22 };

        MediaH264AvccState st;
        uint8_t out[128];
        uint32_t out_len = 0u, vcl = 0u;
        MediaH264AvccReset(&st);
        const int r1 = MediaH264AnnexBToAvcc(&st, AU1, sizeof(AU1), out, sizeof(out),
                                             &out_len, &vcl);
        const bool ok1 = r1 == MEDIA_OK && st.has_sps && st.has_pps && st.param_changed &&
                         st.session_dirty && vcl == 1u && st.width == 16u && st.height == 16u &&
                         out_len == 12u && ReadBe32(out) == 8u && out[4] == 0x65u;

        // Second AU with identical SPS/PPS: param_changed resets, session_dirty stays latched.
        const int r2 = MediaH264AnnexBToAvcc(&st, AU2, sizeof(AU2), out, sizeof(out),
                                             &out_len, &vcl);
        const bool ok2 = r2 == MEDIA_OK && !st.param_changed && st.session_dirty &&
                         vcl == 1u && out_len == 8u && ReadBe32(out) == 4u;

        const int r_ovf = MediaH264AnnexBToAvcc(&st, AU1, sizeof(AU1), out, 4u, &out_len, &vcl);
        const int r_bad = MediaH264AnnexBToAvcc(&st, BAD_FORBIDDEN, sizeof(BAD_FORBIDDEN),
                                                out, sizeof(out), &out_len, &vcl);

        CHECK_TRUE(SUITE, "media: H.264 Annex-B to AVCC strips parameter sets, latches dirty and refuses bad NALs",
                   CHECK_NONE,
                   ok1 && ok2 && r_ovf == MEDIA_ERR_OVERFLOW && r_bad == MEDIA_ERR_MALFORMED,
                   "ok1=%d ok2=%d ovf=%d bad=%d", (int)ok1, (int)ok2, r_ovf, r_bad);
    }

    // 3. H.264 Table 7-2 Fall-back Rule B scaling matrices & POC type 0 wraparound.
    {
        static MediaH264SpsScale sps;
        static MediaH264PpsScale pps;
        MediaH264QMatrix qm;
        memset(&sps, 0, sizeof(sps));
        memset(&pps, 0, sizeof(pps));
        sps.seq_scaling_matrix_present = 1u;
        for (uint32_t i = 0u; i < 8u; ++i) {
            sps.seq_scaling_list_present[i] = 1u;
            memset(sps.seq_scaling_list[i], (int)(10u + i * 10u), 64u);
        }
        pps.pic_scaling_matrix_present = 1u;
        pps.transform_8x8_mode = 1u;
        pps.pic_scaling_list_present[0] = 1u;
        pps.pic_scaling_list_present[3] = 1u;
        memset(pps.pic_scaling_list[0], 77, 16u);
        memset(pps.pic_scaling_list[3], 88, 16u);
        MediaH264DeriveScaling(&sps, &pps, &qm);
        const bool ok_scale =
            qm.list4x4[0][0] == 77u && qm.list4x4[1][0] == 77u && qm.list4x4[2][0] == 77u &&
            qm.list4x4[3][0] == 88u && qm.list4x4[4][0] == 88u && qm.list4x4[5][0] == 88u &&
            qm.list8x8[0][0] == 70u && qm.list8x8[1][0] == 80u;

        int32_t msb = 0;
        const int32_t poc_wrap_up = MediaH264PocType0(0, 14u, 2u, 16u, &msb);
        const int32_t poc_wrap_dn = MediaH264PocType0(16, 2u, 14u, 16u, &msb);

        CHECK_TRUE(SUITE, "media: H.264 scaling list Rule B and POC type 0 wraparound match ITU-T spec",
                   CHECK_NONE, ok_scale && poc_wrap_up == 18 && poc_wrap_dn == 14,
                   "ok_scale=%d up=%d dn=%d", (int)ok_scale, (int)poc_wrap_up, (int)poc_wrap_dn);
    }

    // 4. HEVC NAL header, RBSP unescape, profile guard, and scaling list derivation.
    {
        const uint8_t valid_nal[2] = { 0x26u, 0x01u }; // IDR_W_RADL (19), layer 0, tid 1
        const uint8_t bad_tid[2] = { 0x26u, 0x00u };   // tid == 0 forbidden
        const uint8_t bad_forb[2] = { 0xA6u, 0x01u };  // forbidden_zero_bit == 1
        MediaHevcNalHdr hdr;
        const bool ok_nal =
            MediaHevcParseNalHdr(valid_nal, 2u, &hdr) == MEDIA_OK &&
            hdr.nal_unit_type == 19u && hdr.nuh_layer_id == 0u && hdr.nuh_temporal_id_plus1 == 1u &&
            MediaHevcParseNalHdr(bad_tid, 2u, &hdr) == MEDIA_ERR_MALFORMED &&
            MediaHevcParseNalHdr(bad_forb, 2u, &hdr) == MEDIA_ERR_MALFORMED;

        MediaHevcSps sps;
        memset(&sps, 0, sizeof(sps));
        sps.profile_idc = 1u;
        sps.chroma_format_idc = 1u;
        sps.scaling_list_enabled = 1u;
        const bool ok_main8 = MediaHevcSpsSupported(&sps) == MEDIA_OK;
        sps.bit_depth_luma_minus8 = 2u;
        const bool rej_10b = MediaHevcSpsSupported(&sps) == MEDIA_ERR_UNSUPPORTED;
        sps.bit_depth_luma_minus8 = 0u;
        sps.chroma_format_idc = 2u;
        const bool rej_422 = MediaHevcSpsSupported(&sps) == MEDIA_ERR_UNSUPPORTED;

        static MediaHevcPpsScale pps;
        MediaHevcQMatrix qm;
        memset(&pps, 0, sizeof(pps));
        MediaHevcDeriveScaling(&sps, &pps, &qm);
        const bool ok_def = qm.list0[0][0] == 16u && qm.list1[0][63] == 115u &&
                            qm.list1[3][63] == 91u && qm.dc_size2[0] == 16u;

        pps.pps_scaling_list_present = 1u;
        pps.pred_mode_flag[0][0] = 1u;
        memset(pps.scaling_list[0][0], 42, 16u);
        pps.pred_mode_flag[0][1] = 0u;
        pps.pred_matrix_id_delta[0][1] = 1u;
        pps.pred_mode_flag[2][0] = 1u;
        pps.dc_coef_minus8[2][0] = 24u; // DC = 32
        memset(pps.scaling_list[2][0], 55, 64u);
        MediaHevcDeriveScaling(&sps, &pps, &qm);
        const bool ok_custom = qm.list0[0][0] == 42u && qm.list0[1][0] == 42u &&
                               qm.dc_size2[0] == 32u && qm.list2[0][10] == 55u;

        CHECK_TRUE(SUITE, "media: HEVC NAL header, 8-bit 4:2:0 profile guard and scaling lists match spec",
                   CHECK_NONE, ok_nal && ok_main8 && rej_10b && rej_422 && ok_def && ok_custom,
                   "nal=%d main8=%d rej10=%d rej422=%d def=%d custom=%d",
                   (int)ok_nal, (int)ok_main8, (int)rej_10b, (int)rej_422,
                   (int)ok_def, (int)ok_custom);
    }

    // 5. HEVC POC, short-term RPS (StCurrBefore/StCurrAfter), and B-frame reorder DPB.
    {
        MediaHevcDpb dpb;
        MediaHevcDpbInit(&dpb, 16u);
        int32_t st_b[16], st_a[16];
        uint32_t nb = 0u, na = 0u;

        // Decode order: IDR(0), P(4), B(2), B(1), B(3) -> Display order: 0, 1, 2, 3, 4.
        const int32_t p0 = MediaHevcCalcPoc(&dpb, 0u, true, 0u);
        (void)MediaHevcDpbInsertAndRps(&dpb, p0, NULL, 0u, st_b, &nb, st_a, &na);

        const int32_t p4 = MediaHevcCalcPoc(&dpb, 4u, false, 0u);
        const int32_t d4[1] = { -4 };
        (void)MediaHevcDpbInsertAndRps(&dpb, p4, d4, 1u, st_b, &nb, st_a, &na);
        const bool ok_p4 = (p4 == 4 && nb == 1u && st_b[0] == 0 && na == 0u);

        const int32_t p2 = MediaHevcCalcPoc(&dpb, 2u, false, 1u);
        const int32_t d2[2] = { -2, 2 };
        (void)MediaHevcDpbInsertAndRps(&dpb, p2, d2, 2u, st_b, &nb, st_a, &na);
        const bool ok_b2 = (p2 == 2 && nb == 1u && st_b[0] == 0 && na == 1u && st_a[0] == 4);

        const int32_t p1 = MediaHevcCalcPoc(&dpb, 1u, false, 2u);
        const int32_t d1[2] = { -1, 1 };
        (void)MediaHevcDpbInsertAndRps(&dpb, p1, d1, 2u, st_b, &nb, st_a, &na);

        const int32_t p3 = MediaHevcCalcPoc(&dpb, 3u, false, 2u);
        const int32_t d3[2] = { -1, 1 };
        (void)MediaHevcDpbInsertAndRps(&dpb, p3, d3, 2u, st_b, &nb, st_a, &na);

        int32_t out_order[5] = { -1, -1, -1, -1, -1 };
        for (int i = 0; i < 5; ++i) {
            (void)MediaHevcDpbPopDisplay(&dpb, &out_order[i]);
        }
        const bool ok_disp = out_order[0] == 0 && out_order[1] == 1 && out_order[2] == 2 &&
                             out_order[3] == 3 && out_order[4] == 4;

        CHECK_TRUE(SUITE, "media: HEVC POC, short-term RPS sets and B-frame DPB reorder match H.265",
                   CHECK_NONE, ok_p4 && ok_b2 && ok_disp,
                   "p4=%d b2=%d disp=%d,%d,%d,%d,%d", (int)ok_p4, (int)ok_b2,
                   (int)out_order[0], (int)out_order[1], (int)out_order[2], (int)out_order[3], (int)out_order[4]);
    }

    // 6. AV1 OBU framing, prefix-truncation safety, 66x66 sequence header & profile guard.
    {
        uint8_t obu_66[128];
        const uint32_t n66 = BuildAv1SeqObu(obu_66, 0u, 66u, 66u, 0u, 0u, 1u, 1u);
        uint32_t cur = 0u;
        MediaAv1Obu obu;
        MediaAv1SeqHdr seq;
        const bool ok_66 =
            MediaAv1ObuNext(obu_66, n66, &cur, &obu) == MEDIA_OK &&
            obu.obu_type == 1u && cur == n66 &&
            MediaAv1ParseSeqHdr(obu_66 + obu.payload_off, obu.payload_len, &seq) == MEDIA_OK &&
            seq.max_width == 66u && seq.max_height == 66u && seq.bit_depth == 8u &&
            !seq.mono_chrome && seq.film_grain_present &&
            MediaAv1SeqSupported(&seq) == MEDIA_OK;

        // Every strict prefix truncation must fail cleanly with zero OOB reads.
        bool trunc_ok = true;
        for (uint32_t t = 0u; t < n66; ++t) {
            uint32_t c = 0u;
            MediaAv1Obu o;
            if (MediaAv1ObuNext(obu_66, t, &c, &o) == MEDIA_OK) {
                trunc_ok = false;
                break;
            }
        }

        // Forbidden bit set must fail.
        uint8_t bad_obu[4] = { 0x8Au, 0x01u, 0x00u, 0x00u };
        uint32_t bad_cur = 0u;
        const bool rej_forb = MediaAv1ObuNext(bad_obu, sizeof(bad_obu), &bad_cur, &obu) ==
                              MEDIA_ERR_MALFORMED;

        // 10-bit, monochrome, and Profile 1 (4:4:4) must return MEDIA_ERR_UNSUPPORTED.
        uint8_t obu_10[128], obu_mono[128], obu_p1[128];
        const uint32_t n10 = BuildAv1SeqObu(obu_10, 0u, 64u, 64u, 1u, 0u, 0u, 0u);
        const uint32_t nmn = BuildAv1SeqObu(obu_mono, 0u, 64u, 64u, 0u, 1u, 0u, 0u);
        const uint32_t np1 = BuildAv1SeqObu(obu_p1, 1u, 64u, 64u, 0u, 0u, 0u, 0u);
        MediaAv1SeqHdr s10, smn, sp1;
        cur = 0u;
        (void)MediaAv1ObuNext(obu_10, n10, &cur, &obu);
        (void)MediaAv1ParseSeqHdr(obu_10 + obu.payload_off, obu.payload_len, &s10);
        cur = 0u;
        (void)MediaAv1ObuNext(obu_mono, nmn, &cur, &obu);
        (void)MediaAv1ParseSeqHdr(obu_mono + obu.payload_off, obu.payload_len, &smn);
        cur = 0u;
        (void)MediaAv1ObuNext(obu_p1, np1, &cur, &obu);
        (void)MediaAv1ParseSeqHdr(obu_p1 + obu.payload_off, obu.payload_len, &sp1);
        const bool rej_guard =
            MediaAv1SeqSupported(&s10) == MEDIA_ERR_UNSUPPORTED &&
            MediaAv1SeqSupported(&smn) == MEDIA_ERR_UNSUPPORTED &&
            MediaAv1SeqSupported(&sp1) == MEDIA_ERR_UNSUPPORTED;

        CHECK_TRUE(SUITE, "media: AV1 OBU framing, 66x66 sequence header, truncation safety and profile guard",
                   CHECK_NONE, ok_66 && trunc_ok && rej_forb && rej_guard,
                   "ok66=%d trunc=%d forb=%d guard=%d",
                   (int)ok_66, (int)trunc_ok, (int)rej_forb, (int)rej_guard);
    }

    // 7. AV1 8-slot DPB, hidden multi-tile interframe, and show_existing_frame zero-decode.
    {
        MediaAv1Dpb dpb;
        MediaAv1DpbInit(&dpb);
        MediaAv1FrameHdr kf;
        memset(&kf, 0, sizeof(kf));
        kf.frame_type = 0u;
        kf.show_frame = true;
        kf.width = 66u;
        kf.height = 66u;
        int32_t dec_slot = -1, disp_slot = -1;
        bool need_dec = false;
        const int r0 = MediaAv1DpbStep(&dpb, &kf, &dec_slot, &disp_slot, &need_dec);
        const bool ok_kf = (r0 == MEDIA_OK && dec_slot == 0 && disp_slot == 0 && need_dec &&
                            dpb.ref_map[7] == 0);

        MediaAv1FrameHdr inter;
        memset(&inter, 0, sizeof(inter));
        inter.frame_type = 1u;
        inter.show_frame = false; // hidden 2x2 tile interframe
        inter.tile_cols = 2u;
        inter.tile_rows = 2u;
        inter.refresh_frame_flags = 0x04u; // slot 2
        const int r1 = MediaAv1DpbStep(&dpb, &inter, &dec_slot, &disp_slot, &need_dec);
        const bool ok_inter = (r1 == MEDIA_OK && dec_slot == 1 && disp_slot == -1 && need_dec &&
                               dpb.ref_map[2] == 1 && dpb.ref_map[0] == 0);

        MediaAv1FrameHdr se;
        memset(&se, 0, sizeof(se));
        se.show_existing_frame = true;
        se.frame_to_show_map_idx = 2u;
        const int r2 = MediaAv1DpbStep(&dpb, &se, &dec_slot, &disp_slot, &need_dec);
        const bool ok_se = (r2 == MEDIA_SHOW_EXISTING && dec_slot == -1 && disp_slot == 1 &&
                            !need_dec);

        CHECK_TRUE(SUITE, "media: AV1 8-slot DPB tracks keyframe, hidden interframe and show_existing_frame",
                   CHECK_NONE, ok_kf && ok_inter && ok_se,
                   "kf=%d inter=%d se=%d", (int)ok_kf, (int)ok_inter, (int)ok_se);
    }

    // 8. VP8 RFC 6386 boolean coder, keyframe/interframe header, DPB refresh & malformed refusal.
    {
        uint8_t kf_buf[256], inter_buf[256];
        const uint32_t kf_n = BuildVp8Keyframe(kf_buf, 320u, 240u);
        const uint32_t in_n = BuildVp8Interframe(inter_buf);
        MediaVp8FrameHdr kf_h, in_h;
        MediaVp8Dpb dpb;
        MediaVp8DpbInit(&dpb);
        int32_t s0 = -1, s1 = -1;

        const bool ok_kf =
            MediaVp8ParseFrameHdr(kf_buf, kf_n, &kf_h) == MEDIA_OK &&
            kf_h.is_keyframe && kf_h.width == 320u && kf_h.height == 240u &&
            kf_h.clamp_type == 1u && kf_h.filter_level == 12u && kf_h.sharpness_level == 3u &&
            kf_h.base_qindex == 42u && kf_h.mb_no_skip_coeff && kf_h.prob_skip_false == 180u &&
            MediaVp8DpbCommit(&dpb, &kf_h, &s0) == MEDIA_OK &&
            dpb.last_slot == 0 && dpb.golden_slot == 0 && dpb.altref_slot == 0;

        const bool ok_in =
            MediaVp8ParseFrameHdr(inter_buf, in_n, &in_h) == MEDIA_OK &&
            !in_h.is_keyframe && in_h.filter_level == 18u && in_h.base_qindex == 55u &&
            in_h.refresh_last && !in_h.refresh_golden && in_h.refresh_altref &&
            MediaVp8DpbCommit(&dpb, &in_h, &s1) == MEDIA_OK &&
            s1 == 1 && dpb.last_slot == 1 && dpb.golden_slot == 0 && dpb.altref_slot == 1;

        // Corrupt sync code and truncated packet must be refused.
        kf_buf[3] = 0x00u;
        const bool rej_bad =
            MediaVp8ParseFrameHdr(kf_buf, kf_n, &kf_h) == MEDIA_ERR_MALFORMED &&
            MediaVp8ParseFrameHdr(kf_buf, 5u, &kf_h) == MEDIA_ERR_MALFORMED;

        CHECK_TRUE(SUITE, "media: VP8 RFC 6386 boolean header, partial DPB refresh and malformed rejection",
                   CHECK_NONE, ok_kf && ok_in && rej_bad,
                   "kf=%d in=%d rej=%d", (int)ok_kf, (int)ok_in, (int)rej_bad);
    }

    // 9. VP9 uncompressed header (real 32x32 bitstream), 8-slot DPB, show_existing & superframe.
    {
        static const uint8_t VP9_KF[40] = {
            0x82, 0x49, 0x83, 0x42, 0x00, 0x01, 0xf0, 0x01, 0xf6, 0x00, 0x38, 0x24, 0x1c, 0x18,
            0x42, 0x00, 0x00, 0x30, 0x60, 0x00, 0x00, 0x10, 0xdf, 0xff, 0xf9, 0xa6, 0x57, 0xff,
            0xff, 0xff, 0xfa, 0x65, 0xaf, 0xff, 0xff, 0xff, 0xfd, 0x8a, 0x60, 0x00
        };
        static const uint8_t VP9_INTER[15] = {
            0x86, 0x00, 0x40, 0x92, 0x9c, 0x00, 0x49, 0x40, 0x00, 0x03, 0x20, 0x00, 0x00, 0x43, 0x40
        };
        static const uint8_t VP9_SE[1] = { 0x88u }; // show_existing_frame=1, idx=0

        MediaVp9FrameHdr h0, h1, hse;
        MediaVp9Dpb dpb;
        MediaVp9DpbInit(&dpb, 10u);
        int32_t c0 = -1, o0 = -1, c1 = -1, o1 = -1, cse = -1, ose = -1;
        bool sub0 = false, sub1 = false, subse = false;

        const bool ok_kf =
            MediaVp9ParseFrameHdr(VP9_KF, sizeof(VP9_KF), &h0) == MEDIA_OK &&
            h0.profile == 0u && h0.frame_type == 0u && h0.show_frame &&
            h0.bit_depth == 8u && h0.subsampling_x == 1u && h0.subsampling_y == 1u &&
            h0.width == 32u && h0.height == 32u &&
            MediaVp9DpbStep(&dpb, &h0, false, &c0, &o0, &sub0) == MEDIA_OK &&
            sub0 && c0 == 0 && o0 == 0 && dpb.ref_map[7] == 0;

        const bool ok_in =
            MediaVp9ParseFrameHdr(VP9_INTER, sizeof(VP9_INTER), &h1) == MEDIA_OK &&
            h1.frame_type == 1u &&
            MediaVp9DpbStep(&dpb, &h1, false, &c1, &o1, &sub1) == MEDIA_OK &&
            sub1 && c1 != c0;

        const bool ok_se =
            MediaVp9ParseFrameHdr(VP9_SE, sizeof(VP9_SE), &hse) == MEDIA_SHOW_EXISTING &&
            MediaVp9DpbStep(&dpb, &hse, false, &cse, &ose, &subse) == MEDIA_SHOW_EXISTING &&
            !subse && ose == dpb.ref_map[0];

        // Build a 2-frame Annex-B superframe (1-byte lengths: 40 and 15, marker 0xC1).
        uint8_t sf[40 + 15 + 4];
        memcpy(sf, VP9_KF, 40u);
        memcpy(sf + 40u, VP9_INTER, 15u);
        sf[55] = 0xC1u;
        sf[56] = 40u;
        sf[57] = 15u;
        sf[58] = 0xC1u;
        MediaVp9Span spans[4];
        uint32_t scount = 0u;
        const bool ok_sf =
            MediaVp9SplitSuperframe(sf, sizeof(sf), spans, 4u, &scount) == MEDIA_OK &&
            scount == 2u && spans[0].off == 0u && spans[0].len == 40u &&
            spans[1].off == 40u && spans[1].len == 15u;

        // Profile 2 (10-bit) must return MEDIA_ERR_UNSUPPORTED.
        uint8_t prof2_kf[sizeof(VP9_KF)];
        memcpy(prof2_kf, VP9_KF, sizeof(VP9_KF));
        prof2_kf[0] = 0x92u; // marker=2 (10), profile_lo=0, profile_hi=1 -> profile 2
        MediaVp9FrameHdr hp2;
        const bool rej_p2 =
            MediaVp9ParseFrameHdr(prof2_kf, sizeof(prof2_kf), &hp2) == MEDIA_ERR_UNSUPPORTED;

        CHECK_TRUE(SUITE, "media: VP9 header, 8-slot DPB, show_existing, superframe split and profile guard",
                   CHECK_NONE, ok_kf && ok_in && ok_se && ok_sf && rej_p2,
                   "kf=%d in=%d se=%d sf=%d p2=%d",
                   (int)ok_kf, (int)ok_in, (int)ok_se, (int)ok_sf, (int)rej_p2);
    }
}
