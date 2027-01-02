// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../auddspref.h"
#include "../check.h"
#include "../report.h"
#include "tests.h"

// Portable audio DSP, resampling, lag/SNR verification, WSOLA time-stretching, wire-format
// packing, IMA ADPCM, and playback-ring stall/latency accounting judges.

static const char *const SUITE = "reference";
static const double TEST_PI = 3.14159265358979323846;

static void GenStereoTone(int16_t *dst, uint32_t start, uint32_t count, uint32_t rate,
                          double fl, double fr, double amp) {
    for (uint32_t i = 0u; i < count; ++i) {
        const double t = (double)(start + i) / (double)rate;
        const double vl = amp * sin(2.0 * TEST_PI * fl * t);
        const double vr = amp * sin(2.0 * TEST_PI * fr * t);
        dst[i * 2u] = (int16_t)(vl >= 0.0 ? vl + 0.5 : vl - 0.5);
        dst[i * 2u + 1u] = (int16_t)(vr >= 0.0 ? vr + 0.5 : vr - 0.5);
    }
}

static void GenAnalyticMultiTone(int16_t *dst, uint32_t frames, uint32_t rate) {
    for (uint32_t i = 0u; i < frames; ++i) {
        const double t = (double)i / (double)rate;
        const double vl = 12000.0 * sin(2.0 * TEST_PI * 1000.0 * t);
        const double vr = 8000.0 * sin(2.0 * TEST_PI * 5000.0 * t) +
                          4000.0 * sin(2.0 * TEST_PI * 300.0 * t);
        dst[i * 2u] = (int16_t)(vl >= 0.0 ? vl + 0.5 : vl - 0.5);
        dst[i * 2u + 1u] = (int16_t)(vr >= 0.0 ? vr + 0.5 : vr - 0.5);
    }
}

