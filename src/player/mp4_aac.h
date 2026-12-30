// Progressive MP4 / M4A AAC stream player for YouTube Music (itag 140 / 139 / 141) and M4A URLs.
// Parses MP4 moov/trak/mdia/minf/stbl sample tables (esds, stsz, stsc, stco/co64, stts), streams chunks via
// HTTP Range requests in a background thread, and decodes AAC frames via FAAD2 with exact seeking support.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct mp4_stsc { uint32_t first_chunk, samples_per_chunk; };
struct mp4_stts { uint32_t count, delta; };
struct mp4_seg  { uint64_t offset; uint32_t size, dur_ticks; };

struct mp4_index {
    uint8_t asc[64];
    size_t asc_len;
    uint32_t timescale;
    uint64_t duration_ticks;
    long duration_ms;
    int fragmented;             /* 1 = DASH fMP4 (moov + sidx + moof/mdat, as YouTube itag 139/140/141 uses) */
    uint32_t sidx_timescale;
    uint32_t seg_count;
    struct mp4_seg *segs;       /* segment table parsed from sidx (if present) */
    uint64_t data_start;        /* byte offset of first moof (fallback when sidx absent) */
    uint32_t sample_count;
    uint32_t const_sample_size;
    uint32_t *sample_sizes;     /* NULL if const_sample_size > 0 */
    uint32_t chunk_count;
    uint64_t *chunk_offsets;
    uint32_t stsc_count;
    struct mp4_stsc *stsc;
    uint32_t stts_count;
    struct mp4_stts *stts;
};

/* Parses a `moov` box (or full MP4/fMP4 header containing `moov` + optional `sidx`/`moof`) into `idx`. Returns 0 on success. */
int mp4_parse_moov(const uint8_t *buf, size_t len, struct mp4_index *idx);
void mp4_index_free(struct mp4_index *idx);

/* Computes byte offset and byte size of sample `sample_idx` (0..sample_count-1). Returns 1 on success. */
int mp4_sample_loc(const struct mp4_index *idx, uint32_t sample_idx, uint64_t *file_off, uint32_t *sample_size);

/* Maps `start_ms` to the starting sample index (monolithic) or segment index (fragmented) and actual timestamp in `*at_ms`. */
uint32_t mp4_sample_at_ms(const struct mp4_index *idx, long start_ms, long *at_ms);
uint32_t mp4_seg_at_ms(const struct mp4_index *idx, long start_ms, long *at_ms);

#ifndef MP4_PURE
typedef struct mp4_stream mp4_stream;

/* Opens an HTTP(S) progressive MP4/M4A AAC stream at `start_ms`. Outputs `*rate`, `*ch`, `*length_ms`, `*at_ms`. */
mp4_stream *mp4_open(const char *url, long start_ms, unsigned *rate, unsigned *ch, long *length_ms, long *at_ms);
long mp4_read(mp4_stream *m, int16_t *pcm, long frames);
void mp4_close(mp4_stream *m);
#endif
