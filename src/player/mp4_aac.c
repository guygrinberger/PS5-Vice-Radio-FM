// Progressive MP4 / M4A AAC parser & range-streaming decoder (see mp4_aac.h).
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "mp4_aac.h"
#include "fmp4.h"

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint64_t be64(const uint8_t *p) {
    return ((uint64_t)be32(p) << 32) | be32(p + 4);
}

void mp4_index_free(struct mp4_index *idx) {
    if (!idx) return;
    free(idx->segs);
    free(idx->sample_sizes);
    free(idx->chunk_offsets);
    free(idx->stsc);
    free(idx->stts);
    memset(idx, 0, sizeof *idx);
}

static int box_next(const uint8_t *b, size_t len, size_t off, uint64_t *box_sz, uint8_t type[4], size_t *hdr_sz) {
    if (off + 8 > len) return 0;
    uint32_t sz32 = be32(b + off);
    memcpy(type, b + off + 4, 4);
    if (sz32 == 1) {
        if (off + 16 > len) return 0;
        *box_sz = be64(b + off + 8);
        *hdr_sz = 16;
    } else if (sz32 == 0) {
        *box_sz = len - off;
        *hdr_sz = 8;
    } else {
        *box_sz = sz32;
        *hdr_sz = 8;
    }
    return *box_sz >= *hdr_sz && *box_sz <= len - off;
}

static void parse_stbl(const uint8_t *b, size_t len, struct mp4_index *idx) {
    size_t off = 0;
    uint64_t bsz; uint8_t ty[4]; size_t hsz;
    while (box_next(b, len, off, &bsz, ty, &hsz)) {
        const uint8_t *p = b + off + hsz;
        size_t plen = (size_t)bsz - hsz;
        if (!memcmp(ty, "stsd", 4) && !idx->asc_len) {
            const uint8_t *asc = NULL;
            size_t alen = fmp4_asc(p, plen, &asc);
            if (alen > 0 && alen <= sizeof idx->asc) {
                memcpy(idx->asc, asc, alen);
                idx->asc_len = alen;
            }
        } else if (!memcmp(ty, "stsz", 4) && plen >= 12) {
            uint32_t csz = be32(p + 4), cnt = be32(p + 8);
            if (cnt > 0 && cnt < 2000000u) {
                idx->sample_count = cnt;
                idx->const_sample_size = csz;
                if (!csz && plen >= 12 + (size_t)cnt * 4) {
                    free(idx->sample_sizes);
                    idx->sample_sizes = malloc((size_t)cnt * sizeof(uint32_t));
                    if (idx->sample_sizes)
                        for (uint32_t i = 0; i < cnt; i++) idx->sample_sizes[i] = be32(p + 12 + i * 4);
                }
            }
        } else if (!memcmp(ty, "stco", 4) && plen >= 8) {
            uint32_t cnt = be32(p + 4);
            if (cnt > 0 && cnt < 500000u && plen >= 8 + (size_t)cnt * 4) {
                free(idx->chunk_offsets);
                idx->chunk_offsets = malloc((size_t)cnt * sizeof(uint64_t));
                if (idx->chunk_offsets) {
                    idx->chunk_count = cnt;
                    for (uint32_t i = 0; i < cnt; i++) idx->chunk_offsets[i] = be32(p + 8 + i * 4);
                }
            }
        } else if (!memcmp(ty, "co64", 4) && plen >= 8) {
            uint32_t cnt = be32(p + 4);
            if (cnt > 0 && cnt < 500000u && plen >= 8 + (size_t)cnt * 8) {
                free(idx->chunk_offsets);
                idx->chunk_offsets = malloc((size_t)cnt * sizeof(uint64_t));
                if (idx->chunk_offsets) {
                    idx->chunk_count = cnt;
                    for (uint32_t i = 0; i < cnt; i++) idx->chunk_offsets[i] = be64(p + 8 + i * 8);
                }
            }
        } else if (!memcmp(ty, "stsc", 4) && plen >= 8) {
            uint32_t cnt = be32(p + 4);
            if (cnt > 0 && cnt < 500000u && plen >= 8 + (size_t)cnt * 12) {
                free(idx->stsc);
                idx->stsc = malloc((size_t)cnt * sizeof(struct mp4_stsc));
                if (idx->stsc) {
                    idx->stsc_count = cnt;
                    for (uint32_t i = 0; i < cnt; i++) {
                        idx->stsc[i].first_chunk = be32(p + 8 + i * 12);
                        idx->stsc[i].samples_per_chunk = be32(p + 12 + i * 12);
                    }
                }
            }
        } else if (!memcmp(ty, "stts", 4) && plen >= 8) {
            uint32_t cnt = be32(p + 4);
            if (cnt > 0 && cnt < 500000u && plen >= 8 + (size_t)cnt * 8) {
                free(idx->stts);
                idx->stts = malloc((size_t)cnt * sizeof(struct mp4_stts));
                if (idx->stts) {
                    idx->stts_count = cnt;
                    for (uint32_t i = 0; i < cnt; i++) {
                        idx->stts[i].count = be32(p + 8 + i * 8);
                        idx->stts[i].delta = be32(p + 12 + i * 8);
                    }
                }
            }
        }
        off += (size_t)bsz;
    }
}

