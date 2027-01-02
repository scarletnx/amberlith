// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AMBERLITH_AUDDSPREF_H
#define AMBERLITH_AUDDSPREF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Portable audio DSP, resampling, WSOLA time-stretching, wire-format packing, IMA ADPCM,
// and playback-ring stall/latency accounting judges. Self-contained C11 with no audio host
// SDK or external codec dependencies.

typedef enum {
    AUD_INTERP_HOLD = 0,
    AUD_INTERP_NEAREST = 1,
    AUD_INTERP_LINEAR = 2,
    AUD_INTERP_GAUSS = 3,
    AUD_INTERP_SINC = 4,
} AudInterpMode;

typedef struct {
    int32_t best_lag;
    double snr_db;
    int32_t max_diff;
    uint32_t compared;
} AudCompareResult;

// Resample interleaved stereo s16 PCM from in_rate to out_rate using mode.
// Returns number of output stereo frames written (capped at out_cap_frames).
uint32_t AudDspResampleStereo(const int16_t *in, uint32_t in_frames, uint32_t in_rate,
                              int16_t *out, uint32_t out_cap_frames, uint32_t out_rate,
                              AudInterpMode mode);

// FNV-1a 32-bit hash over little-endian s16 samples.
uint32_t AudDspFnv1aS16(const int16_t *samples, uint32_t sample_count);

// Lag-compensated SNR judge: shifts got by -lag_max..+lag_max frames, trims edge_trim frames
// from each end, and computes SNR in dB and max sample difference.
bool AudDspCompareStereo(const int16_t *ref, uint32_t ref_frames,
                         const int16_t *got, uint32_t got_frames,
                         int32_t lag_max, uint32_t edge_trim,
                         AudCompareResult *out);

// Saturating stereo s16 mixer with per-channel Q15 gains (32768 = unity).
void AudDspMixStereo(int16_t *dst, const int16_t *src, uint32_t frames,
                     int32_t gain_l_q15, int32_t gain_r_q15);

// Wire-format packing/unpacking (stereo s16 <-> s16le, s32le, f32le, u8).
typedef enum {
    AUD_WIRE_S16LE = 0,
    AUD_WIRE_S32LE = 1,
    AUD_WIRE_F32LE = 2,
    AUD_WIRE_U8 = 3,
} AudWireFormat;

uint32_t AudDspWirePack(AudWireFormat fmt, const int16_t *src_lr, uint32_t frames,
                        uint8_t *dst, uint32_t dst_cap);
uint32_t AudDspWireUnpack(AudWireFormat fmt, const uint8_t *src, uint32_t src_bytes,
                          int16_t *dst_lr, uint32_t dst_cap_frames);

// Portable WSOLA time-stretcher over a ring buffer with Hann crossfade & stall fade.
#define AUD_STRETCH_RING_FRAMES 4096u
#define AUD_STRETCH_RING_MASK   (AUD_STRETCH_RING_FRAMES - 1u)

typedef struct {
    int16_t ring[AUD_STRETCH_RING_FRAMES * 2u];
    uint64_t write_pos;
    uint64_t read_pos;
    uint64_t seen_write;
    uint32_t rate;
    uint32_t max_buf;
    uint32_t stall_start;
    uint32_t stall_fade;
    uint32_t stall_frames;
    int32_t gain_q15;
    uint64_t dropped;
    uint64_t splices;
    uint64_t passthrough_frames;
    bool stretching;
} AudStretch;

void AudStretchInit(AudStretch *s, uint32_t rate, uint32_t max_buf);
uint32_t AudStretchPush(AudStretch *s, const int16_t *lr, uint32_t frames);
uint32_t AudStretchPull(AudStretch *s, int16_t *lr, uint32_t frames);

// Standard IMA ADPCM stateful codec (4-bit nibble -> s16).
typedef struct {
    int32_t predictor;
    int32_t step_index;
} AudImaState;

void AudImaInit(AudImaState *st);
uint8_t AudImaEncodeSample(AudImaState *st, int16_t sample);
int16_t AudImaDecodeNibble(AudImaState *st, uint8_t nibble);

// Portable playback-ring latency, underrun, and stall/timeout state machine.
typedef struct {
    uint32_t rate;
    uint32_t period_frames;
    uint32_t buf_frames;
    uint64_t written;
    uint64_t played;
    uint64_t dropped;
    uint32_t underruns;
    bool stalled;
} AudRingClock;

typedef struct {
    uint32_t padding_frames;
    uint32_t drain_per_step;
} AudFakeEndpoint;

void AudRingClockInit(AudRingClock *c, uint32_t rate, uint32_t period_frames,
                      uint32_t buf_frames);
uint64_t AudRingClockWait(AudRingClock *c, AudFakeEndpoint *ep, uint64_t target_played,
                          uint32_t timeout_steps, uint32_t *steps_taken);

#endif // AMBERLITH_AUDDSPREF_H
