// Live ADTS AAC / AAC+ stream decoder (see adts_aac.h).
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "adts_aac.h"

static int adts_has_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < nl && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

int adts_is_content_type(const char *ct) {
    if (!ct || !ct[0]) return 0;
    return !strncasecmp(ct, "audio/aac", 9) || !strncasecmp(ct, "audio/x-aac", 11) ||
           !strncasecmp(ct, "audio/mp4", 9) || adts_has_ci(ct, "aacp");
}

int adts_find_frame(const uint8_t *buf, size_t len, size_t *offset, size_t *frame_len) {
    if (!buf || len < 7) return -1;
    for (size_t i = 0; i + 7 <= len; i++) {
        if (buf[i] != 0xFF || (buf[i + 1] & 0xF6) != 0xF0) continue; /* syncword 0xFFF, layer must be 00 */
        unsigned sr_idx = (buf[i + 2] >> 2) & 0x0F;
        if (sr_idx >= 13) continue; /* reserved sample rate */
        size_t flen = ((size_t)(buf[i + 3] & 0x03) << 11) |
                      ((size_t)buf[i + 4] << 3) |
                      ((size_t)(buf[i + 5] >> 5) & 0x07);
        size_t hdr_len = (buf[i + 1] & 0x01) ? 7u : 9u;
        if (flen < hdr_len || flen > 8192u) continue;
        /* If another header follows immediately inside buf, double-check syncword to reject false syncs */
        if (i + flen + 2 <= len) {
            if (buf[i + flen] != 0xFF || (buf[i + flen + 1] & 0xF6) != 0xF0) continue;
        }
        *offset = i;
        *frame_len = flen;
        return (i + flen <= len) ? 1 : 0;
    }
    return -1;
}

#ifndef ADTS_PURE
#include <neaacdec.h>

#define ADTS_INBUF 16384u
#define ADTS_PCMBUF 8192u

struct adts_dec {
    size_t (*read_fn)(void *ud, void *out, size_t n);
    void *ud;
    NeAACDecHandle dec;
    unsigned rate, ch;
    uint8_t in[ADTS_INBUF];
    size_t in_len;
    int16_t pcm[ADTS_PCMBUF * 2];
    size_t pcm_pos, pcm_len; /* in frames */
    int eof;
};

static int refill(adts_dec *d) {
    if (d->eof || d->in_len >= ADTS_INBUF) return 0;
    size_t got = d->read_fn(d->ud, d->in + d->in_len, ADTS_INBUF - d->in_len);
    if (!got) { d->eof = 1; return 0; }
    d->in_len += got;
    return 1;
}

adts_dec *adts_open(size_t (*read_fn)(void *ud, void *out, size_t n), void *ud,
                    unsigned *rate, unsigned *channels) {
    adts_dec *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->read_fn = read_fn;
    d->ud = ud;
    d->dec = NeAACDecOpen();
    if (!d->dec) { free(d); return NULL; }
    NeAACDecConfigurationPtr cfg = NeAACDecGetCurrentConfiguration(d->dec);
    cfg->outputFormat = FAAD_FMT_16BIT;
    cfg->downMatrix = 1;
    NeAACDecSetConfiguration(d->dec, cfg);

    /* Gather initial bytes to locate an ADTS header and initialize FAAD2. */
    for (int tries = 0; tries < 8 && d->in_len < 4096; tries++)
        if (!refill(d)) break;
    size_t off = 0, flen = 0;
    int st = adts_find_frame(d->in, d->in_len, &off, &flen);
    if (st < 0) { adts_close(d); return NULL; }
    if (off > 0) {
        memmove(d->in, d->in + off, d->in_len - off);
        d->in_len -= off;
    }
    unsigned long sr = 0;
    unsigned char ch = 0;
    long consumed = NeAACDecInit(d->dec, d->in, (unsigned long)d->in_len, &sr, &ch);
    if (consumed < 0 || !sr || !ch) { adts_close(d); return NULL; }
    if ((size_t)consumed > 0 && (size_t)consumed <= d->in_len) {
        memmove(d->in, d->in + consumed, d->in_len - (size_t)consumed);
        d->in_len -= (size_t)consumed;
    }
    d->rate = (unsigned)sr;
    d->ch = ch > 2 ? 2 : ch;
    *rate = d->rate;
    *channels = d->ch;
    return d;
}

long adts_read(adts_dec *d, int16_t *pcm, long frames) {
    if (!d || frames <= 0) return 0;
    long written = 0;
    while (written < frames) {
        if (d->pcm_pos < d->pcm_len) {
            size_t avail = d->pcm_len - d->pcm_pos;
            size_t take = (size_t)(frames - written) < avail ? (size_t)(frames - written) : avail;
            memcpy(pcm + (size_t)written * d->ch, d->pcm + d->pcm_pos * d->ch, take * d->ch * sizeof(int16_t));
            d->pcm_pos += take;
            written += (long)take;
            continue;
        }
        d->pcm_pos = d->pcm_len = 0;
        size_t off = 0, flen = 0;
        int st = adts_find_frame(d->in, d->in_len, &off, &flen);
        while (st <= 0) {
            if (st < 0 && d->in_len > 6) {
                memmove(d->in, d->in + d->in_len - 6, 6);
                d->in_len = 6;
            } else if (st == 0 && off > 0) {
                memmove(d->in, d->in + off, d->in_len - off);
                d->in_len -= off;
            }
            if (!refill(d)) return written;
            st = adts_find_frame(d->in, d->in_len, &off, &flen);
        }
        if (off > 0) {
            memmove(d->in, d->in + off, d->in_len - off);
            d->in_len -= off;
        }
        NeAACDecFrameInfo info;
        int16_t *out = NeAACDecDecode(d->dec, &info, d->in, (unsigned long)flen);
        memmove(d->in, d->in + flen, d->in_len - flen);
        d->in_len -= flen;
        if (info.error || !out || !info.samples || !info.channels) continue;
        size_t nf = info.samples / info.channels;
        if (nf > ADTS_PCMBUF) nf = ADTS_PCMBUF;
        for (size_t i = 0; i < nf; i++)
            for (unsigned c = 0; c < d->ch; c++)
                d->pcm[i * d->ch + c] = out[i * info.channels + (c < info.channels ? c : 0)];
        d->pcm_len = nf;
        d->pcm_pos = 0;
    }
    return written;
}

void adts_close(adts_dec *d) {
    if (!d) return;
    if (d->dec) NeAACDecClose(d->dec);
    free(d);
}
#endif
