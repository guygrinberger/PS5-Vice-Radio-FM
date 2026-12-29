// Host test of 48 kHz biquad EQ DSP, soft limiter, and fade-in crossfade envelope.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "dsp.h"

int main(void) {
    assert(dsp_eq_parse("flat") == DSP_EQ_FLAT);
    assert(dsp_eq_parse("bass") == DSP_EQ_BASS);
    assert(dsp_eq_parse("vice") == DSP_EQ_VICE);
    assert(dsp_eq_parse("vocal") == DSP_EQ_VOCAL);
    assert(dsp_eq_parse("treble") == DSP_EQ_TREBLE);
    assert(dsp_eq_parse("vintage") == DSP_EQ_VINTAGE);
    assert(dsp_eq_parse("unknown") == DSP_EQ_FLAT);

    struct dsp_state d;
    float in[512 * 2];
    int16_t out[512 * 2];

    /* Test all 6 presets on a 1 kHz + 80 Hz tone mix: no NaN, no clip overflow */
    for (int p = 0; p < DSP_EQ_COUNT; p++) {
        dsp_init(&d, p, 0);
        assert(dsp_eq_name(p) != NULL);
        for (size_t i = 0; i < 512; i++) {
            float s = 12000.0f * sinf(2.0f * 3.14159265f * 80.0f * (float)i / 48000.0f) +
                      8000.0f * sinf(2.0f * 3.14159265f * 1000.0f * (float)i / 48000.0f);
            in[i * 2] = s;
            in[i * 2 + 1] = -s;
        }
        dsp_process(&d, in, out, 512);
        long energy = 0;
        for (size_t i = 0; i < 1024; i++) energy += abs((int)out[i]);
        assert(energy > 100000);
    }

    /* Soft limiter keeps extreme overdrive within int16 bounds without wraparound */
    dsp_init(&d, DSP_EQ_BASS, 0);
    for (size_t i = 0; i < 128; i++) { in[i * 2] = 90000.0f; in[i * 2 + 1] = -90000.0f; }
    dsp_process(&d, in, out, 128);
    for (size_t i = 0; i < 128; i++) {
        assert(out[i * 2] > 28000 && out[i * 2] <= 32767);
        assert(out[i * 2 + 1] < -28000 && out[i * 2 + 1] >= -32767);
    }

    /* Fade-in starts near 0 and ramps up smoothly */
    dsp_init(&d, DSP_EQ_FLAT, 2);
    dsp_track_start(&d, 0);
    for (size_t i = 0; i < 512; i++) { in[i * 2] = 20000.0f; in[i * 2 + 1] = 20000.0f; }
    dsp_process(&d, in, out, 512);
    assert(abs(out[0]) < 100 && out[511 * 2] > out[0]);

    puts("ok: 6 EQ presets, soft limiter, and fade-in verified");
    return 0;
}