static void parse_sidx(const uint8_t *p, size_t plen, uint64_t box_end, struct mp4_index *idx) {
    if (plen < 24 || idx->segs) return;
    uint8_t ver = p[0];
    uint32_t ts = be32(p + 8);
    size_t pos = 0;
    uint64_t first_off = 0;
    if (ver == 0) {
        if (plen < 24) return;
        first_off = be32(p + 16);
        pos = 20;
    } else if (ver == 1) {
        if (plen < 32) return;
        first_off = be64(p + 20);
        pos = 28;
    } else {
        return;
    }
    uint32_t cnt = ((uint32_t)p[pos + 2] << 8) | p[pos + 3];
    pos += 4;
    if (!cnt || cnt > 65535u || pos + (size_t)cnt * 12 > plen) return;
    idx->segs = malloc((size_t)cnt * sizeof(struct mp4_seg));
    if (!idx->segs) return;
    uint64_t cur = box_end + first_off;
    uint64_t total_ticks = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t rsz = be32(p + pos) & 0x7FFFFFFFu;
        uint32_t dur = be32(p + pos + 4);
        pos += 12;
        idx->segs[i].offset = cur;
        idx->segs[i].size = rsz;
        idx->segs[i].dur_ticks = dur;
        cur += rsz;
        total_ticks += dur;
    }
    idx->seg_count = cnt;
    idx->sidx_timescale = ts ? ts : idx->timescale;
    if (!idx->data_start) idx->data_start = box_end + first_off;
    if (!idx->duration_ms && idx->sidx_timescale && total_ticks)
        idx->duration_ms = (long)(total_ticks * 1000ULL / idx->sidx_timescale);
}

