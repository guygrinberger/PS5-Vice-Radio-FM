// Host test of progressive MP4 / M4A box parser (moov/trak/mdia/minf/stbl) and seeking math.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mp4_aac.h"

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}
static size_t box(uint8_t *dst, const char type[4], const uint8_t *body, size_t blen) {
    put32(dst, (uint32_t)(8 + blen));
    memcpy(dst + 4, type, 4);
    if (blen) memcpy(dst + 8, body, blen);
    return 8 + blen;
}

int main(void) {
    /* Build minimal synthetic M4A moov: timescale=44100, 4 samples (each 1024 ticks), 2 chunks of 2 samples */
    uint8_t mdhd[24] = { 0 };
    put32(mdhd + 12, 44100);
    put32(mdhd + 16, 4096);

    uint8_t hdlr[24] = { 0 };
    memcpy(hdlr + 8, "soun", 4);

    /* stsd -> mp4a -> esds with AudioSpecificConfig = { 0x12, 0x10 } (AAC-LC 44.1k stereo) */
    uint8_t esds_body[] = {
        0, 0, 0, 0,
        0x03, 0x19, 0x00, 0x01, 0x00,
        0x04, 0x11, 0x40, 0x15, 0x00, 0x00, 0x00, 0x00, 0x01, 0xF4, 0x00, 0x00, 0x01, 0xF4, 0x00,
        0x05, 0x02, 0x12, 0x10,
        0x06, 0x01, 0x02
    };
    uint8_t esds_box[64];
    size_t esds_len = box(esds_box, "esds", esds_body, sizeof esds_body);
    uint8_t mp4a_body[128] = { 0 };
    memcpy(mp4a_body + 28, esds_box, esds_len);
    uint8_t mp4a_box[160];
    size_t mp4a_len = box(mp4a_box, "mp4a", mp4a_body, 28 + esds_len);
    uint8_t stsd_body[180] = { 0 };
    put32(stsd_body + 4, 1);
    memcpy(stsd_body + 8, mp4a_box, mp4a_len);

    uint8_t stts[16] = { 0 };
    put32(stts + 4, 1); put32(stts + 8, 4); put32(stts + 12, 1024);

    uint8_t stsc[20] = { 0 };
    put32(stsc + 4, 1); put32(stsc + 8, 1); put32(stsc + 12, 2); put32(stsc + 16, 1);

    uint8_t stsz[28] = { 0 };
    put32(stsz + 4, 0); put32(stsz + 8, 4);
    put32(stsz + 12, 100); put32(stsz + 16, 110); put32(stsz + 20, 120); put32(stsz + 24, 130);

    uint8_t stco[16] = { 0 };
    put32(stco + 4, 2); put32(stco + 8, 1000); put32(stco + 12, 2000);

    uint8_t stbl_b[512]; size_t s = 0;
    s += box(stbl_b + s, "stsd", stsd_body, 8 + mp4a_len);
    s += box(stbl_b + s, "stts", stts, sizeof stts);
    s += box(stbl_b + s, "stsc", stsc, sizeof stsc);
    s += box(stbl_b + s, "stsz", stsz, sizeof stsz);
    s += box(stbl_b + s, "stco", stco, sizeof stco);

    uint8_t minf_b[600], mdia_b[700], trak_b[800], moov_b[900];
    size_t minf_l = box(minf_b, "stbl", stbl_b, s);
    size_t mdia_l = 0;
    mdia_l += box(mdia_b + mdia_l, "mdhd", mdhd, sizeof mdhd);
    mdia_l += box(mdia_b + mdia_l, "hdlr", hdlr, sizeof hdlr);
    mdia_l += box(mdia_b + mdia_l, "minf", minf_b, minf_l);
    size_t trak_l = box(trak_b, "mdia", mdia_b, mdia_l);
    size_t moov_l = box(moov_b, "trak", trak_b, trak_l);
    uint8_t file[1024];
    size_t file_l = box(file, "moov", moov_b, moov_l);

    struct mp4_index idx;
    assert(mp4_parse_moov(file, file_l, &idx) == 0);
    assert(idx.timescale == 44100 && idx.sample_count == 4 && idx.chunk_count == 2);
    assert(idx.asc_len == 2 && idx.asc[0] == 0x12 && idx.asc[1] == 0x10);
    assert(idx.duration_ms >= 90 && idx.duration_ms <= 95);

    uint64_t off = 0; uint32_t sz = 0;
    assert(mp4_sample_loc(&idx, 0, &off, &sz) == 1 && off == 1000 && sz == 100);
    assert(mp4_sample_loc(&idx, 1, &off, &sz) == 1 && off == 1100 && sz == 110);
    assert(mp4_sample_loc(&idx, 2, &off, &sz) == 1 && off == 2000 && sz == 120);
    assert(mp4_sample_loc(&idx, 3, &off, &sz) == 1 && off == 2120 && sz == 130);
    assert(mp4_sample_loc(&idx, 4, &off, &sz) == 0);

    long at_ms = -1;
    assert(mp4_sample_at_ms(&idx, 50, &at_ms) == 2 && at_ms >= 45 && at_ms <= 48);
    mp4_index_free(&idx);

    /* Also test DASH fragmented MP4 (ftyp + moov(stsz=0, stco=0) + sidx, as YouTube itag 139/140/141 uses) */
    uint8_t stsz0[12] = { 0 }, stco0[8] = { 0 }, stsc0[8] = { 0 };
    size_t fs = 0;
    fs += box(stbl_b + fs, "stsd", stsd_body, 8 + mp4a_len);
    fs += box(stbl_b + fs, "stsc", stsc0, sizeof stsc0);
    fs += box(stbl_b + fs, "stsz", stsz0, sizeof stsz0);
    fs += box(stbl_b + fs, "stco", stco0, sizeof stco0);
    minf_l = box(minf_b, "stbl", stbl_b, fs);
    mdia_l = 0;
    put32(mdhd + 16, 0); /* duration comes from sidx */
    mdia_l += box(mdia_b + mdia_l, "mdhd", mdhd, sizeof mdhd);
    mdia_l += box(mdia_b + mdia_l, "hdlr", hdlr, sizeof hdlr);
    mdia_l += box(mdia_b + mdia_l, "minf", minf_b, minf_l);
    trak_l = box(trak_b, "mdia", mdia_b, mdia_l);
    moov_l = box(moov_b, "trak", trak_b, trak_l);

    uint8_t sidx_body[48] = { 0 };
    put32(sidx_body + 4, 1);         /* reference_ID */
    put32(sidx_body + 8, 44100);     /* timescale */
    put32(sidx_body + 12, 0);        /* earliest_presentation_time */
    put32(sidx_body + 16, 0);        /* first_offset */
    sidx_body[23] = 2;               /* reference_count = 2 */
    put32(sidx_body + 24, 162000);   /* seg 0 size */
    put32(sidx_body + 28, 441000);   /* seg 0 dur = 10s */
    put32(sidx_body + 36, 158000);   /* seg 1 size */
    put32(sidx_body + 40, 441000);   /* seg 1 dur = 10s */

    uint8_t ffile[1200];
    size_t fl = 0;
    uint8_t ftyp_b[16] = { 'd','a','s','h', 0,0,0,0, 'i','s','o','6','m','p','4','1' };
    fl += box(ffile + fl, "ftyp", ftyp_b, sizeof ftyp_b);
    fl += box(ffile + fl, "moov", moov_b, moov_l);
    fl += box(ffile + fl, "sidx", sidx_body, sizeof sidx_body);
    size_t seg0_off = fl;

    assert(mp4_parse_moov(ffile, fl, &idx) == 0);
    assert(idx.fragmented == 1 && idx.asc_len == 2 && idx.seg_count == 2);
    assert(idx.segs[0].offset == seg0_off && idx.segs[0].size == 162000);
    assert(idx.segs[1].offset == seg0_off + 162000 && idx.segs[1].size == 158000);
    assert(idx.duration_ms == 20000);
    assert(mp4_seg_at_ms(&idx, 12000, &at_ms) == 1 && at_ms == 10000);
    mp4_index_free(&idx);

    puts("ok: MP4/M4A monolithic & DASH fMP4 (sidx) box parser, offsets, and seek math verified");
    return 0;
}
