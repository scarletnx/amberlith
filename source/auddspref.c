// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "auddspref.h"

#include <math.h>
#include <string.h>

static const double AUD_PI = 3.14159265358979323846;

static int16_t ClampS16(int32_t x) {
    if (x > 32767) {
        return 32767;
    }
    if (x < -32768) {
        return -32768;
    }
    return (int16_t)x;
}

static int16_t RoundToS16(double v) {
    const double r = (v >= 0.0) ? floor(v + 0.5) : ceil(v - 0.5);
    if (r > 32767.0) {
        return 32767;
    }
    if (r < -32768.0) {
        return -32768;
    }
    return (int16_t)r;
}

static int16_t FetchSample(const int16_t *in, uint32_t in_frames, int32_t idx, uint32_t ch) {
    if (idx < 0 || (uint32_t)idx >= in_frames) {
        return 0;
    }
    return in[(uint32_t)idx * 2u + ch];
}

// ---------------------------------------------------------------------------
// Stereo resampler (HOLD / NEAREST / LINEAR / GAUSS / 8-tap windowed SINC)
// ---------------------------------------------------------------------------

uint32_t AudDspResampleStereo(const int16_t *in, uint32_t in_frames, uint32_t in_rate,
                              int16_t *out, uint32_t out_cap_frames, uint32_t out_rate,
                              AudInterpMode mode) {
    if (in_frames == 0u || in_rate == 0u || out_rate == 0u || out_cap_frames == 0u) {
        return 0u;
    }
    uint32_t out_frames = (uint32_t)(((uint64_t)in_frames * (uint64_t)out_rate) / in_rate);
    if (out_frames > out_cap_frames) {
        out_frames = out_cap_frames;
    }
    const double ratio = (double)in_rate / (double)out_rate;
    const double cutoff = (out_rate < in_rate) ? ((double)out_rate / (double)in_rate) : 1.0;

    for (uint32_t k = 0u; k < out_frames; ++k) {
        const double pos = (double)k * ratio;
        const int32_t base = (int32_t)floor(pos);
        const double frac = pos - (double)base;

        for (uint32_t ch = 0u; ch < 2u; ++ch) {
            double val = 0.0;
            if (mode == AUD_INTERP_HOLD) {
                val = (double)FetchSample(in, in_frames, base, ch);
            } else if (mode == AUD_INTERP_NEAREST) {
                const int32_t idx = (frac >= 0.5) ? (base + 1) : base;
                val = (double)FetchSample(in, in_frames, idx, ch);
            } else if (mode == AUD_INTERP_LINEAR) {
                const double s0 = (double)FetchSample(in, in_frames, base, ch);
                const double s1 = (double)FetchSample(in, in_frames, base + 1, ch);
                val = s0 + (s1 - s0) * frac;
            } else if (mode == AUD_INTERP_GAUSS) {
                // 4-tap cubic B-spline / Gaussian-like kernel (sum of weights = 1.0).
                const double f = frac;
                const double f2 = f * f;
                const double f3 = f2 * f;
                const double w0 = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0;
                const double w1 = (3.0 * f3 - 6.0 * f2 + 4.0) / 6.0;
                const double w2 = (-3.0 * f3 + 3.0 * f2 + 3.0 * f + 1.0) / 6.0;
                const double w3 = f3 / 6.0;
                val = w0 * (double)FetchSample(in, in_frames, base - 1, ch) +
                      w1 * (double)FetchSample(in, in_frames, base, ch) +
                      w2 * (double)FetchSample(in, in_frames, base + 1, ch) +
                      w3 * (double)FetchSample(in, in_frames, base + 2, ch);
            } else {
                // 16-tap Hann-windowed sinc resampler.
                double sum = 0.0;
                double wsum = 0.0;
                for (int32_t t = -7; t <= 8; ++t) {
                    const double x = (double)t - frac;
                    double sinc = 1.0;
                    if (fabs(x) > 1e-9) {
                        const double arg = AUD_PI * x * cutoff;
                        sinc = sin(arg) / arg;
                    }
                    const double win = 0.5 * (1.0 + cos(AUD_PI * x / 8.0));
                    const double w = sinc * win * cutoff;
                    sum += w * (double)FetchSample(in, in_frames, base + t, ch);
                    wsum += w;
                }
                val = (wsum > 1e-9) ? (sum / wsum) : 0.0;
            }
            out[k * 2u + ch] = RoundToS16(val);
        }
    }
    return out_frames;
}