static void walk_boxes(const uint8_t *b, size_t len, struct mp4_index *idx, int *is_audio) {
    size_t off = 0;
    uint64_t bsz; uint8_t ty[4]; size_t hsz;
    while (box_next(b, len, off, &bsz, ty, &hsz)) {
        const uint8_t *p = b + off + hsz;
        size_t plen = (size_t)bsz - hsz;
        if (!memcmp(ty, "moov", 4) || !memcmp(ty, "mdia", 4) || !memcmp(ty, "minf", 4)) {
            walk_boxes(p, plen, idx, is_audio);
        } else if (!memcmp(ty, "trak", 4)) {
            struct mp4_index cand;
            memset(&cand, 0, sizeof cand);
            int aud = 0;
            walk_boxes(p, plen, &cand, &aud);
            if (aud && cand.asc_len && !idx->asc_len) {
                struct mp4_seg *saved_segs = idx->segs;
                uint32_t saved_sc = idx->seg_count, saved_sts = idx->sidx_timescale;
                uint64_t saved_ds = idx->data_start;
                *idx = cand;
                idx->segs = saved_segs; idx->seg_count = saved_sc;
                idx->sidx_timescale = saved_sts; idx->data_start = saved_ds;
            } else {
                mp4_index_free(&cand);
            }
        } else if (!memcmp(ty, "sidx", 4)) {
            parse_sidx(p, plen, off + bsz, idx);
        } else if (!memcmp(ty, "moof", 4)) {
            if (!idx->data_start) idx->data_start = off;
        } else if (!memcmp(ty, "hdlr", 4) && plen >= 12) {
            if (!memcmp(p + 8, "soun", 4)) *is_audio = 1;
        } else if (!memcmp(ty, "mdhd", 4) && plen >= 20) {
            uint8_t ver = p[0];
            if (ver == 0 && plen >= 20) {
                idx->timescale = be32(p + 12);
                idx->duration_ticks = be32(p + 16);
            } else if (ver == 1 && plen >= 32) {
                idx->timescale = be32(p + 20);
                idx->duration_ticks = be64(p + 24);
            }
            if (idx->timescale)
                idx->duration_ms = (long)(idx->duration_ticks * 1000ULL / idx->timescale);
        } else if (!memcmp(ty, "stbl", 4)) {
            parse_stbl(p, plen, idx);
        }
        off += (size_t)bsz;
    }
}

int mp4_parse_moov(const uint8_t *buf, size_t len, struct mp4_index *idx) {
    if (!buf || len < 16 || !idx) return -1;
    memset(idx, 0, sizeof *idx);
    int aud = 0;
    walk_boxes(buf, len, idx, &aud);
    int monolithic = idx->asc_len && idx->sample_count && idx->chunk_count && idx->stsc_count &&
                     (idx->const_sample_size || idx->sample_sizes);
    if (monolithic) {
        idx->fragmented = 0;
        return 0;
    }
    if (idx->asc_len && (idx->seg_count > 0 || idx->data_start > 0)) {
        idx->fragmented = 1;
        return 0;
    }
    mp4_index_free(idx);
    return -1;
}

int mp4_sample_loc(const struct mp4_index *idx, uint32_t sample_idx, uint64_t *file_off, uint32_t *sample_size) {
    if (!idx || sample_idx >= idx->sample_count) return 0;
    uint32_t cur_sample = 0;
    for (uint32_t e = 0; e < idx->stsc_count; e++) {
        uint32_t c_start = idx->stsc[e].first_chunk;
        if (c_start == 0) return 0;
        uint32_t c_end = (e + 1 < idx->stsc_count) ? idx->stsc[e + 1].first_chunk : (idx->chunk_count + 1);
        uint32_t spc = idx->stsc[e].samples_per_chunk;
        if (!spc || c_end < c_start) return 0;
        uint64_t run_samples = (uint64_t)(c_end - c_start) * spc;
        if (sample_idx < cur_sample + run_samples) {
            uint32_t rel = sample_idx - cur_sample;
            uint32_t chunk_idx = (c_start - 1) + rel / spc;
            uint32_t in_chunk = rel % spc;
            if (chunk_idx >= idx->chunk_count) return 0;
            uint64_t off = idx->chunk_offsets[chunk_idx];
            if (idx->const_sample_size) {
                off += (uint64_t)in_chunk * idx->const_sample_size;
                *sample_size = idx->const_sample_size;
            } else {
                uint32_t chunk_first = sample_idx - in_chunk;
                for (uint32_t k = 0; k < in_chunk; k++) off += idx->sample_sizes[chunk_first + k];
                *sample_size = idx->sample_sizes[sample_idx];
            }
            *file_off = off;
            return 1;
        }
        cur_sample += (uint32_t)run_samples;
    }
    return 0;
}

