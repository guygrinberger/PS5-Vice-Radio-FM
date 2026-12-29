// Real-time 48 kHz stereo biquad EQ, soft limiter, and fade-in processor (see dsp.h).
#include <math.h>
#include <string.h>
#include <strings.h>
#include "dsp.h"

#define DSP_SR 48000.0f
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *const EQ_NAMES[DSP_EQ_COUNT] = {
    "flat", "bass", "vice", "vocal", "treble", "vintage"
};

const char *dsp_eq_name(int preset) {
    return (preset >= 0 && preset < DSP_EQ_COUNT) ? EQ_NAMES[preset] : "flat";
}

int dsp_eq_parse(const char *name) {
    if (!name) return DSP_EQ_FLAT;
    for (int i = 0; i < DSP_EQ_COUNT; i++)
        if (!strcasecmp(name, EQ_NAMES[i])) return i;
    return DSP_EQ_FLAT;
}

static void bq_norm(struct dsp_biquad *q, float b0, float b1, float b2, float a0, float a1, float a2) {
    q->b0 = b0 / a0; q->b1 = b1 / a0; q->b2 = b2 / a0;
    q->a1 = a1 / a0; q->a2 = a2 / a0;
    q->z1[0] = q->z1[1] = q->z2[0] = q->z2[1] = 0.0f;
}

static void bq_lowshelf(struct dsp_biquad *q, float fc, float db) {
    float A = powf(10.0f, db / 40.0f);
    float w0 = 2.0f * (float)M_PI * fc / DSP_SR;
    float cw = cosf(w0), sw = sinf(w0);
    float alpha = sw / 2.0f * sqrtf(2.0f);
    float sq = 2.0f * sqrtf(A) * alpha;
    bq_norm(q,
        A * ((A + 1.0f) - (A - 1.0f) * cw + sq),
        2.0f * A * ((A - 1.0f) - (A + 1.0f) * cw),
        A * ((A + 1.0f) - (A - 1.0f) * cw - sq),
        (A + 1.0f) + (A - 1.0f) * cw + sq,
        -2.0f * ((A - 1.0f) + (A + 1.0f) * cw),
        (A + 1.0f) + (A - 1.0f) * cw - sq);
}

static void bq_highshelf(struct dsp_biquad *q, float fc, float db) {
    float A = powf(10.0f, db / 40.0f);
    float w0 = 2.0f * (float)M_PI * fc / DSP_SR;
    float cw = cosf(w0), sw = sinf(w0);
    float alpha = sw / 2.0f * sqrtf(2.0f);
    float sq = 2.0f * sqrtf(A) * alpha;
    bq_norm(q,
        A * ((A + 1.0f) + (A - 1.0f) * cw + sq),
        -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cw),
        A * ((A + 1.0f) + (A - 1.0f) * cw - sq),
        (A + 1.0f) - (A - 1.0f) * cw + sq,
        2.0f * ((A - 1.0f) - (A + 1.0f) * cw),
        (A + 1.0f) - (A - 1.0f) * cw - sq);
}

static void bq_peaking(struct dsp_biquad *q, float fc, float Q, float db) {
    float A = powf(10.0f, db / 40.0f);
    float w0 = 2.0f * (float)M_PI * fc / DSP_SR;
    float cw = cosf(w0), sw = sinf(w0);
    float alpha = sw / (2.0f * Q);
    bq_norm(q, 1.0f + alpha * A, -2.0f * cw, 1.0f - alpha * A,
               1.0f + alpha / A, -2.0f * cw, 1.0f - alpha / A);
}

static void bq_highpass(struct dsp_biquad *q, float fc, float Q) {
    float w0 = 2.0f * (float)M_PI * fc / DSP_SR;
    float cw = cosf(w0), sw = sinf(w0);
    float alpha = sw / (2.0f * Q);
    bq_norm(q, (1.0f + cw) * 0.5f, -(1.0f + cw), (1.0f + cw) * 0.5f,
               1.0f + alpha, -2.0f * cw, 1.0f - alpha);
}

