// Host test of ADTS AAC / AAC+ content-type matcher and frame scanner.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "adts_aac.h"

static void make_adts_hdr(uint8_t h[7], unsigned sr_idx, unsigned flen) {
    h[0] = 0xFF;
    h[1] = 0xF1; /* MPEG-4, layer 0, no CRC */
    h[2] = (uint8_t)((1u << 6) | ((sr_idx & 0x0Fu) << 2)); /* AAC-LC */
    h[3] = (uint8_t)((2u << 6) | ((flen >> 11) & 0x03u));  /* stereo */
    h[4] = (uint8_t)((flen >> 3) & 0xFFu);
    h[5] = (uint8_t)(((flen & 0x07u) << 5) | 0x1Fu);
    h[6] = 0xFC;
}

int main(void) {
    assert(adts_is_content_type("audio/aac"));
    assert(adts_is_content_type("audio/aacp"));
    assert(adts_is_content_type("audio/x-aac"));
    assert(adts_is_content_type("AUDIO/AACP; charset=utf-8"));
    assert(!adts_is_content_type("audio/mpeg"));
    assert(!adts_is_content_type(""));

    uint8_t buf[128];
    memset(buf, 0x33, sizeof buf);
    /* Leading garbage (5 bytes) + two valid back-to-back 32-byte ADTS frames (44.1 kHz, sr_idx=4) */
    make_adts_hdr(buf + 5, 4, 32);
    make_adts_hdr(buf + 37, 4, 32);
    size_t off = 0, flen = 0;
    assert(adts_find_frame(buf, sizeof buf, &off, &flen) == 1 && off == 5 && flen == 32);

    /* Partial frame -> returns 0 with expected length */
    assert(adts_find_frame(buf, 20, &off, &flen) == 0 && off == 5 && flen == 32);

    /* Invalid sample rate index (15) -> rejected */
    memset(buf, 0, sizeof buf);
    make_adts_hdr(buf, 15, 32);
    assert(adts_find_frame(buf, 64, &off, &flen) == -1);

    puts("ok: ADTS AAC content-type and frame sync scanner verified");
    return 0;
}