uint32_t mp4_sample_at_ms(const struct mp4_index *idx, long start_ms, long *at_ms) {
    if (at_ms) *at_ms = 0;
    if (!idx || start_ms <= 0 || !idx->timescale || !idx->stts_count) return 0;
    uint64_t target = (uint64_t)start_ms * idx->timescale / 1000ULL;
    uint64_t ticks = 0;
    uint32_t s = 0;
    for (uint32_t i = 0; i < idx->stts_count; i++) {
        uint64_t span = (uint64_t)idx->stts[i].count * idx->stts[i].delta;
        if (ticks + span > target && idx->stts[i].delta > 0) {
            uint32_t add = (uint32_t)((target - ticks) / idx->stts[i].delta);
            s += add;
            ticks += (uint64_t)add * idx->stts[i].delta;
            break;
        }
        s += idx->stts[i].count;
        ticks += span;
    }
    if (s >= idx->sample_count) s = idx->sample_count ? idx->sample_count - 1 : 0;
    if (at_ms) *at_ms = (long)(ticks * 1000ULL / idx->timescale);
    return s;
}

uint32_t mp4_seg_at_ms(const struct mp4_index *idx, long start_ms, long *at_ms) {
    if (at_ms) *at_ms = 0;
    if (!idx || start_ms <= 0 || !idx->seg_count || !idx->sidx_timescale) return 0;
    uint64_t target = (uint64_t)start_ms * idx->sidx_timescale / 1000ULL;
    uint64_t ticks = 0;
    for (uint32_t i = 0; i < idx->seg_count; i++) {
        if (ticks + idx->segs[i].dur_ticks > target) {
            if (at_ms) *at_ms = (long)(ticks * 1000ULL / idx->sidx_timescale);
            return i;
        }
        ticks += idx->segs[i].dur_ticks;
    }
    uint32_t last = idx->seg_count - 1;
    if (at_ms) *at_ms = (long)((ticks - idx->segs[last].dur_ticks) * 1000ULL / idx->sidx_timescale);
    return last;
}

#ifndef MP4_PURE
#include <curl/curl.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <neaacdec.h>
#include "audio_stream.h"

#define MP4_RING_FRAMES (48000u * 4u)
#define MP4_CHUNK_BYTES (256u * 1024u)
#define MP4_PROBE_FAST  (64u * 1024u)
#define MP4_HEAD_MAX    (512u * 1024u)
#define MP4_SEG_MAX     (4u * 1024u * 1024u)

struct mp4_stream {
    char url[2200];
    struct mp4_index idx;
    uint32_t first_sample;
    uint32_t first_seg;
    uint64_t total_size;
    NeAACDecHandle dec;
    unsigned rate, ch;
    int16_t *ring;
    uint32_t head, tail;
    pthread_mutex_t mx;
    pthread_cond_t cv;
    pthread_t thr;
    volatile int alive, ready, started;
    time_t stall_since;
};

struct rbuf { uint8_t *p; size_t len, cap; uint64_t total_size; const volatile int *alive; };
static size_t rbuf_wr(char *d, size_t a, size_t b, void *ud) {
    struct rbuf *r = ud;
    size_t n = a * b;
    if (r->alive && !*r->alive) return 0;
    if (r->len + n > r->cap) return 0;
    memcpy(r->p + r->len, d, n);
    r->len += n;
    return n;
}
static size_t rbuf_hdr(char *line, size_t a, size_t b, void *ud) {
    struct rbuf *r = ud;
    size_t n = a * b;
    if (n > 15 && !strncasecmp(line, "Content-Range:", 14)) {
        const char *sl = memchr(line, '/', n);
        if (sl && (size_t)(sl - line) + 1 < n) r->total_size = strtoull(sl + 1, NULL, 10);
    }
    return n;
}
static int rbuf_prog(void *ud, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) {
    (void)a; (void)b; (void)c; (void)d;
    struct rbuf *r = ud;
    return r->alive && !*r->alive;
}