static void bq_lowpass(struct dsp_biquad *q, float fc, float Q) {
    float w0 = 2.0f * (float)M_PI * fc / DSP_SR;
    float cw = cosf(w0), sw = sinf(w0);
    float alpha = sw / (2.0f * Q);
    bq_norm(q, (1.0f - cw) * 0.5f, 1.0f - cw, (1.0f - cw) * 0.5f,
               1.0f + alpha, -2.0f * cw, 1.0f - alpha);
}

void dsp_set_eq(struct dsp_state *d, int preset) {
    if (!d) return;
    if (preset < 0 || preset >= DSP_EQ_COUNT) preset = DSP_EQ_FLAT;
    d->preset = preset;
    d->stages = 0;
    if (preset == DSP_EQ_BASS) {
        bq_lowshelf(&d->stage[0], 85.0f, 6.5f);
        bq_peaking(&d->stage[1], 400.0f, 1.0f, -1.5f);
        d->stages = 2;
    } else if (preset == DSP_EQ_VICE) {
        bq_lowshelf(&d->stage[0], 95.0f, 4.0f);
        bq_peaking(&d->stage[1], 1200.0f, 0.9f, -1.2f);
        bq_highshelf(&d->stage[2], 7500.0f, 3.5f);
        d->stages = 3;
    } else if (preset == DSP_EQ_VOCAL) {
        bq_highpass(&d->stage[0], 80.0f, 0.707f);
        bq_peaking(&d->stage[1], 2600.0f, 1.2f, 4.0f);
        d->stages = 2;
    } else if (preset == DSP_EQ_TREBLE) {
        bq_highshelf(&d->stage[0], 6000.0f, 5.0f);
        d->stages = 1;
    } else if (preset == DSP_EQ_VINTAGE) {
        bq_highpass(&d->stage[0], 320.0f, 0.707f);
        bq_lowpass(&d->stage[1], 4800.0f, 0.707f);
        bq_peaking(&d->stage[2], 1400.0f, 1.1f, 3.0f);
        d->stages = 3;
    }
}

void dsp_set_xfade(struct dsp_state *d, int xfade_s) {
    if (!d) return;
    if (xfade_s < 0) xfade_s = 0;
    if (xfade_s > 6) xfade_s = 6;
    d->xfade_s = xfade_s;
}

void dsp_init(struct dsp_state *d, int preset, int xfade_s) {
    if (!d) return;
    memset(d, 0, sizeof *d);
    dsp_set_eq(d, preset);
    dsp_set_xfade(d, xfade_s);
}

void dsp_track_start(struct dsp_state *d, int live) {
    if (!d) return;
    for (int s = 0; s < d->stages; s++)
        d->stage[s].z1[0] = d->stage[s].z1[1] = d->stage[s].z2[0] = d->stage[s].z2[1] = 0.0f;
    d->fade_pos = 0;
    d->fade_len = (!live && d->xfade_s > 0) ? (uint32_t)d->xfade_s * 48000u : 0u;
}

/* Smooth soft limiter for values near full scale (+/- 32767). */
static inline int16_t soft_limit(float v) {
    const float knee = 29491.0f; /* 0.90 * 32768 */
    float a = fabsf(v);
    if (a > knee) {
        float over = (a - knee) / (32767.0f - knee);
        float shaped = knee + (32767.0f - knee) * (over / (1.0f + over));
        v = v < 0.0f ? -shaped : shaped;
    }
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)v;
}

void dsp_process(struct dsp_state *d, const float *in, int16_t *out, size_t frames) {
    for (size_t i = 0; i < frames; i++) {
        float gain = 1.0f;
        if (d && d->fade_len && d->fade_pos < d->fade_len) {
            float t = (float)d->fade_pos / (float)d->fade_len;
            gain = t * t * (3.0f - 2.0f * t); /* smoothstep S-curve */
            d->fade_pos++;
        }
        for (int ch = 0; ch < 2; ch++) {
            float x = in[i * 2 + (size_t)ch];
            if (d) {
                for (int s = 0; s < d->stages; s++) {
                    struct dsp_biquad *q = &d->stage[s];
                    float y = q->b0 * x + q->z1[ch];
                    q->z1[ch] = q->b1 * x - q->a1 * y + q->z2[ch];
                    q->z2[ch] = q->b2 * x - q->a2 * y;
                    x = y;
                }
            }
            out[i * 2 + (size_t)ch] = soft_limit(x * gain);
        }
    }
}
