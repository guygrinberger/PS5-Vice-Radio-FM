// Real-time 48 kHz stereo audio DSP for Vice Radio FM:
//   - 6 selectable biquad EQ presets (Flat, Bass Boost, Vice Night, Vocal/Podcast, Treble Crisp, Vintage Car)
//   - Soft saturation limiter (prevents harsh clipping under boost)
//   - Smooth track fade-in / crossfade envelope (0 / 2 / 4 / 6 seconds)
#pragma once
#include <stddef.h>
#include <stdint.h>

enum {
    DSP_EQ_FLAT = 0,
    DSP_EQ_BASS,
    DSP_EQ_VICE,
    DSP_EQ_VOCAL,
    DSP_EQ_TREBLE,
    DSP_EQ_VINTAGE,
    DSP_EQ_COUNT
};

struct dsp_biquad {
    float b0, b1, b2, a1, a2;
    float z1[2], z2[2];
};

struct dsp_state {
    int preset;
    struct dsp_biquad stage[3];
    int stages;
    int xfade_s;                /* 0, 2, 4 or 6 seconds */
    uint32_t fade_pos;          /* frames elapsed in current fade-in */
    uint32_t fade_len;          /* total fade-in frames (0 = none) */
};

/* Preset identifier ("flat", "bass", "vice", "vocal", "treble", "vintage") <-> enum. */
const char *dsp_eq_name(int preset);
int dsp_eq_parse(const char *name);

/* Initializes DSP state for 48 kHz stereo with given EQ preset and crossfade seconds. */
void dsp_init(struct dsp_state *d, int preset, int xfade_s);
void dsp_set_eq(struct dsp_state *d, int preset);
void dsp_set_xfade(struct dsp_state *d, int xfade_s);

/* Starts a smooth fade-in ramp on track start (length = xfade_s seconds; skipped for live stations if live=1). */
void dsp_track_start(struct dsp_state *d, int live);

/* Processes `frames` interleaved stereo float samples (in [-32768, 32767] scale) into int16 `out`. */
void dsp_process(struct dsp_state *d, const float *in, int16_t *out, size_t frames);