static long fetch_range(CURL **keep, const volatile int *alive, const char *url,
                        uint64_t start, uint64_t end, uint8_t *out, size_t cap,
                        size_t *got, uint64_t *total_size) {
    CURL *c = *keep ? *keep : curl_easy_init();
    if (!c) return -1;
    *keep = c;
    curl_easy_reset(c);
    char rng[64];
    snprintf(rng, sizeof rng, "%llu-%llu", (unsigned long long)start, (unsigned long long)end);
    struct rbuf r = { out, 0, cap, 0, alive };
    http_apply_defaults(c, url);
    curl_easy_setopt(c, CURLOPT_RANGE, rng);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, rbuf_wr);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &r);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, rbuf_hdr);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &r);
    if (alive) {
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, rbuf_prog);
        curl_easy_setopt(c, CURLOPT_XFERINFODATA, &r);
    }
    long status = -1;
    if (curl_easy_perform(c) == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    if (got) *got = r.len;
    if (total_size && r.total_size) *total_size = r.total_size;
    return status;
}

static uint32_t ring_have(mp4_stream *m) { return (m->head + MP4_RING_FRAMES - m->tail) % MP4_RING_FRAMES; }

static int mp4_push_aac(void *ud, const uint8_t *aac, uint32_t ssz) {
    mp4_stream *m = ud;
    if (!m->alive) return 1;
    NeAACDecFrameInfo info;
    int16_t *pcm = NeAACDecDecode(m->dec, &info, (uint8_t *)aac, ssz);
    if (info.error || !pcm || !info.samples || !info.channels) return 0;
    uint32_t frames = (uint32_t)(info.samples / info.channels), done = 0;
    while (done < frames && m->alive) {
        pthread_mutex_lock(&m->mx);
        uint32_t room = MP4_RING_FRAMES - 1 - ring_have(m);
        uint32_t k = (frames - done) < room ? (frames - done) : room;
        for (uint32_t i = 0; i < k; i++) {
            for (unsigned c = 0; c < m->ch; c++)
                m->ring[(size_t)m->head * m->ch + c] = pcm[(size_t)(done + i) * info.channels + (c < info.channels ? c : 0)];
            m->head = (m->head + 1) % MP4_RING_FRAMES;
        }
        if (k) pthread_cond_signal(&m->cv);
        pthread_mutex_unlock(&m->mx);
        done += k;
        if (done < frames) usleep(10000);
    }
    return !m->alive;
}