uint32_t AudDspFnv1aS16(const int16_t *samples, uint32_t sample_count) {
    uint32_t h = 2166136261u;
    for (uint32_t i = 0u; i < sample_count; ++i) {
        const uint16_t u = (uint16_t)samples[i];
        h = (h ^ (uint32_t)(u & 0xFFu)) * 16777619u;
        h = (h ^ (uint32_t)((u >> 8) & 0xFFu)) * 16777619u;
    }
    return h;
}

bool AudDspCompareStereo(const int16_t *ref, uint32_t ref_frames,
                         const int16_t *got, uint32_t got_frames,
                         int32_t lag_max, uint32_t edge_trim,
                         AudCompareResult *out) {
    double best_err = -1.0;
    int32_t best_lag = 0;
    for (int32_t lag = -lag_max; lag <= lag_max; ++lag) {
        int32_t from = (int32_t)edge_trim;
        if (from + lag < 0) {
            from = -lag;
        }
        int32_t to_ref = (int32_t)ref_frames - (int32_t)edge_trim;
        int32_t to_got = (int32_t)got_frames - lag - (int32_t)edge_trim;
        int32_t to = (to_ref < to_got) ? to_ref : to_got;
        if (to <= from) {
            continue;
        }
        double err = 0.0;
        for (int32_t i = from; i < to; ++i) {
            for (int32_t ch = 0; ch < 2; ++ch) {
                const double d = (double)ref[i * 2 + ch] - (double)got[(i + lag) * 2 + ch];
                err += d * d;
            }
        }
        if (best_err < 0.0 || err < best_err) {
            best_err = err;
            best_lag = lag;
        }
    }
    if (best_err < 0.0) {
        return false;
    }
    int32_t from = (int32_t)edge_trim;
    if (from + best_lag < 0) {
        from = -best_lag;
    }
    int32_t to_ref = (int32_t)ref_frames - (int32_t)edge_trim;
    int32_t to_got = (int32_t)got_frames - best_lag - (int32_t)edge_trim;
    int32_t to = (to_ref < to_got) ? to_ref : to_got;

    double sig = 0.0;
    double err = 0.0;
    int32_t worst = 0;
    uint32_t count = 0u;
    for (int32_t i = from; i < to; ++i) {
        for (int32_t ch = 0; ch < 2; ++ch) {
            const int32_t r = ref[i * 2 + ch];
            const int32_t g = got[(i + best_lag) * 2 + ch];
            const int32_t d = (r > g) ? (r - g) : (g - r);
            if (d > worst) {
                worst = d;
            }
            sig += (double)r * (double)r;
            err += (double)d * (double)d;
            ++count;
        }
    }
    out->best_lag = best_lag;
    out->max_diff = worst;
    out->compared = count;
    if (err <= 0.0) {
        out->snr_db = 120.0;
    } else if (sig <= 0.0) {
        out->snr_db = 0.0;
    } else {
        out->snr_db = 10.0 * log10(sig / err);
    }
    return true;
}

void AudDspMixStereo(int16_t *dst, const int16_t *src, uint32_t frames,
                     int32_t gain_l_q15, int32_t gain_r_q15) {
    for (uint32_t i = 0u; i < frames; ++i) {
        const int32_t sl = (int32_t)(((int64_t)src[i * 2u] * (int64_t)gain_l_q15) >> 15);
        const int32_t sr = (int32_t)(((int64_t)src[i * 2u + 1u] * (int64_t)gain_r_q15) >> 15);
        dst[i * 2u] = ClampS16((int32_t)dst[i * 2u] + sl);
        dst[i * 2u + 1u] = ClampS16((int32_t)dst[i * 2u + 1u] + sr);
    }
}

// ---------------------------------------------------------------------------
// Wire format packer / unpacker
// ---------------------------------------------------------------------------