void RunReferenceAudDsp(void) {
    // 1. Stereo resamplers (44100 -> 48000 Hz) against analytic ground truth via lag/SNR judge.
    {
        enum { IN_N = 2205, OUT_N = 2400 };
        static int16_t in_buf[IN_N * 2];
        static int16_t ref_48[OUT_N * 2];
        static int16_t out_hold[OUT_N * 2];
        static int16_t out_near[OUT_N * 2];
        static int16_t out_lin[OUT_N * 2];
        static int16_t out_gau[OUT_N * 2];
        static int16_t out_sinc[OUT_N * 2];

        GenAnalyticMultiTone(in_buf, IN_N, 44100u);
        GenAnalyticMultiTone(ref_48, OUT_N, 48000u);

        const uint32_t n_hold = AudDspResampleStereo(in_buf, IN_N, 44100u, out_hold, OUT_N, 48000u,
                                                     AUD_INTERP_HOLD);
        const uint32_t n_near = AudDspResampleStereo(in_buf, IN_N, 44100u, out_near, OUT_N, 48000u,
                                                     AUD_INTERP_NEAREST);
        const uint32_t n_lin = AudDspResampleStereo(in_buf, IN_N, 44100u, out_lin, OUT_N, 48000u,
                                                    AUD_INTERP_LINEAR);
        const uint32_t n_gau = AudDspResampleStereo(in_buf, IN_N, 44100u, out_gau, OUT_N, 48000u,
                                                    AUD_INTERP_GAUSS);
        const uint32_t n_sinc = AudDspResampleStereo(in_buf, IN_N, 44100u, out_sinc, OUT_N, 48000u,
                                                     AUD_INTERP_SINC);

        AudCompareResult c_hold, c_near, c_lin, c_gau, c_sinc;
        const bool ok_cmp =
            AudDspCompareStereo(ref_48, OUT_N, out_hold, n_hold, 4, 64u, &c_hold) &&
            AudDspCompareStereo(ref_48, OUT_N, out_near, n_near, 4, 64u, &c_near) &&
            AudDspCompareStereo(ref_48, OUT_N, out_lin, n_lin, 4, 64u, &c_lin) &&
            AudDspCompareStereo(ref_48, OUT_N, out_gau, n_gau, 4, 64u, &c_gau) &&
            AudDspCompareStereo(ref_48, OUT_N, out_sinc, n_sinc, 4, 64u, &c_sinc);

        // Quality ordering: SINC > LINEAR > NEAREST > HOLD, and SINC exceeds 50 dB SNR.
        const bool ok_order = ok_cmp && n_sinc == OUT_N &&
                              c_hold.snr_db > 10.0 && c_near.snr_db > 15.0 &&
                              c_lin.snr_db > 30.0 && c_gau.snr_db > 25.0 &&
                              c_sinc.snr_db > 50.0 && c_sinc.snr_db > c_lin.snr_db;

        CHECK_TRUE(SUITE, "auddsp: stereo upsampling 44.1 to 48 kHz meets SNR floors across all five modes",
                   CHECK_NONE, ok_order,
                   "hold=%.1f near=%.1f lin=%.1f gau=%.1f sinc=%.1f dB",
                   c_hold.snr_db, c_near.snr_db, c_lin.snr_db, c_gau.snr_db, c_sinc.snr_db);

        // Downsampling 44100 -> 32000 Hz with SINC preserves sub-Nyquist tones with > 48 dB SNR.
        enum { OUT_32 = 1600 };
        static int16_t ref_32[OUT_32 * 2];
        static int16_t out_32[OUT_32 * 2];
        GenAnalyticMultiTone(ref_32, OUT_32, 32000u);
        const uint32_t n32 = AudDspResampleStereo(in_buf, IN_N, 44100u, out_32, OUT_32, 32000u,
                                                  AUD_INTERP_SINC);
        AudCompareResult c32;
        const bool ok_32 = n32 == OUT_32 &&
                           AudDspCompareStereo(ref_32, OUT_32, out_32, n32, 4, 64u, &c32) &&
                           c32.snr_db > 48.0;
        CHECK_TRUE(SUITE, "auddsp: sinc downsampling 44.1 to 32 kHz keeps sub-Nyquist tones above 48 dB",
                   CHECK_NONE, ok_32, "n32=%u snr=%.2f dB", (unsigned)n32, c32.snr_db);
    }

    // 2. Lag-compensated SNR comparator finds exact lag and rejects corrupted signals.
    {
        enum { N = 512 };
        static int16_t sig[N * 2];
        static int16_t shifted[N * 2];
        GenStereoTone(sig, 0u, N, 48000u, 1000.0, 1500.0, 16000.0);
        memset(shifted, 0, sizeof(shifted));
        // Shift signal forward by 3 frames.
        memcpy(shifted + 6, sig, (size_t)(N - 3) * 2u * sizeof(int16_t));
        AudCompareResult r_shift, r_inv;
        const bool ok_shift = AudDspCompareStereo(sig, N, shifted, N, 6, 32u, &r_shift) &&
                              r_shift.best_lag == 3 && r_shift.max_diff == 0 &&
                              r_shift.snr_db >= 119.0;
        // Phase-inverted signal must yield poor SNR (<= 0 dB).
        for (uint32_t i = 0u; i < N * 2u; ++i) {
            shifted[i] = (int16_t)(-sig[i]);
        }
        const bool ok_inv = AudDspCompareStereo(sig, N, shifted, N, 0, 32u, &r_inv) &&
                            r_inv.snr_db < 0.0;
        CHECK_TRUE(SUITE, "auddsp: lag-compensated SNR judge recovers exact delay and refuses phase inversion",
                   CHECK_NONE, ok_shift && ok_inv,
                   "lag=%d diff=%d snr=%.1f inv_snr=%.1f",
                   (int)r_shift.best_lag, (int)r_shift.max_diff, r_shift.snr_db, r_inv.snr_db);
    }

    // 3. Saturating stereo mixer with Q15 per-channel gains and channel isolation.
    {
        int16_t dst[8] = { 30000, -30000, 1000, -1000, 0, 0, 20000, -20000 };
        const int16_t src[8] = { 10000, -10000, 2000, 4000, 8000, 8000, 30000, -30000 };
        // Left at unity (32768), right at half (16384).
        AudDspMixStereo(dst, src, 4u, 32768, 16384);
        const bool ok_mix =
            dst[0] == 32767 && dst[1] == -32768 && // saturating clamp both ends
            dst[2] == 3000 && dst[3] == 1000 &&    // 1000+2000, -1000+2000
            dst[4] == 8000 && dst[5] == 4000 &&    // independent L/R gain
            dst[6] == 32767 && dst[7] == -32768;
        CHECK_TRUE(SUITE, "auddsp: saturating stereo mixer applies Q15 gains and clamps both ends",
                   CHECK_NONE, ok_mix, "got (%d,%d) (%d,%d)", dst[0], dst[1], dst[2], dst[3]);
    }

    // 4. All four audio wire formats (s16le, s32le, f32le, u8) pack & unpack accurately.
    {
        static const int16_t TEST_LR[8] = { -32768, -16384, -1, 0, 1, 12345, 32767, -23456 };
        uint8_t wire[64];
        int16_t back[8];
        bool ok_s16 = false, ok_s32 = false, ok_f32 = false, ok_u8 = false;

        uint32_t nb = AudDspWirePack(AUD_WIRE_S16LE, TEST_LR, 4u, wire, sizeof(wire));
        ok_s16 = (nb == 16u && AudDspWireUnpack(AUD_WIRE_S16LE, wire, nb, back, 4u) == 4u &&
                  memcmp(TEST_LR, back, sizeof(TEST_LR)) == 0);

        nb = AudDspWirePack(AUD_WIRE_S32LE, TEST_LR, 4u, wire, sizeof(wire));
        ok_s32 = (nb == 32u && AudDspWireUnpack(AUD_WIRE_S32LE, wire, nb, back, 4u) == 4u &&
                  memcmp(TEST_LR, back, sizeof(TEST_LR)) == 0);

        nb = AudDspWirePack(AUD_WIRE_F32LE, TEST_LR, 4u, wire, sizeof(wire));
        ok_f32 = (nb == 32u && AudDspWireUnpack(AUD_WIRE_F32LE, wire, nb, back, 4u) == 4u &&
                  memcmp(TEST_LR, back, sizeof(TEST_LR)) == 0);

        nb = AudDspWirePack(AUD_WIRE_U8, TEST_LR, 4u, wire, sizeof(wire));
        ok_u8 = (nb == 8u && AudDspWireUnpack(AUD_WIRE_U8, wire, nb, back, 4u) == 4u);
        for (uint32_t i = 0u; ok_u8 && i < 8u; ++i) {
            const int32_t d = (int32_t)TEST_LR[i] - (int32_t)back[i];
            if (d > 256 || d < -256) {
                ok_u8 = false;
            }
        }
        CHECK_TRUE(SUITE, "auddsp: wire formats s16le, s32le, f32le and u8 round-trip within precision",
                   CHECK_NONE, ok_s16 && ok_s32 && ok_f32 && ok_u8,
                   "s16=%d s32=%d f32=%d u8=%d",
                   (int)ok_s16, (int)ok_s32, (int)ok_f32, (int)ok_u8);
    }

    // 5. WSOLA time-stretcher: bit-identical 1.0x passthrough, 0.5x stretch continuity, stall fade.
    {
        static AudStretch st;
        static int16_t in_blk[512 * 2];
        static int16_t out_blk[512 * 2];
        AudStretchInit(&st, 48000u, 2048u);

        // 1.0x passthrough must be bit-identical with zero splices.
        GenStereoTone(in_blk, 0u, 512u, 48000u, 440.0, 880.0, 16000.0);
        const uint32_t pushed = AudStretchPush(&st, in_blk, 512u);
        const uint32_t pulled = AudStretchPull(&st, out_blk, 512u);
        const bool ok_unity = pushed == 512u && pulled == 512u &&
                              memcmp(in_blk, out_blk, sizeof(in_blk)) == 0 &&
                              st.splices == 0u && st.passthrough_frames == 512u;

        // 0.5x slowdown: push 256 frames, pull 512 frames -> must splice and stay non-silent.
        GenStereoTone(in_blk, 512u, 256u, 48000u, 440.0, 880.0, 16000.0);
        (void)AudStretchPush(&st, in_blk, 256u);
        (void)AudStretchPull(&st, out_blk, 512u);
        double energy = 0.0;
        for (uint32_t i = 0u; i < 512u * 2u; ++i) {
            energy += (double)out_blk[i] * (double)out_blk[i];
        }
        const double rms = sqrt(energy / (512.0 * 2.0));
        const bool ok_slow = st.splices > 0u && rms > 5000.0;

        // Long stall (> 250 ms + 125 ms fade): gain reaches 0 (silence).
        for (uint32_t step = 0u; step < 50u; ++step) {
            (void)AudStretchPull(&st, out_blk, 512u);
        }
        const bool ok_stall = st.gain_q15 == 0;

        CHECK_TRUE(SUITE, "auddsp: WSOLA stretcher passes 1.0x bit-identical, stretches 0.5x and fades stalls",
                   CHECK_NONE, ok_unity && ok_slow && ok_stall,
                   "unity=%d slow=%d (splices=%u rms=%.0f) stall=%d (gain=%d)",
                   (int)ok_unity, (int)ok_slow, (unsigned)st.splices, rms,
                   (int)ok_stall, (int)st.gain_q15);
    }

    // 6. IMA ADPCM stateful codec round-trip SNR & step-index/predictor clamping.
    {
        enum { N = 1024 };
        static int16_t src[N];
        static int16_t dec[N];
        AudImaState enc_st, dec_st;
        AudImaInit(&enc_st);
        AudImaInit(&dec_st);
        double sig = 0.0, err = 0.0;
        for (uint32_t i = 0u; i < N; ++i) {
            const double t = (double)i / 48000.0;
            const double v = 18000.0 * sin(2.0 * TEST_PI * 750.0 * t);
            src[i] = (int16_t)(v >= 0.0 ? v + 0.5 : v - 0.5);
            const uint8_t nib = AudImaEncodeSample(&enc_st, src[i]);
            dec[i] = AudImaDecodeNibble(&dec_st, nib);
            if (i >= 32u) {
                const double d = (double)src[i] - (double)dec[i];
                sig += (double)src[i] * (double)src[i];
                err += d * d;
            }
        }
        const double snr_db = (err > 0.0) ? (10.0 * log10(sig / err)) : 120.0;
        const bool ok_sync = enc_st.predictor == dec_st.predictor &&
                             enc_st.step_index == dec_st.step_index &&
                             enc_st.step_index >= 0 && enc_st.step_index <= 88;
        CHECK_TRUE(SUITE, "auddsp: IMA ADPCM encoder and decoder stay in lockstep above 35 dB SNR",
                   CHECK_NONE, ok_sync && snr_db > 35.0,
                   "sync=%d snr=%.2f dB", (int)ok_sync, snr_db);
    }

    // 7. Playback-ring wait/stall/timeout accounting & underrun invariant (taken <= committed).
    {
        AudRingClock clk;
        AudFakeEndpoint ep;
        uint32_t steps = 0u;

        // (a) Already-stalled endpoint returns committed immediately with zero phantom drops.
        AudRingClockInit(&clk, 48000u, 480u, 1920u);
        clk.written = 1920u;
        clk.stalled = true;
        ep.padding_frames = 1920u;
        ep.drain_per_step = 0u;
        const uint64_t g_stalled = AudRingClockWait(&clk, &ep, 2400u, 20u, &steps);
        const bool ok_stalled = g_stalled == 1920u && clk.dropped == 0u && clk.played == 1920u;

        // (b) timeout == 0 never marks stalled.
        AudRingClockInit(&clk, 48000u, 480u, 1920u);
        clk.written = 1920u;
        ep.padding_frames = 1920u;
        ep.drain_per_step = 0u;
        const uint64_t g_zero = AudRingClockWait(&clk, &ep, 480u, 0u, &steps);
        const bool ok_zero = g_zero == 0u && !clk.stalled && clk.dropped == 0u;

        // (c) Incremental drain progress resets timeout budget (12 steps > 4-step timeout).
        AudRingClockInit(&clk, 48000u, 480u, 1920u);
        clk.written = 1920u;
        ep.padding_frames = 1920u;
        ep.drain_per_step = 40u;
        const uint64_t g_prog = AudRingClockWait(&clk, &ep, 480u, 4u, &steps);
        const bool ok_prog = !clk.stalled && g_prog >= 480u && steps >= 12u && clk.dropped == 0u;

        // (d) Zero drain past timeout marks stalled and repeats without adding phantom drops.
        AudRingClockInit(&clk, 48000u, 480u, 1920u);
        clk.written = 1920u;
        ep.padding_frames = 1920u;
        ep.drain_per_step = 0u;
        const uint64_t g_to = AudRingClockWait(&clk, &ep, 480u, 5u, &steps);
        const uint64_t g_rep = AudRingClockWait(&clk, &ep, 9600u, 20u, &steps);
        const bool ok_to = clk.stalled && g_to == 1920u && g_rep == 1920u && clk.dropped == 0u;

        CHECK_TRUE(SUITE, "auddsp: playback ring wait resets timeout on progress and stalls without phantom drops",
                   CHECK_NONE, ok_stalled && ok_zero && ok_prog && ok_to,
                   "stalled=%d zero=%d prog=%d to=%d",
                   (int)ok_stalled, (int)ok_zero, (int)ok_prog, (int)ok_to);
    }

    // 8. Deterministic FNV-1a hash check on resampled output (reproducibility across builds).
    {
        enum { N = 256 };
        static int16_t a[N * 2];
        static int16_t b[N * 2];
        GenStereoTone(a, 0u, N, 48000u, 1000.0, 2000.0, 10000.0);
        GenStereoTone(b, 0u, N, 48000u, 1000.0, 2000.0, 10000.0);
        const uint32_t h1 = AudDspFnv1aS16(a, N * 2u);
        const uint32_t h2 = AudDspFnv1aS16(b, N * 2u);
        b[10] = (int16_t)(b[10] + 1);
        const uint32_t h3 = AudDspFnv1aS16(b, N * 2u);
        CHECK_TRUE(SUITE, "auddsp: s16 FNV-1a hash is deterministic and sensitive to single-LSB change",
                   CHECK_NONE, h1 == h2 && h1 != h3 && h1 != 0u,
                   "h1=%08x h2=%08x h3=%08x", (unsigned)h1, (unsigned)h2, (unsigned)h3);
    }
}
