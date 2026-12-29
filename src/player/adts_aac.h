// Live ADTS AAC / AAC+ stream decoder for internet radio stations (Icecast / Shoutcast audio/aac, audio/aacp).
// Uses FAAD2 (bundled in src/third_party/faad2) on top of a pull-byte callback (audio_stream.c's byte ring).
#pragma once
#include <stddef.h>
#include <stdint.h>

/* Pure ADTS frame scanner (host-testable without FAAD2):
 * Scans `buf[0..len)` for a valid ADTS sync header (0xFFFx, layer==0, valid sample-rate index, frame_len >= 7).
 * Returns:
 *   1  complete ADTS frame found at *offset with length *frame_len bytes;
 *   0  header found at *offset, but more bytes are needed (*frame_len holds full expected frame length);
 *  -1  no valid ADTS header in buf. */
int adts_find_frame(const uint8_t *buf, size_t len, size_t *offset, size_t *frame_len);

/* Returns 1 when `content_type` indicates an AAC/ADTS live stream (audio/aac, audio/aacp, audio/x-aac). */
int adts_is_content_type(const char *content_type);

#ifndef ADTS_PURE
typedef struct adts_dec adts_dec;

/* Creates a live ADTS AAC decoder reading bytes from `read_fn(ud, out, n)`.
 * Probes initial bytes to initialize FAAD2 and outputs `*rate` and `*channels`. NULL on failure. */
adts_dec *adts_open(size_t (*read_fn)(void *ud, void *out, size_t n), void *ud,
                    unsigned *rate, unsigned *channels);

/* Reads up to `frames` interleaved int16 frames. Returns frames read (0 on EOF/error). */
long adts_read(adts_dec *d, int16_t *pcm, long frames);

void adts_close(adts_dec *d);
#endif