static void *mp4_thread(void *arg) {
    mp4_stream *m = arg;
    CURL *curl = NULL;
    uint8_t *win = NULL;

    if (m->idx.fragmented && m->idx.seg_count > 0) {
        /* DASH fMP4 with sidx table (YouTube Music itag 139 / 140 / 141) */
        size_t cap = 0;
        for (uint32_t g = m->first_seg; g < m->idx.seg_count && m->alive; g++) {
            uint64_t off = m->idx.segs[g].offset;
            uint32_t sz  = m->idx.segs[g].size;
            if (!sz || sz > MP4_SEG_MAX) break;
            if (sz > cap) {
                uint8_t *nb = realloc(win, sz);
                if (!nb) break;
                win = nb; cap = sz;
            }
            size_t got = 0;
            long st = fetch_range(&curl, &m->alive, m->url, off, off + sz - 1, win, cap, &got, NULL);
            if ((st != 206 && st != 200) || got < 16) {
                st = fetch_range(&curl, &m->alive, m->url, off, off + sz - 1, win, cap, &got, NULL);
                if ((st != 206 && st != 200) || got < 16) break;
            }
            if (fmp4_samples(win, got, mp4_push_aac, m) < 0) break;
        }
    } else if (m->idx.fragmented && m->idx.data_start > 0) {
        /* DASH fMP4 without sidx: stream moof + mdat box pairs sequentially */
        uint64_t pos = m->idx.data_start;
        size_t cap = 0;
        uint8_t hdr[16];
        while (m->alive && (!m->total_size || pos + 8 <= m->total_size)) {
            size_t got = 0;
            long st = fetch_range(&curl, &m->alive, m->url, pos, pos + 7, hdr, 8, &got, NULL);
            if ((st != 206 && st != 200) || got < 8) break;
            uint32_t sz1 = be32(hdr);
            if (sz1 < 8 || sz1 > MP4_SEG_MAX) break;
            if (memcmp(hdr + 4, "moof", 4)) { pos += sz1; continue; }
            st = fetch_range(&curl, &m->alive, m->url, pos + sz1, pos + sz1 + 7, hdr + 8, 8, &got, NULL);
            if ((st != 206 && st != 200) || got < 8) break;
            uint32_t sz2 = be32(hdr + 8);
            if (sz2 < 8 || (uint64_t)sz1 + sz2 > MP4_SEG_MAX) break;
            size_t tot = (size_t)sz1 + sz2;
            if (tot > cap) {
                uint8_t *nb = realloc(win, tot);
                if (!nb) break;
                win = nb; cap = tot;
            }
            st = fetch_range(&curl, &m->alive, m->url, pos, pos + tot - 1, win, cap, &got, NULL);
            if ((st != 206 && st != 200) || got < tot) break;
            if (fmp4_samples(win, got, mp4_push_aac, m) < 0) break;
            pos += tot;
        }
    } else {
        /* Progressive monolithic MP4/M4A */
        win = malloc(MP4_CHUNK_BYTES);
        uint64_t win_off = 0;
        size_t win_len = 0;
        if (!win) goto out;
        for (uint32_t s = m->first_sample; s < m->idx.sample_count && m->alive; s++) {
            uint64_t foff = 0;
            uint32_t ssz = 0;
            if (!mp4_sample_loc(&m->idx, s, &foff, &ssz) || !ssz || ssz > MP4_CHUNK_BYTES) break;
            if (foff < win_off || foff + ssz > win_off + win_len) {
                size_t got = 0;
                long st = fetch_range(&curl, &m->alive, m->url, foff, foff + MP4_CHUNK_BYTES - 1, win, MP4_CHUNK_BYTES, &got, NULL);
                if ((st != 206 && st != 200) || got < ssz) {
                    st = fetch_range(&curl, &m->alive, m->url, foff, foff + MP4_CHUNK_BYTES - 1, win, MP4_CHUNK_BYTES, &got, NULL);
                    if ((st != 206 && st != 200) || got < ssz) break;
                }
                win_off = foff;
                win_len = got;
            }
            if (mp4_push_aac(m, win + (size_t)(foff - win_off), ssz)) break;
        }
    }
out:
    if (curl) curl_easy_cleanup(curl);
    free(win);
    m->alive = 0;
    pthread_mutex_lock(&m->mx);
    pthread_cond_broadcast(&m->cv);
    pthread_mutex_unlock(&m->mx);
    return NULL;
}

void mp4_close(mp4_stream *m) {
    if (!m) return;
    m->alive = 0;
    pthread_mutex_lock(&m->mx);
    pthread_cond_broadcast(&m->cv);
    pthread_mutex_unlock(&m->mx);
    if (m->started) pthread_join(m->thr, NULL);
    if (m->dec) NeAACDecClose(m->dec);
    pthread_mutex_destroy(&m->mx);
    pthread_cond_destroy(&m->cv);
    mp4_index_free(&m->idx);
    free(m->ring);
    free(m);
}