uint32_t AudDspWirePack(AudWireFormat fmt, const int16_t *src_lr, uint32_t frames,
                        uint8_t *dst, uint32_t dst_cap) {
    const uint32_t samples = frames * 2u;
    const uint32_t bps = (fmt == AUD_WIRE_U8) ? 1u : (fmt == AUD_WIRE_S16LE) ? 2u : 4u;
    const uint32_t need = samples * bps;
    if (need > dst_cap) {
        return 0u;
    }
    for (uint32_t i = 0u; i < samples; ++i) {
        const int16_t s = src_lr[i];
        if (fmt == AUD_WIRE_S16LE) {
            const uint16_t u = (uint16_t)s;
            dst[i * 2u + 0u] = (uint8_t)(u & 0xFFu);
            dst[i * 2u + 1u] = (uint8_t)(u >> 8);
        } else if (fmt == AUD_WIRE_S32LE) {
            const uint32_t u = (uint32_t)((int32_t)s * 65536);
            dst[i * 4u + 0u] = (uint8_t)(u & 0xFFu);
            dst[i * 4u + 1u] = (uint8_t)((u >> 8) & 0xFFu);
            dst[i * 4u + 2u] = (uint8_t)((u >> 16) & 0xFFu);
            dst[i * 4u + 3u] = (uint8_t)((u >> 24) & 0xFFu);
        } else if (fmt == AUD_WIRE_F32LE) {
            const float f = (float)s / 32768.0f;
            uint32_t u = 0u;
            memcpy(&u, &f, sizeof(u));
            dst[i * 4u + 0u] = (uint8_t)(u & 0xFFu);
            dst[i * 4u + 1u] = (uint8_t)((u >> 8) & 0xFFu);
            dst[i * 4u + 2u] = (uint8_t)((u >> 16) & 0xFFu);
            dst[i * 4u + 3u] = (uint8_t)((u >> 24) & 0xFFu);
        } else {
            const int32_t v = ((int32_t)s + 32768) >> 8;
            dst[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        }
    }
    return need;
}

uint32_t AudDspWireUnpack(AudWireFormat fmt, const uint8_t *src, uint32_t src_bytes,
                          int16_t *dst_lr, uint32_t dst_cap_frames) {
    const uint32_t bps = (fmt == AUD_WIRE_U8) ? 1u : (fmt == AUD_WIRE_S16LE) ? 2u : 4u;
    const uint32_t total_frames = src_bytes / (bps * 2u);
    const uint32_t frames = (total_frames < dst_cap_frames) ? total_frames : dst_cap_frames;
    const uint32_t samples = frames * 2u;
    for (uint32_t i = 0u; i < samples; ++i) {
        if (fmt == AUD_WIRE_S16LE) {
            const uint16_t u = (uint16_t)((uint32_t)src[i * 2u] |
                                          ((uint32_t)src[i * 2u + 1u] << 8));
            dst_lr[i] = (int16_t)u;
        } else if (fmt == AUD_WIRE_S32LE) {
            const uint32_t u = (uint32_t)src[i * 4u] |
                               ((uint32_t)src[i * 4u + 1u] << 8) |
                               ((uint32_t)src[i * 4u + 2u] << 16) |
                               ((uint32_t)src[i * 4u + 3u] << 24);
            dst_lr[i] = (int16_t)((int32_t)u >> 16);
        } else if (fmt == AUD_WIRE_F32LE) {
            const uint32_t u = (uint32_t)src[i * 4u] |
                               ((uint32_t)src[i * 4u + 1u] << 8) |
                               ((uint32_t)src[i * 4u + 2u] << 16) |
                               ((uint32_t)src[i * 4u + 3u] << 24);
            float f = 0.0f;
            memcpy(&f, &u, sizeof(f));
            dst_lr[i] = RoundToS16((double)f * 32768.0);
        } else {
            dst_lr[i] = (int16_t)(((int32_t)src[i] - 128) << 8);
        }
    }
    return frames;
}

// ---------------------------------------------------------------------------
// Portable WSOLA time-stretcher with Hann crossfade & stall fade
// ---------------------------------------------------------------------------

void AudStretchInit(AudStretch *s, uint32_t rate, uint32_t max_buf) {
    memset(s, 0, sizeof(*s));
    s->rate = (rate >= 8000u) ? rate : 48000u;
    s->max_buf = (max_buf > 0u && max_buf <= AUD_STRETCH_RING_FRAMES / 2u)
                     ? max_buf
                     : (AUD_STRETCH_RING_FRAMES / 2u);
    s->stall_start = s->rate / 4u; // 250 ms
    s->stall_fade = s->rate / 8u;  // 125 ms
    s->gain_q15 = 32768;
}

uint32_t AudStretchPush(AudStretch *s, const int16_t *lr, uint32_t frames) {
    const uint64_t queued = (s->write_pos > s->read_pos) ? (s->write_pos - s->read_pos) : 0u;
    uint32_t room = (queued < s->max_buf) ? (uint32_t)(s->max_buf - queued) : 0u;
    uint32_t take = (frames < room) ? frames : room;
    s->dropped += (uint64_t)(frames - take);
    for (uint32_t i = 0u; i < take; ++i) {
        const uint32_t idx = (uint32_t)(s->write_pos & AUD_STRETCH_RING_MASK);
        s->ring[idx * 2u] = lr[i * 2u];
        s->ring[idx * 2u + 1u] = lr[i * 2u + 1u];
        s->write_pos++;
    }
    return take;
}

static uint32_t FindBestLag(const AudStretch *s, uint64_t cur_pos) {
    const uint32_t ov = 64u;
    const uint32_t min_lag = 64u;
    const uint32_t max_lag = 512u;
    uint32_t best_lag = min_lag;
    uint64_t best_ssd = UINT64_MAX;
    if (cur_pos < max_lag + ov) {
        return min_lag;
    }
    for (uint32_t lag = min_lag; lag <= max_lag; lag += 2u) {
        uint64_t ssd = 0u;
        for (uint32_t k = 0u; k < ov; k += 2u) {
            const uint32_t a = (uint32_t)((cur_pos - ov + k) & AUD_STRETCH_RING_MASK);
            const uint32_t b = (uint32_t)((cur_pos - lag - ov + k) & AUD_STRETCH_RING_MASK);
            const int32_t dl = (int32_t)s->ring[a * 2u] - (int32_t)s->ring[b * 2u];
            const int32_t dr = (int32_t)s->ring[a * 2u + 1u] - (int32_t)s->ring[b * 2u + 1u];
            ssd += (uint64_t)(dl * dl) + (uint64_t)(dr * dr);
        }
        if (ssd < best_ssd) {
            best_ssd = ssd;
            best_lag = lag;
        }
    }
    return best_lag;
}

uint32_t AudStretchPull(AudStretch *s, int16_t *lr, uint32_t frames) {
    if (s->write_pos != s->seen_write) {
        s->seen_write = s->write_pos;
        s->stall_frames = 0u;
    } else {
        s->stall_frames += frames;
    }
    // Exact bit-identical passthrough when sufficient buffered audio exists and not fading.
    if (!s->stretching && s->gain_q15 == 32768 && s->write_pos >= s->read_pos + frames) {
        for (uint32_t i = 0u; i < frames; ++i) {
            const uint32_t idx = (uint32_t)(s->read_pos & AUD_STRETCH_RING_MASK);
            lr[i * 2u] = s->ring[idx * 2u];
            lr[i * 2u + 1u] = s->ring[idx * 2u + 1u];
            s->read_pos++;
        }
        s->passthrough_frames += frames;
        return frames;
    }
    s->stretching = true;
    for (uint32_t i = 0u; i < frames; ++i) {
        if (s->read_pos >= s->write_pos) {
            if (s->write_pos >= 128u) {
                const uint32_t lag = FindBestLag(s, s->write_pos);
                s->read_pos = s->write_pos - lag;
                s->splices++;
            } else {
                lr[i * 2u] = 0;
                lr[i * 2u + 1u] = 0;
                continue;
            }
        }
        // Stall fade-out / resume fade-in envelope in Q15.
        if (s->stall_frames > s->stall_start) {
            const int32_t step = (int32_t)(32768u / (s->stall_fade > 0u ? s->stall_fade : 1u));
            s->gain_q15 -= (step > 0) ? step : 1;
            if (s->gain_q15 < 0) {
                s->gain_q15 = 0;
            }
        } else if (s->gain_q15 < 32768) {
            const int32_t step = 128;
            s->gain_q15 += step;
            if (s->gain_q15 > 32768) {
                s->gain_q15 = 32768;
            }
        }
        const uint32_t idx = (uint32_t)(s->read_pos & AUD_STRETCH_RING_MASK);
        const int32_t l = (int32_t)(((int64_t)s->ring[idx * 2u] * (int64_t)s->gain_q15) >> 15);
        const int32_t r = (int32_t)(((int64_t)s->ring[idx * 2u + 1u] * (int64_t)s->gain_q15) >> 15);
        lr[i * 2u] = ClampS16(l);
        lr[i * 2u + 1u] = ClampS16(r);
        s->read_pos++;
    }
    if (s->gain_q15 == 32768 && s->write_pos >= s->read_pos + frames * 2u) {
        s->stretching = false;
    }
    return frames;
}

// ---------------------------------------------------------------------------
// Standard IMA ADPCM stateful codec
// ---------------------------------------------------------------------------

static const int8_t IMA_INDEX_TABLE[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const int16_t IMA_STEP_TABLE[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
    3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
    13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

void AudImaInit(AudImaState *st) {
    st->predictor = 0;
    st->step_index = 0;
}

int16_t AudImaDecodeNibble(AudImaState *st, uint8_t nibble) {
    const uint8_t code = nibble & 0x0Fu;
    const int32_t step = IMA_STEP_TABLE[st->step_index];
    int32_t diff = step >> 3;
    if ((code & 1u) != 0u) {
        diff += step >> 2;
    }
    if ((code & 2u) != 0u) {
        diff += step >> 1;
    }
    if ((code & 4u) != 0u) {
        diff += step;
    }
    if ((code & 8u) != 0u) {
        st->predictor -= diff;
    } else {
        st->predictor += diff;
    }
    if (st->predictor > 32767) {
        st->predictor = 32767;
    } else if (st->predictor < -32768) {
        st->predictor = -32768;
    }
    st->step_index += IMA_INDEX_TABLE[code];
    if (st->step_index < 0) {
        st->step_index = 0;
    } else if (st->step_index > 88) {
        st->step_index = 88;
    }
    return (int16_t)st->predictor;
}

uint8_t AudImaEncodeSample(AudImaState *st, int16_t sample) {
    int32_t diff = (int32_t)sample - st->predictor;
    uint8_t code = 0u;
    if (diff < 0) {
        code = 8u;
        diff = -diff;
    }
    const int32_t step = IMA_STEP_TABLE[st->step_index];
    if (diff >= step) {
        code |= 4u;
        diff -= step;
    }
    if (diff >= (step >> 1)) {
        code |= 2u;
        diff -= (step >> 1);
    }
    if (diff >= (step >> 2)) {
        code |= 1u;
    }
    (void)AudImaDecodeNibble(st, code);
    return code;
}

// ---------------------------------------------------------------------------
// Portable playback-ring latency, underrun, and stall/timeout state machine
// ---------------------------------------------------------------------------

void AudRingClockInit(AudRingClock *c, uint32_t rate, uint32_t period_frames,
                      uint32_t buf_frames) {
    memset(c, 0, sizeof(*c));
    c->rate = rate;
    c->period_frames = period_frames;
    c->buf_frames = buf_frames;
}

uint64_t AudRingClockWait(AudRingClock *c, AudFakeEndpoint *ep, uint64_t target_played,
                          uint32_t timeout_steps, uint32_t *steps_taken) {
    const uint64_t committed = c->written + c->dropped;
    if (steps_taken != NULL) {
        *steps_taken = 0u;
    }
    if (c->stalled) {
        c->played = committed;
        return committed;
    }
    uint32_t idle_steps = 0u;
    uint32_t total_steps = 0u;
    for (;;) {
        const uint64_t queued = (uint64_t)ep->padding_frames;
        const uint64_t now_played = (committed > queued) ? (committed - queued) : 0u;
        const bool progressed = now_played > c->played;
        if (progressed) {
            c->played = now_played;
            idle_steps = 0u;
        }
        if (ep->padding_frames == 0u && c->written > 0u) {
            c->underruns++;
        }
        if (c->played >= target_played) {
            if (steps_taken != NULL) {
                *steps_taken = total_steps;
            }
            return c->played;
        }
        if (timeout_steps == 0u) {
            if (steps_taken != NULL) {
                *steps_taken = total_steps;
            }
            return c->played;
        }
        if (ep->drain_per_step > 0u) {
            ep->padding_frames = (ep->padding_frames > ep->drain_per_step)
                                     ? (ep->padding_frames - ep->drain_per_step)
                                     : 0u;
        }
        ++total_steps;
        if (!progressed) {
            ++idle_steps;
            if (idle_steps >= timeout_steps) {
                c->stalled = true;
                c->played = committed;
                if (steps_taken != NULL) {
                    *steps_taken = total_steps;
                }
                return committed;
            }
        }
    }
}