mp4_stream *mp4_open(const char *url, long start_ms, unsigned *rate, unsigned *ch, long *length_ms, long *at_ms) {
    mp4_stream *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    pthread_mutex_init(&m->mx, NULL);
    pthread_cond_init(&m->cv, NULL);
    snprintf(m->url, sizeof m->url, "%s", url);

    uint8_t *head = malloc(MP4_HEAD_MAX);
    CURL *curl = NULL;
    size_t got = 0;
    uint64_t total = 0;
    int ok = 0;
    if (head) {
        /* Fast 64 KiB probe first: catches YouTube DASH fMP4 (ftyp+moov+sidx < 4 KiB) in one quick round-trip */
        long st = fetch_range(&curl, NULL, url, 0, MP4_PROBE_FAST - 1, head, MP4_PROBE_FAST, &got, &total);
        if ((st == 206 || st == 200) && got >= 32 && mp4_parse_moov(head, got, &m->idx) == 0) {
            ok = 1;
        } else if (st == 206 && total > MP4_PROBE_FAST) {
            st = fetch_range(&curl, NULL, url, 0, MP4_HEAD_MAX - 1, head, MP4_HEAD_MAX, &got, &total);
            if ((st == 206 || st == 200) && got >= 32 && mp4_parse_moov(head, got, &m->idx) == 0) {
                ok = 1;
            } else if (st == 206 && total > MP4_HEAD_MAX) {
                /* moov may sit at the tail of a progressive MP4 file */
                uint64_t tail_start = total > MP4_HEAD_MAX ? total - MP4_HEAD_MAX : 0;
                st = fetch_range(&curl, NULL, url, tail_start, total - 1, head, MP4_HEAD_MAX, &got, NULL);
                if (st == 206 && got >= 32 && mp4_parse_moov(head, got, &m->idx) == 0) ok = 1;
            }
        }
    }
    if (curl) curl_easy_cleanup(curl);
    free(head);
    if (!ok) { mp4_close(m); return NULL; }
    m->total_size = total;

    m->dec = NeAACDecOpen();
    if (!m->dec) { mp4_close(m); return NULL; }
    NeAACDecConfigurationPtr cfg = NeAACDecGetCurrentConfiguration(m->dec);
    cfg->outputFormat = FAAD_FMT_16BIT;
    cfg->downMatrix = 1;
    NeAACDecSetConfiguration(m->dec, cfg);

    unsigned long sr = 0;
    unsigned char channels = 0;
    if (NeAACDecInit2(m->dec, m->idx.asc, (unsigned long)m->idx.asc_len, &sr, &channels) < 0 || !sr || !channels) {
        mp4_close(m);
        return NULL;
    }
    m->rate = (unsigned)sr;
    m->ch = channels > 2 ? 2 : channels;
    m->ring = malloc((size_t)MP4_RING_FRAMES * m->ch * sizeof(int16_t));
    if (!m->ring) { mp4_close(m); return NULL; }
    if (m->idx.fragmented) m->first_seg = mp4_seg_at_ms(&m->idx, start_ms, at_ms);
    else m->first_sample = mp4_sample_at_ms(&m->idx, start_ms, at_ms);
    m->alive = 1;
    m->ready = 1;
    if (pthread_create(&m->thr, NULL, mp4_thread, m)) { mp4_close(m); return NULL; }
    m->started = 1;

    for (int i = 0; i < 300 && m->alive; i++) {
        pthread_mutex_lock(&m->mx);
        uint32_t have = ring_have(m);
        pthread_mutex_unlock(&m->mx);
        if (have >= 4096) break;
        usleep(50000);
    }
    if (rate) *rate = m->rate;
    if (ch) *ch = m->ch;
    if (length_ms) *length_ms = m->idx.duration_ms;
    return m;
}

long mp4_read(mp4_stream *m, int16_t *pcm, long frames) {
    enum { STALL_SECONDS = 15 };
    struct timespec ts;
    pthread_mutex_lock(&m->mx);
    if (!ring_have(m) && m->alive) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 1;
        pthread_cond_timedwait(&m->cv, &m->mx, &ts);
    }
    uint32_t have = ring_have(m);
    long k = frames < (long)have ? frames : (long)have;
    for (long i = 0; i < k; i++) {
        memcpy(pcm + (size_t)i * m->ch, m->ring + (size_t)m->tail * m->ch, m->ch * sizeof(int16_t));
        m->tail = (m->tail + 1) % MP4_RING_FRAMES;
    }
    pthread_mutex_unlock(&m->mx);
    clock_gettime(CLOCK_MONOTONIC, &ts);
    if (k || !m->alive) { m->stall_since = 0; return k; }
    if (!m->stall_since) m->stall_since = ts.tv_sec;
    return ts.tv_sec - m->stall_since < STALL_SECONDS ? AS_WAIT : 0;
}
#endif
