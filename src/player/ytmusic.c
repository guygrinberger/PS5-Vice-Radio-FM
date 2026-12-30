// Native YouTube Music InnerTube & TV Device OAuth engine (see ytmusic.h).
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "ytmusic.h"
#include "jsmin.h"
#ifndef YTM_NO_NET
#include <pthread.h>
#include "audio_stream.h"
#endif

#define YTM_TV_CLIENT_ID     "861556708454-d6dlm3lh05idd8npek18k6be8ba3oc68.apps.googleusercontent.com"
#define YTM_TV_CLIENT_SECRET "SboVhoG9s0rNafixCSGGKXAT"
#define YTM_API_KEY          "AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8"
#define YTM_BASE             "https://www.youtube.com/youtubei/v1"
#define YTM_MUSIC_BASE       "https://music.youtube.com/youtubei/v1"
#define YTM_MAX_TRACKS       1200

struct ytm_mood { const char *id, *label, *group, *query; };
static const struct ytm_mood YTM_MOODS[] = {
    /* Driving & Moods */
    { "vice_night",  "Vice Night Drive",     "mood",  "synthwave retrowave night drive official audio" },
    { "chill",       "Chill & Lo-Fi",        "mood",  "chill lofi hip hop beats study relax" },
    { "workout",     "Workout & Hype",       "mood",  "workout gym motivation hip hop edm hits" },
    { "focus",       "Deep Focus",           "mood",  "deep focus ambient electronic instrumental" },
    { "party",       "Party & Club",         "mood",  "party dance club hits remix 2026" },
    { "commute",     "Cruise & Road Trip",   "mood",  "road trip cruising hits feel good songs" },
    { "feel_good",   "Feel Good Vibes",      "mood",  "feel good upbeat pop funk hits" },
    { "gaming",      "Gaming & Phonk",       "mood",  "phonk electronic gaming montage music" },
    { "rainy",       "Rainy Night",          "mood",  "rainy night jazz lofi chillhop" },
    { "sunset",      "Sunset Beach",         "mood",  "tropical house sunset beach lounge mix" },
    /* Music Types / Genres */
    { "hiphop",      "Hip-Hop & Rap",        "genre", "hip hop rap top hits official audio" },
    { "pop",         "Pop Hits",             "genre", "top pop hits 2026 official audio" },
    { "electronic",  "Electronic & EDM",     "genre", "electronic edm festival hits official audio" },
    { "house",       "House & Deep House",   "genre", "deep house tech house club mix" },
    { "techno",      "Techno & Underground", "genre", "melodic techno dark techno berlin" },
    { "dnb",         "Drum & Bass",          "genre", "liquid drum and bass dnb hits" },
    { "rock",        "Rock & Alternative",   "genre", "rock alternative greatest hits official audio" },
    { "metal",       "Metal & Hard Rock",    "genre", "heavy metal hard rock classics official audio" },
    { "rnb",         "R&B & Soul",           "genre", "r&b soul smooth hits official audio" },
    { "jazz",        "Jazz & Smooth",        "genre", "smooth jazz classic jazz quartet" },
    { "classical",   "Classical & Score",    "genre", "classical piano orchestra masterpiece" },
    { "latin",       "Latin & Reggaeton",    "genre", "reggaeton latin pop top hits" },
    { "afrobeats",   "Afrobeats & Amapiano", "genre", "afrobeats amapiano top hits 2026" },
    { "kpop",        "K-Pop Hits",           "genre", "kpop top hits 2026 official audio" },
    { "80s",         "80s Classics",         "era",   "80s greatest hits pop rock synthpop" },
    { "90s",         "90s Classics",         "era",   "90s hip hop pop rock greatest hits" },
    { "2000s",       "2000s Throwbacks",     "era",   "2000s hip hop rnb pop classics" },
    { "podcasts",    "Music & Tech Podcasts","podcast","tech gaming music podcast full episode" },
};

static const char *const YTM_CHART_CC[][2] = {
    { "ZZ", "Global" }, { "US", "United States" }, { "GB", "United Kingdom" }, { "IL", "Israel" },
    { "DE", "Germany" }, { "FR", "France" }, { "ES", "Spain" }, { "IT", "Italy" },
    { "BR", "Brazil" }, { "JP", "Japan" }, { "KR", "South Korea" }, { "CA", "Canada" },
    { "AU", "Australia" }, { "NL", "Netherlands" }, { "MX", "Mexico" }, { "IN", "India" }
};

int ytm_is_uri(const char *url) {
    if (!url) return 0;
    if (!strncmp(url, "ytm://", 6)) return 1;
    const char *h = strstr(url, "://");
    if (!h) return 0;
    h += 3;
    if (!strncasecmp(h, "www.", 4)) h += 4;
    else if (!strncasecmp(h, "m.", 2)) h += 2;
    return !strncasecmp(h, "music.youtube.com/", 18) || !strncasecmp(h, "youtube.com/", 12) || !strncasecmp(h, "youtu.be/", 9);
}

static int valid_vid(const char *s) {
    for (int i = 0; i < 11; i++) {
        unsigned char c = (unsigned char)s[i];
        if (!(isalnum(c) || c == '_' || c == '-')) return 0;
    }
    return 1;
}

int ytm_extract_video_id(const char *in, char out[16]) {
    if (!in || !out) return 0;
    out[0] = 0;
    if (!strncmp(in, "ytm://", 6)) in += 6;
    if (strlen(in) == 11 && valid_vid(in)) { memcpy(out, in, 11); out[11] = 0; return 1; }
    const char *p = strstr(in, "v=");
    if (p && (p == in || p[-1] == '?' || p[-1] == '&') && strlen(p + 2) >= 11 && valid_vid(p + 2)) {
        memcpy(out, p + 2, 11); out[11] = 0; return 1;
    }
    p = strstr(in, "youtu.be/");
    if (p && strlen(p + 9) >= 11 && valid_vid(p + 9)) {
        memcpy(out, p + 9, 11); out[11] = 0; return 1;
    }
    p = strstr(in, "/shorts/");
    if (p && strlen(p + 8) >= 11 && valid_vid(p + 8)) {
        memcpy(out, p + 8, 11); out[11] = 0; return 1;
    }
    return 0;
}

int ytm_extract_playlist_id(const char *in, char *out, size_t cap) {
    if (!in || !out || cap < 8) return 0;
    out[0] = 0;
    const char *p = strstr(in, "list=");
    if (p) {
        p += 5;
        size_t n = strcspn(p, "&# \r\n");
        if (n >= 2 && n < cap) { memcpy(out, p, n); out[n] = 0; return 1; }
    }
    if (!strstr(in, "://") && strlen(in) >= 2 && strlen(in) < cap) {
        const char *s = !strncmp(in, "VL", 2) ? in + 2 : in;
        size_t n = strlen(s);
        for (size_t i = 0; i < n; i++)
            if (!(isalnum((unsigned char)s[i]) || s[i] == '_' || s[i] == '-')) return 0;
        snprintf(out, cap, "%s", s);
        return 1;
    }
    return 0;
}

void ytm_clean_artist(char *s) {
    if (!s) return;
    static const char *const tails[] = { " - Topic", " VEVO", "VEVO", " Official" };
    for (size_t i = 0; i < sizeof tails / sizeof *tails; i++) {
        size_t sl = strlen(s), tl = strlen(tails[i]);
        if (sl > tl && !strcasecmp(s + sl - tl, tails[i])) s[sl - tl] = 0;
    }
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == ' ') s[--n] = 0;
}

static size_t jesc(char *out, size_t o, size_t cap, const char *s) {
    if (o + 2 < cap) out[o++] = '"';
    for (; s && *s && o + 8 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 0x20) o += (size_t)snprintf(out + o, cap - o, "\\u%04x", c);
        else out[o++] = (char)c;
    }
    if (o + 1 < cap) out[o++] = '"';
    out[o] = 0;
    return o;
}

size_t ytm_catalog_json(char *out, size_t cap) {
    size_t o = (size_t)snprintf(out, cap, "{\"moods\":[");
    for (size_t i = 0; i < sizeof YTM_MOODS / sizeof *YTM_MOODS && o + 180 < cap; i++) {
        o += (size_t)snprintf(out + o, cap - o, "%s{\"id\":", i ? "," : "");
        o = jesc(out, o, cap, YTM_MOODS[i].id);
        o += (size_t)snprintf(out + o, cap - o, ",\"label\":");
        o = jesc(out, o, cap, YTM_MOODS[i].label);
        o += (size_t)snprintf(out + o, cap - o, ",\"group\":");
        o = jesc(out, o, cap, YTM_MOODS[i].group);
        o += (size_t)snprintf(out + o, cap - o, "}");
    }
    o += (size_t)snprintf(out + o, cap - o, "],\"charts\":[");
    for (size_t i = 0; i < sizeof YTM_CHART_CC / sizeof *YTM_CHART_CC && o + 80 < cap; i++) {
        o += (size_t)snprintf(out + o, cap - o, "%s{\"cc\":", i ? "," : "");
        o = jesc(out, o, cap, YTM_CHART_CC[i][0]);
        o += (size_t)snprintf(out + o, cap - o, ",\"name\":");
        o = jesc(out, o, cap, YTM_CHART_CC[i][1]);
        o += (size_t)snprintf(out + o, cap - o, "}");
    }
    o += (size_t)snprintf(out + o, cap - o, "]}");
    return o;
}

static void unescape_json(char *s) {
    char *o = s;
    for (; *s; s++) {
        if (*s != '\\' || !s[1]) { *o++ = *s; continue; }
        s++;
        if (*s == 'u' && strlen(s) >= 5) {
            char hx[5] = { s[1], s[2], s[3], s[4], 0 };
            unsigned c = (unsigned)strtoul(hx, NULL, 16);
            s += 4;
            if (c < 0x80) *o++ = (char)c;
            else if (c < 0x800) { *o++ = (char)(0xC0 | (c >> 6)); *o++ = (char)(0x80 | (c & 0x3F)); }
            else { *o++ = (char)(0xE0 | (c >> 12)); *o++ = (char)(0x80 | ((c >> 6) & 0x3F)); *o++ = (char)(0x80 | (c & 0x3F)); }
        } else if (*s == 'n' || *s == 'r' || *s == 't') *o++ = ' ';
        else *o++ = *s;
    }
    *o = 0;
}

static const char *find_jstr_in(const char *from, const char *end, const char *key, char *out, size_t cap) {
    char pat[64];
    int pl = snprintf(pat, sizeof pat, "\"%s\"", key);
    for (const char *p = from; p + pl + 2 < end; p++) {
        if (memcmp(p, pat, (size_t)pl)) continue;
        const char *q = p + pl;
        while (q < end && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++;
        if (q >= end || *q != ':') continue;
        q++;
        while (q < end && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++;
        if (q >= end || *q != '"') continue;
        const char *v = q + 1, *e = v;
        while (e < end && *e && *e != '"') e += (*e == '\\' && e + 1 < end) ? 2 : 1;
        size_t n = (size_t)(e - v);
        if (n >= cap) n = cap - 1;
        memcpy(out, v, n);
        out[n] = 0;
        unescape_json(out);
        return e < end ? e + 1 : e;
    }
    return NULL;
}

static long find_jlong_in(const char *from, const char *end, const char *key, long def) {
    char pat[64];
    int pl = snprintf(pat, sizeof pat, "\"%s\"", key);
    for (const char *p = from; p + pl + 2 < end; p++) {
        if (memcmp(p, pat, (size_t)pl)) continue;
        const char *q = p + pl;
        while (q < end && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++;
        if (q >= end || *q != ':') continue;
        q++;
        while (q < end && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n' || *q == '"')) q++;
        if (q < end && (isdigit((unsigned char)*q) || *q == '-')) return strtol(q, NULL, 10);
    }
    return def;
}

static int parse_dur_text(const char *s) {
    int a = 0, b = 0, c = 0;
    int n = sscanf(s, "%d:%d:%d", &a, &b, &c);
    if (n == 3) return a * 3600 + b * 60 + c;
    if (n == 2) return a * 60 + b;
    return 0;
}

static void tidy_col(char *s) {
    char *o = s;
    for (unsigned char *p = (unsigned char *)s; *p; p++) {
        if (p[0] == 0xC2 && p[1] == 0xA0) { *o++ = ' '; p++; }
        else if (*p == '\t' || *p == '\n' || *p == '\r' || *p == '=' || *p == '|') *o++ = ' ';
        else *o++ = (char)*p;
    }
    *o = 0;
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == ' ') s[--n] = 0;
}

static int is_dur_str(const char *s) {
    if (!s || !isdigit((unsigned char)s[0])) return 0;
    int colons = 0;
    for (const char *p = s; *p; p++) {
        if (*p == ':') colons++;
        else if (!isdigit((unsigned char)*p)) return 0;
    }
    return colons == 1 || colons == 2;
}

static int is_sep_run(const char *s) {
    if (!s || !s[0]) return 1;
    return !strcmp(s, " • ") || !strcmp(s, "•") || !strcmp(s, " · ") || !strcmp(s, " | ");
}

static int is_type_tag(const char *s) {
    return !strcasecmp(s, "Song") || !strcasecmp(s, "Video") || !strcasecmp(s, "Single") ||
           !strcasecmp(s, "EP") || !strcasecmp(s, "Album") || !strcasecmp(s, "Podcast") ||
           !strcasecmp(s, "Episode");
}

static int is_meta_run(const char *s) {
    return is_dur_str(s) || strstr(s, "plays") || strstr(s, "views") || strstr(s, "subscribers") ||
           strstr(s, "listeners") || strstr(s, "monthly");
}

static void join_runs(const char *text_obj, char *out, size_t cap) {
    if (!cap) return;
    out[0] = 0;
    if (!text_obj) return;
    if (js_get_str(text_obj, "simpleText", out, cap) && out[0]) return;
    const char *runs = js_get(text_obj, "runs");
    if (!runs) return;
    size_t o = 0;
    for (const char *r = js_first(runs); r && o + 1 < cap; r = js_next(r)) {
        char part[160] = "";
        if (js_get_str(r, "text", part, sizeof part) && part[0])
            o += (size_t)snprintf(out + o, cap - o, "%s", part);
    }
}

static void trim_at_bullet(char *s) {
    char *b = strstr(s, " \xE2\x80\xA2");
    if (!b) b = strstr(s, "\xE2\x80\xA2");
    if (b) *b = 0;
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == ' ') s[--n] = 0;
}

static int range_has(const char *start, const char *end, const char *needle) {
    size_t nl = strlen(needle);
    if (!start || !end || end <= start || (size_t)(end - start) < nl) return 0;
    for (const char *p = start; p + nl <= end; p++)
        if (*p == *needle && !memcmp(p, needle, nl)) return 1;
    return 0;
}

static int add_unique_track(struct ytm_track *rows, int n, int max, const struct ytm_track *t) {
    if (n >= max || strlen(t->id) != 11 || !valid_vid(t->id) || !t->title[0]) return n;
    for (int i = 0; i < n; i++) if (!strcmp(rows[i].id, t->id)) return n;
    rows[n] = *t;
    return n + 1;
}

/* Parses a single WEB_REMIX musicResponsiveListItemRenderer strictly within [obj, obj_end). */
static int parse_mrlir(const char *obj, const char *obj_end, struct ytm_track *out) {
    struct ytm_track t;
    memset(&t, 0, sizeof t);

    /* 1. Extract videoId strictly inside this item */
    const char *ov = js_get(obj, "overlay");
    const char *we = js_get(js_get(js_get(js_get(js_get(ov, "musicItemThumbnailOverlayRenderer"),
                                                 "content"), "musicPlayButtonRenderer"),
                                   "playNavigationEndpoint"), "watchEndpoint");
    if (we) js_get_str(we, "videoId", t.id, sizeof t.id);
    if (!t.id[0]) {
        const char *pid = js_get(obj, "playlistItemData");
        if (pid) js_get_str(pid, "videoId", t.id, sizeof t.id);
    }
    const char *fc = js_get(obj, "flexColumns");
    const char *col0 = js_first(fc);
    const char *r0 = col0 ? js_get(col0, "musicResponsiveListItemFlexColumnRenderer") : NULL;
    const char *t0 = r0 ? js_get(r0, "text") : NULL;
    if (!t.id[0] && t0) {
        const char *run0 = js_first(js_get(t0, "runs"));
        const char *we0 = run0 ? js_get(js_get(run0, "navigationEndpoint"), "watchEndpoint") : NULL;
        if (we0) js_get_str(we0, "videoId", t.id, sizeof t.id);
    }
    if (!t.id[0]) find_jstr_in(obj, obj_end, "videoId", t.id, sizeof t.id);
    if (strlen(t.id) != 11 || !valid_vid(t.id)) return 0;

    t.is_atv = range_has(obj, obj_end, "MUSIC_VIDEO_TYPE_ATV");

    /* 2. Title from flexColumns[0] */
    join_runs(t0, t.title, sizeof t.title);

    /* 3. Artist & duration from flexColumns[1] */
    const char *col1 = col0 ? js_next(col0) : NULL;
    const char *r1 = col1 ? js_get(col1, "musicResponsiveListItemFlexColumnRenderer") : NULL;
    const char *runs1 = r1 ? js_get(js_get(r1, "text"), "runs") : NULL;
    int collecting = 1, got_artist = 0;
    size_t ao = 0;
    for (const char *r = js_first(runs1); r; r = js_next(r)) {
        char part[128] = "";
        if (!js_get_str(r, "text", part, sizeof part) || !part[0]) continue;
        if (is_dur_str(part)) { t.dur_s = parse_dur_text(part); collecting = 0; continue; }
        if (is_sep_run(part)) { if (got_artist) collecting = 0; continue; }
        if (!got_artist && is_type_tag(part)) continue;
        if (collecting && !is_meta_run(part) && ao + 1 < sizeof t.artist) {
            ao += (size_t)snprintf(t.artist + ao, sizeof t.artist - ao, "%s", part);
            if (strcmp(part, " & ") && strcmp(part, ", ") && strcmp(part, " ")) got_artist = 1;
        }
    }

    /* 4. Check remaining flexColumns and fixedColumns for duration (used in playlist /browse) */
    for (const char *col = col1 ? js_next(col1) : NULL; col && !t.dur_s; col = js_next(col)) {
        const char *rc = js_get(col, "musicResponsiveListItemFlexColumnRenderer");
        const char *rr = rc ? js_get(js_get(rc, "text"), "runs") : NULL;
        for (const char *r = js_first(rr); r && !t.dur_s; r = js_next(r)) {
            char part[32] = "";
            if (js_get_str(r, "text", part, sizeof part) && is_dur_str(part)) t.dur_s = parse_dur_text(part);
        }
    }
    const char *fix = js_get(obj, "fixedColumns");
    for (const char *col = js_first(fix); col && !t.dur_s; col = js_next(col)) {
        const char *rc = js_get(col, "musicResponsiveListItemFixedColumnRenderer");
        const char *rr = rc ? js_get(js_get(rc, "text"), "runs") : NULL;
        for (const char *r = js_first(rr); r && !t.dur_s; r = js_next(r)) {
            char part[32] = "";
            if (js_get_str(r, "text", part, sizeof part) && is_dur_str(part)) t.dur_s = parse_dur_text(part);
        }
    }

    ytm_clean_artist(t.artist);
    tidy_col(t.title);
    tidy_col(t.artist);
    snprintf(t.thumb, sizeof t.thumb, "https://i.ytimg.com/vi/%s/hqdefault.jpg", t.id);
    if (!t.title[0]) return 0;
    *out = t;
    return 1;
}

/* Parses playlistPanelVideoRenderer / playlistVideoRenderer / videoRenderer / gridVideoRenderer strictly in [obj, obj_end). */
static int parse_video_renderer(const char *obj, const char *obj_end, struct ytm_track *out) {
    struct ytm_track t;
    memset(&t, 0, sizeof t);
    if (!js_get_str(obj, "videoId", t.id, sizeof t.id) || strlen(t.id) != 11 || !valid_vid(t.id)) return 0;
    t.is_atv = range_has(obj, obj_end, "MUSIC_VIDEO_TYPE_ATV");
    join_runs(js_get(obj, "title"), t.title, sizeof t.title);
    if (!t.title[0]) return 0;

    static const char *const akeys[] = { "longBylineText", "shortBylineText", "ownerText", "subtitle" };
    for (size_t k = 0; k < sizeof akeys / sizeof *akeys && !t.artist[0]; k++) {
        join_runs(js_get(obj, akeys[k]), t.artist, sizeof t.artist);
        trim_at_bullet(t.artist);
    }
    char dtxt[32] = "";
    join_runs(js_get(obj, "lengthText"), dtxt, sizeof dtxt);
    if (dtxt[0]) t.dur_s = parse_dur_text(dtxt);
    if (!t.dur_s) {
        char ls[24] = "";
        if (js_get_str(obj, "lengthSeconds", ls, sizeof ls) && ls[0]) {
            long v = atol(ls);
            if (v > 0 && v < 86400) t.dur_s = (int)v;
        } else {
            long long v = js_num(js_get(obj, "lengthSeconds"), 0);
            if (v > 0 && v < 86400) t.dur_s = (int)v;
        }
    }
    ytm_clean_artist(t.artist);
    tidy_col(t.title);
    tidy_col(t.artist);
    snprintf(t.thumb, sizeof t.thumb, "https://i.ytimg.com/vi/%s/hqdefault.jpg", t.id);
    *out = t;
    return 1;
}

/* Walks an InnerTube JSON response (WEB_REMIX musicResponsiveListItemRenderer, playlistPanelVideoRenderer,
 * videoRenderer, or TVHTML5 tileRenderer) and extracts distinct track entries. */
int ytm_parse_tracks_json(const char *json, struct ytm_track *rows, int max) {
    if (!json || !rows || max <= 0) return 0;
    int n = 0;

    /* Pass 1: Bounded jsmin parse of WEB_REMIX musicResponsiveListItemRenderer items (immune to shelf header bleed) */
    for (const char *p = json; n < max && (p = strstr(p, "\"musicResponsiveListItemRenderer\"")); ) {
        const char *q = js_ws(p + 33);
        if (!q || *q != ':') { p += 33; continue; }
        const char *obj = js_ws(q + 1);
        const char *obj_end = (obj && *obj == '{') ? js_skip(obj) : NULL;
        if (!obj_end) { p += 33; continue; }
        struct ytm_track t;
        if (parse_mrlir(obj, obj_end, &t)) n = add_unique_track(rows, n, max, &t);
        p = obj_end;
    }
    if (n > 0) return n;

    /* Pass 2: Bounded jsmin parse of playlistPanelVideoRenderer / playlistVideoRenderer / videoRenderer / gridVideoRenderer */
    static const char *const rnames[] = {
        "\"playlistPanelVideoRenderer\"",
        "\"playlistVideoRenderer\"",
        "\"videoRenderer\"",
        "\"gridVideoRenderer\"",
        "\"compactVideoRenderer\""
    };
    for (size_t r = 0; r < sizeof rnames / sizeof *rnames && n == 0; r++) {
        size_t rl = strlen(rnames[r]);
        for (const char *p = json; n < max && (p = strstr(p, rnames[r])); ) {
            const char *q = js_ws(p + rl);
            if (!q || *q != ':') { p += rl; continue; }
            const char *obj = js_ws(q + 1);
            const char *obj_end = (obj && *obj == '{') ? js_skip(obj) : NULL;
            if (!obj_end) { p += rl; continue; }
            struct ytm_track t;
            if (parse_video_renderer(obj, obj_end, &t)) n = add_unique_track(rows, n, max, &t);
            p = obj_end;
        }
    }
    if (n > 0) return n;

    /* Pass 3: Generic videoId scanner fallback (handles TVHTML5 tileRenderer and minimal JSON payloads) */
    const char *p = json, *jend = json + strlen(json);
    while (n < max) {
        char id[16] = "";
        const char *nxt = find_jstr_in(p, jend, "videoId", id, sizeof id);
        if (!nxt) break;
        const char *hit = nxt - strlen(id) - 2;
        if (strlen(id) != 11 || !valid_vid(id)) { p = nxt; continue; }
        int dup = 0;
        for (int i = 0; i < n; i++) if (!strcmp(rows[i].id, id)) { dup = 1; break; }
        if (dup) { p = nxt; continue; }

        const char *win_start = (hit - json > 1500) ? hit - 1500 : json;
        const char *win_end = hit + 2400;
        if (win_end > jend) win_end = jend;

        struct ytm_track t;
        memset(&t, 0, sizeof t);
        snprintf(t.id, sizeof t.id, "%s", id);
        t.is_atv = range_has(win_start, win_end, "MUSIC_VIDEO_TYPE_ATV");

        const char *tp = strstr(hit, "\"title\"");
        if (!tp || tp > win_end) {
            const char *scan = win_start;
            while ((scan = strstr(scan, "\"title\"")) && scan < hit) tp = scan, scan += 7;
        }
        if (tp && tp < win_end) {
            char c1[160] = "", c2[160] = "";
            const char *e1 = find_jstr_in(tp, win_end, "text", c1, sizeof c1);
            const char *e2 = find_jstr_in(tp, win_end, "simpleText", c2, sizeof c2);
            if (e1 && (!e2 || e1 < e2)) snprintf(t.title, sizeof t.title, "%s", c1);
            else if (e2) snprintf(t.title, sizeof t.title, "%s", c2);
        }
        if (!t.title[0]) {
            const char *q = strstr(win_start, "\"flexColumns\"");
            if (q && q < win_end) find_jstr_in(q, win_end, "text", t.title, sizeof t.title);
        }

        static const char *const akeys[] = { "\"longBylineText\"", "\"shortBylineText\"", "\"ownerText\"", "\"subtitle\"" };
        for (size_t k = 0; k < sizeof akeys / sizeof *akeys && !t.artist[0]; k++) {
            const char *ap = strstr(hit, akeys[k]);
            if (ap && ap < win_end) {
                if (!find_jstr_in(ap, win_end, "text", t.artist, sizeof t.artist))
                    find_jstr_in(ap, win_end, "simpleText", t.artist, sizeof t.artist);
            }
        }
        if (!t.artist[0] && t.title[0]) {
            const char *after = strstr(win_start, t.title);
            if (after && after < win_end) {
                after += strlen(t.title);
                char cand[96] = "";
                const char *fnxt = after;
                for (int hops = 0; hops < 4 && fnxt && fnxt < win_end; hops++) {
                    fnxt = find_jstr_in(fnxt, win_end, "text", cand, sizeof cand);
                    if (!fnxt) break;
                    if (cand[0] && strcasecmp(cand, t.title) && !is_sep_run(cand) && strcmp(cand, " & ") &&
                        !is_type_tag(cand) && !is_meta_run(cand)) {
                        snprintf(t.artist, sizeof t.artist, "%s", cand);
                        break;
                    }
                }
            }
        }
        trim_at_bullet(t.artist);
        ytm_clean_artist(t.artist);

        const char *lp = strstr(hit, "\"lengthText\"");
        if (lp && lp < win_end) {
            char dtxt[32] = "";
            if (find_jstr_in(lp, win_end, "simpleText", dtxt, sizeof dtxt) || find_jstr_in(lp, win_end, "text", dtxt, sizeof dtxt))
                t.dur_s = parse_dur_text(dtxt);
        }
        if (!t.dur_s) {
            long ls = find_jlong_in(hit, win_end, "lengthSeconds", 0);
            if (ls > 0 && ls < 86400) t.dur_s = (int)ls;
        }
        if (!t.dur_s) {
            const char *q = strstr(win_start, "\"flexColumns\"");
            if (q && q < win_end) {
                char cand[32] = "";
                const char *fnxt = q;
                for (int hops = 0; hops < 12 && fnxt && fnxt < win_end && !t.dur_s; hops++) {
                    fnxt = find_jstr_in(fnxt, win_end, "text", cand, sizeof cand);
                    if (!fnxt) break;
                    if (is_dur_str(cand)) {
                        int d = parse_dur_text(cand);
                        if (d > 0 && d < 86400) t.dur_s = d;
                    }
                }
            }
        }

        snprintf(t.thumb, sizeof t.thumb, "https://i.ytimg.com/vi/%s/hqdefault.jpg", id);
        tidy_col(t.title);
        tidy_col(t.artist);
        if (t.title[0]) rows[n++] = t;
        p = nxt;
    }
    return n;
}

/* ---- UTF-8-safe normalization and scoring for Spotify -> YouTube Music track matching ---- */
static void norm_str(const char *in, char *out, size_t cap) {
    if (!cap) return;
    size_t o = 0;
    int prev_sp = 1;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p && o + 4 < cap; p++) {
        /* Curly apostrophes U+2018/U+2019: strip just like ASCII apostrophe */
        if (p[0] == 0xE2 && p[1] == 0x80 && (p[2] == 0x98 || p[2] == 0x99)) { p += 2; continue; }
        /* En-dash / Em-dash / Bullet: treat as word separator */
        if (p[0] == 0xE2 && p[1] == 0x80 && (p[2] == 0x93 || p[2] == 0x94 || p[2] == 0xA2)) {
            p += 2;
            if (!prev_sp) { out[o++] = ' '; prev_sp = 1; }
            continue;
        }
        /* NBSP U+00A0: treat as word separator */
        if (p[0] == 0xC2 && p[1] == 0xA0) {
            p += 1;
            if (!prev_sp) { out[o++] = ' '; prev_sp = 1; }
            continue;
        }
        if (*p >= 0x80) {
            out[o++] = (char)*p;
            prev_sp = 0;
        } else if (*p == '\'') {
            continue;
        } else if (isalnum(*p)) {
            out[o++] = (char)tolower(*p);
            prev_sp = 0;
        } else {
            if (!prev_sp) { out[o++] = ' '; prev_sp = 1; }
        }
    }
    while (o > 0 && out[o - 1] == ' ') o--;
    out[o] = 0;
}

/* Extracts the base title before " - ", " (", or " [" metadata suffixes (only if >= 2 non-space chars precede it). */
static void core_title(const char *in, char *out, size_t cap) {
    char tmp[192];
    snprintf(tmp, sizeof tmp, "%s", in ? in : "");
    size_t non_sp = 0;
    for (char *p = tmp; *p; p++) {
        if (*p != ' ') non_sp++;
        if (non_sp >= 2 &&
            ((p[0] == ' ' && p[1] == '-' && p[2] == ' ') ||
             (p[0] == ' ' && (p[1] == '(' || p[1] == '[')))) {
            *p = 0;
            break;
        }
    }
    norm_str(tmp, out, cap);
}

/* Whole-word / whole-phrase match inside a norm_str() string (avoids "live" matching "alive", "cover" matching "discover"). */
static int has_word(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; (p = strstr(p, needle)); p++) {
        if ((p == hay || p[-1] == ' ') && (p[nl] == 0 || p[nl] == ' ')) return 1;
    }
    return 0;
}

static int count_words(const char *s) {
    int n = 0, in_w = 0;
    for (; s && *s; s++) {
        if (*s == ' ') in_w = 0;
        else if (!in_w) { in_w = 1; n++; }
    }
    return n;
}

static int word_overlap_pct(const char *req, const char *cand) {
    char buf[192];
    snprintf(buf, sizeof buf, "%s", req ? req : "");
    int total = 0, hit = 0;
    for (char *p = buf; *p; ) {
        while (*p == ' ') p++;
        if (!*p) break;
        char *e = p;
        while (*e && *e != ' ') e++;
        char save = *e;
        *e = 0;
        total++;
        if (has_word(cand, p)) hit++;
        *e = save;
        p = e;
    }
    return total > 0 ? (hit * 100) / total : 0;
}

/* Splits Spotify multi-artist strings ("Post Malone, Swae Lee" / "A & B" / "A feat. B") into normalized artist tokens. */
static int split_artists(const char *artist, char parts[4][96]) {
    if (!artist || !artist[0]) return 0;
    char tmp[160];
    snprintf(tmp, sizeof tmp, "%s", artist);
    int n = 0;
    char *s = tmp;
    while (*s && n < 4) {
        char *sep = NULL;
        size_t slen = 0;
        for (char *p = s; *p; p++) {
            if (*p == ',' || *p == ';' || *p == '&') { sep = p; slen = 1; break; }
            if (!strncasecmp(p, " feat. ", 7)) { sep = p; slen = 7; break; }
            if (!strncasecmp(p, " feat ", 6))  { sep = p; slen = 6; break; }
            if (!strncasecmp(p, " ft. ", 5))   { sep = p; slen = 5; break; }
            if (!strncasecmp(p, " ft ", 4))    { sep = p; slen = 4; break; }
        }
        if (sep) *sep = 0;
        norm_str(s, parts[n], 96);
        if (parts[n][0]) n++;
        if (!sep) break;
        s = sep + slen;
    }
    return n;
}

static int score_candidate(const struct ytm_track *t, const char *artist, const char *title, long dur_ms, int rank) {
    char rt_full[192], rt_core[192], ra_full[160], ct_full[192], ct_core[192], ca_full[160];
    norm_str(title, rt_full, sizeof rt_full);
    core_title(title, rt_core, sizeof rt_core);
    norm_str(artist, ra_full, sizeof ra_full);
    norm_str(t->title, ct_full, sizeof ct_full);
    core_title(t->title, ct_core, sizeof ct_core);
    norm_str(t->artist, ca_full, sizeof ca_full);

    int score = 0;

    /* 1. Title similarity */
    if (rt_full[0] && ct_full[0]) {
        if (!strcmp(ct_full, rt_full)) {
            score += 65;
        } else if (rt_core[0] && ct_core[0] && !strcmp(ct_core, rt_core)) {
            score += 55;
            int extra = count_words(ct_full) - count_words(rt_full);
            if (extra > 0) score -= (extra * 3 > 18) ? 18 : extra * 3;
        } else if ((strlen(rt_core) >= 3 && has_word(ct_full, rt_core)) ||
                   (strlen(ct_core) >= 3 && has_word(rt_full, ct_core))) {
            score += 35;
        } else {
            int pct = word_overlap_pct(rt_core[0] ? rt_core : rt_full, ct_full);
            if (pct >= 75) score += 30;
            else if (pct >= 50) score += 15;
            else if (pct == 0) score -= 50;
            else score -= 15;
        }
    }

    /* 2. Artist similarity (multi-artist aware; does NOT reward cover channels putting artist in title) */
    char parts[4][96];
    int na = split_artists(artist, parts);
    if (na > 0) {
        int primary_in_artist = 0, any_in_artist = 0;
        if (ca_full[0]) {
            if (!strcmp(ca_full, parts[0])) { score += 55; primary_in_artist = any_in_artist = 1; }
            else if (has_word(ca_full, parts[0]) || (strlen(parts[0]) >= 4 && strstr(ca_full, parts[0]))) {
                score += 45; primary_in_artist = any_in_artist = 1;
            }
            int extra_hits = 0;
            for (int i = 1; i < na; i++) {
                if (has_word(ca_full, parts[i]) || has_word(ct_full, parts[i])) {
                    if (has_word(ca_full, parts[i])) any_in_artist = 1;
                    if (extra_hits < 2) { score += 8; extra_hits++; }
                }
            }
            if (!primary_in_artist && any_in_artist) score += 25;
            if (!any_in_artist) {
                /* Candidate has a completely different artist (likely cover/karaoke/tribute/wrong song) */
                score -= 40;
            }
        } else if (has_word(ct_full, parts[0])) {
            score += 15;
        }
    }

    /* 3. Strong non-vocal / karaoke / cover / parody penalties (only when NOT requested by Spotify) */
    static const char *const hard_kill[] = {
        "instrumental", "karaoke", "backing track", "backing", "no vocals", "without vocals",
        "vocal version", "vocals only", "acapella", "a cappella", "minus one", "type beat",
        "made popular by", "originally performed by", "in the style of", "party tyme",
        "tribute", "lullaby", "8 bit", "8bit", "midi", "music box", "orchestral",
        "symphonic", "string quartet", "piano version", "piano cover", "guitar cover",
        "violin cover", "cello cover", "acoustic cover", "ai cover", "parody", "mashup"
    };
    for (size_t i = 0; i < sizeof hard_kill / sizeof *hard_kill; i++) {
        const char *w = hard_kill[i];
        int req_has = has_word(rt_full, w) || has_word(ra_full, w);
        if (!req_has && (has_word(ct_full, w) || has_word(ca_full, w))) score -= 85;
    }

    /* 4. Unwanted alternate versions / edits / covers (only when NOT requested in Spotify title) */
    static const char *const alt_pen[] = {
        "cover", "remix", "slowed", "sped up", "speed up", "nightcore", "8d", "reverb",
        "bass boosted", "lofi", "lo fi", "techno", "deep house", "hardstyle", "phonk",
        "unplugged", "acoustic", "piano", "guitar", "violin", "orchestra", "demo",
        "ringtone", "club mix", "extended mix", "dub mix", "trump", "oiia", "vocal"
    };
    for (size_t i = 0; i < sizeof alt_pen / sizeof *alt_pen; i++) {
        const char *w = alt_pen[i];
        if (!has_word(rt_full, w) && !has_word(ra_full, w) && has_word(ct_full, w)) score -= 45;
    }

    /* 5. Live performance penalty (word-boundary safe: won't penalize "Alive" or "Deliver") */
    static const char *const live_pen[] = { "live", "concert", "tiny desk", "live session" };
    for (size_t i = 0; i < sizeof live_pen / sizeof *live_pen; i++) {
        if (!has_word(rt_full, live_pen[i]) && has_word(ct_full, live_pen[i])) score -= 30;
    }

    /* 6. Cover-factory artist names */
    static const char *const bad_art[] = {
        "karaoke", "party tyme", "tribute", "lullaby", "backing", "instrumental",
        "unplugged", "covers", "midi", "piano", "acoustic", "orchestra", "music box", "soundalike"
    };
    for (size_t i = 0; i < sizeof bad_art / sizeof *bad_art; i++) {
        if (!has_word(ra_full, bad_art[i]) && has_word(ca_full, bad_art[i])) score -= 70;
    }

    /* 7. Duration agreement */
    if (dur_ms > 0 && t->dur_s > 0) {
        long diff = labs((long)t->dur_s * 1000L - dur_ms);
        if (diff <= 3500) score += 25;
        else if (diff <= 8000) score += 18;
        else if (diff <= 15000) score += 10;
        else if (diff > 90000) score -= 35;
        else if (diff > 45000) score -= 18;
    }

    /* 8. Official studio Audio Track Version (ATV) + YouTube Music top-rank tie-breaker */
    if (t->is_atv) score += 15;
    if (rank == 0) score += 12;
    else if (rank == 1) score += 6;
    else if (rank == 2) score += 3;

    return score;
}

int ytm_pick_best_match(const struct ytm_track *rows, int n, const char *artist, const char *title,
                        long dur_ms, int *best_score) {
    int best = -1, bscore = -99999;
    for (int i = 0; i < n; i++) {
        int sc = score_candidate(&rows[i], artist ? artist : "", title ? title : "", dur_ms, i);
        if (sc > bscore) { bscore = sc; best = i; }
    }
    if (best_score) *best_score = bscore;
    return best;
}

#ifndef YTM_NO_NET

static void safe_fn(char *s) {
    for (; *s; s++)
        if (strchr("/\\:*?\"<>|=|", *s)) *s = '_';
}

void ytm_prefs_get(const char *dir, int *quality, int *endless) {
    int q = 2, e = 1;
    char path[256], line[128];
    snprintf(path, sizeof path, "%s/ytm_prefs.txt", dir);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
        int v;
        if (sscanf(line, "quality=%d", &v) == 1 && v >= 0 && v <= 2) q = v;
        if (sscanf(line, "endless=%d", &v) == 1) e = !!v;
    }
    if (f) fclose(f);
    if (quality) *quality = q;
    if (endless) *endless = e;
}

static void ytm_prefs_save(const char *dir, int quality, int endless) {
    char path[256];
    snprintf(path, sizeof path, "%s/ytm_prefs.txt", dir);
    FILE *f = fopen(path, "w");
    if (f) { fprintf(f, "quality=%d\nendless=%d\n", quality, endless); fclose(f); }
}

/* ---- Google TV Device Code OAuth ---- */
struct ytm_tokens {
    char access[1024];
    char refresh[1024];
    char device_code[512];
    char user_code[32];
    char verify_url[128];
    long long expires_at;
};

static int ytm_tok_load(const char *dir, struct ytm_tokens *t) {
    memset(t, 0, sizeof *t);
    char path[256], line[1200];
    snprintf(path, sizeof path, "%s/ytm_auth.txt", dir);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "access=", 7)) snprintf(t->access, sizeof t->access, "%s", line + 7);
        else if (!strncmp(line, "refresh=", 8)) snprintf(t->refresh, sizeof t->refresh, "%s", line + 8);
        else if (!strncmp(line, "device=", 7)) snprintf(t->device_code, sizeof t->device_code, "%s", line + 7);
        else if (!strncmp(line, "user_code=", 10)) snprintf(t->user_code, sizeof t->user_code, "%s", line + 10);
        else if (!strncmp(line, "verify_url=", 11)) snprintf(t->verify_url, sizeof t->verify_url, "%s", line + 11);
        else if (!strncmp(line, "expires=", 8)) t->expires_at = atoll(line + 8);
    }
    fclose(f);
    return t->refresh[0] != 0;
}

static void ytm_tok_save(const char *dir, const struct ytm_tokens *t) {
    char path[256], tmp[264];
    snprintf(path, sizeof path, "%s/ytm_auth.txt", dir);
    snprintf(tmp, sizeof tmp, "%s/ytm_auth.txt.tmp", dir);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "access=%s\nrefresh=%s\ndevice=%s\nuser_code=%s\nverify_url=%s\nexpires=%lld\n",
            t->access, t->refresh, t->device_code, t->user_code, t->verify_url, t->expires_at);
    fclose(f);
    rename(tmp, path);
}

static int ytm_get_bearer(const char *dir, char *out, size_t cap) {
    struct ytm_tokens t;
    if (!ytm_tok_load(dir, &t) || !t.refresh[0]) return 0;
    long long now = (long long)time(NULL);
    if (t.access[0] && t.expires_at > now + 60) {
        snprintf(out, cap, "%s", t.access);
        return 1;
    }
    char body[1536], resp[4096];
    snprintf(body, sizeof body, "client_id=%s&client_secret=%s&refresh_token=%s&grant_type=refresh_token",
             YTM_TV_CLIENT_ID, YTM_TV_CLIENT_SECRET, t.refresh);
    const char *hdrs[] = { "Content-Type: application/x-www-form-urlencoded", NULL };
    size_t len = 0;
    if (http_request("https://oauth2.googleapis.com/token", hdrs, body, resp, sizeof resp, &len) == 200) {
        if (find_jstr_in(resp, resp + len, "access_token", t.access, sizeof t.access)) {
            long exp = find_jlong_in(resp, resp + len, "expires_in", 3500);
            t.expires_at = now + (exp > 120 ? exp : 3500);
            ytm_tok_save(dir, &t);
            snprintf(out, cap, "%s", t.access);
            return 1;
        }
    }
    return 0;
}

static long innertube_post(const char *endpoint, const char *body, const char *bearer, char *out, size_t cap, size_t *len) {
    char url[256], auth[1100];
    snprintf(url, sizeof url, "%s?key=%s&prettyPrint=false", endpoint, YTM_API_KEY);
    const char *hdrs[5];
    int n = 0;
    hdrs[n++] = "Content-Type: application/json";
    hdrs[n++] = strstr(endpoint, "music.youtube.com") ? "Origin: https://music.youtube.com" : "Origin: https://www.youtube.com";
    if (bearer && bearer[0]) {
        snprintf(auth, sizeof auth, "Authorization: Bearer %s", bearer);
        hdrs[n++] = auth;
    }
    hdrs[n] = NULL;
    return http_request(url, hdrs, body, out, cap, len);
}

struct ytm_cov_item { char path[400], url[256]; };
struct ytm_cov_batch { int n; struct ytm_cov_item items[32]; };
static void *ytm_cover_thread(void *arg) {
    struct ytm_cov_batch *b = arg;
    char *img = malloc(256 * 1024);
    void *keep = NULL;
    for (int i = 0; img && i < b->n; i++) {
        if (!access(b->items[i].path, F_OK)) continue;
        size_t ilen = 0;
        if (http_fetch(&keep, b->items[i].url, img, 256 * 1024, &ilen) == 200 && ilen > 100) {
            FILE *cf = fopen(b->items[i].path, "wb");
            if (cf) { fwrite(img, 1, ilen, cf); fclose(cf); chmod(b->items[i].path, 0644); }
        }
    }
    http_keep_close(&keep);
    free(img);
    free(b);
    return NULL;
}

/* Writes tracks to <dir>/ytmusic.list, ytmusic.parts, ytmusic.sources, and caches covers asynchronously. */
static int ytm_write_list(const char *dir, const char *source_name, const struct ytm_track *rows, int n) {
    char path[300], tmp[310], cdir[300];
    snprintf(cdir, sizeof cdir, "%s/ytmcovers", dir);
    mkdir(cdir, 0755);

    snprintf(tmp, sizeof tmp, "%s/ytmusic.list.tmp", dir);
    snprintf(path, sizeof path, "%s/ytmusic.list", dir);
    FILE *fl = fopen(tmp, "w");
    char ptmp[310], ppath[300];
    snprintf(ptmp, sizeof ptmp, "%s/ytmusic.parts.tmp", dir);
    snprintf(ppath, sizeof ppath, "%s/ytmusic.parts", dir);
    FILE *fp = fopen(ptmp, "w");
    if (!fl || !fp) { if (fl) fclose(fl); if (fp) fclose(fp); return -1; }

    struct ytm_cov_batch *cb = calloc(1, sizeof *cb);
    int written = 0;
    for (int i = 0; i < n && written < YTM_MAX_TRACKS; i++) {
        char name[256];
        int has_distinct_artist = rows[i].artist[0] && strcasecmp(rows[i].artist, rows[i].title) != 0;
        if (has_distinct_artist) snprintf(name, sizeof name, "%s - %s", rows[i].artist, rows[i].title);
        else snprintf(name, sizeof name, "%s", rows[i].title);
        tidy_col(name);
        fprintf(fl, "%s=ytm://%s\n", name, rows[i].id);
        fprintf(fp, "%s\t%s\t%s\n", has_distinct_artist ? rows[i].artist : "YouTube Music", rows[i].title, source_name);
        if (cb && cb->n < 32 && rows[i].thumb[0]) {
            char safe[256];
            snprintf(safe, sizeof safe, "%s", name);
            safe_fn(safe);
            snprintf(cb->items[cb->n].path, sizeof cb->items[0].path, "%s/%s.jpg", cdir, safe);
            snprintf(cb->items[cb->n].url, sizeof cb->items[0].url, "%s", rows[i].thumb);
            if (access(cb->items[cb->n].path, F_OK)) cb->n++;
        }
        written++;
    }
    fclose(fl);
    fclose(fp);
    rename(tmp, path);
    rename(ptmp, ppath);

    snprintf(path, sizeof path, "%s/ytmusic.sources", dir);
    FILE *fs = fopen(path, "w");
    if (fs) { fprintf(fs, "%s\t%d\n", source_name, written); fclose(fs); }

    if (cb && cb->n > 0) {
        pthread_t th;
        if (!pthread_create(&th, NULL, ytm_cover_thread, cb)) pthread_detach(th);
        else free(cb);
    } else free(cb);
    return written;
}

int ytm_resolve_stream(const char *uri, int quality, char *out_url, size_t url_cap,
                       char *title, size_t title_cap, int *is_hls, long *dur_ms,
                       char *codec_out, size_t codec_cap) {
    char vid[16];
    if (!ytm_extract_video_id(uri, vid)) return -1;
    if (is_hls) *is_hls = 0;
    if (dur_ms) *dur_ms = 0;
    if (codec_out && codec_cap) codec_out[0] = 0;

    static const struct { const char *name, *ver, *extra; } clients[] = {
        { "IOS",        "20.10.4", "\"deviceMake\":\"Apple\",\"deviceModel\":\"iPhone16,2\",\"osName\":\"iPhone\",\"osVersion\":\"18.3.1\"" },
        { "ANDROID_VR", "1.60.19", "\"androidSdkVersion\":32,\"osName\":\"Android\",\"osVersion\":\"12L\"" },
        { "ANDROID_MUSIC", "7.29.52", "\"androidSdkVersion\":34,\"osName\":\"Android\",\"osVersion\":\"14\"" },
        { "TVHTML5_SIMPLY_EMBEDDED_PLAYER", "2.0", "\"deviceMake\":\"Sony\",\"deviceModel\":\"PS5\"" }
    };
    /* Preferred AAC itags by quality: 0=saver(139,140), 1=standard(140,139), 2=high(141,140,139) */
    static const int pref[3][3] = { { 139, 140, 141 }, { 140, 139, 141 }, { 141, 140, 139 } };
    int q = quality < 0 ? 0 : quality > 2 ? 2 : quality;

    char *json = malloc(512 * 1024);
    if (!json) return -1;
    int rc = -1;

    for (size_t c = 0; c < sizeof clients / sizeof *clients && rc != 0; c++) {
        char req[1024];
        snprintf(req, sizeof req,
                 "{\"context\":{\"client\":{\"clientName\":\"%s\",\"clientVersion\":\"%s\",%s,\"hl\":\"en\",\"gl\":\"US\"}},"
                 "\"videoId\":\"%s\",\"contentCheckOk\":true,\"racyCheckOk\":true}",
                 clients[c].name, clients[c].ver, clients[c].extra, vid);
        size_t len = 0;
        if (innertube_post(YTM_BASE "/player", req, NULL, json, 512 * 1024, &len) != 200 || len < 64) continue;
        const char *end = json + len;

        /* Extract title & author if requested */
        if (title && title_cap) {
            char ti[160] = "", au[96] = "";
            const char *vd = strstr(json, "\"videoDetails\"");
            if (vd) {
                find_jstr_in(vd, end, "title", ti, sizeof ti);
                find_jstr_in(vd, end, "author", au, sizeof au);
                ytm_clean_artist(au);
                if (au[0] && ti[0]) snprintf(title, title_cap, "%s - %s", au, ti);
                else if (ti[0]) snprintf(title, title_cap, "%s", ti);
                const char *ls = strstr(vd, "\"lengthSeconds\":\"");
                if (ls && dur_ms) *dur_ms = atol(ls + 17) * 1000L;
            }
        }

        /* 1. Try direct AAC M4A adaptiveFormats matching preferred itag */
        const char *af = strstr(json, "\"adaptiveFormats\"");
        if (af) {
            for (int k = 0; k < 3 && rc != 0; k++) {
                char pat[24];
                snprintf(pat, sizeof pat, "\"itag\":%d,", pref[q][k]);
                const char *hit = strstr(af, pat);
                if (!hit) continue;
                const char *obj_end = strchr(hit, '}');
                if (!obj_end || obj_end > end) obj_end = end;
                if (find_jstr_in(hit, obj_end, "url", out_url, url_cap) && !strncmp(out_url, "http", 4)) {
                    if (is_hls) *is_hls = 0;
                    if (codec_out && codec_cap)
                        snprintf(codec_out, codec_cap, "AAC %dk", pref[q][k] == 141 ? 256 : pref[q][k] == 140 ? 128 : 48);
                    const char *ad = strstr(hit, "\"approxDurationMs\":\"");
                    if (ad && ad < obj_end && dur_ms && !*dur_ms) *dur_ms = atol(ad + 20);
                    rc = 0;
                }
            }
        }

        /* 2. Fallback: HLS manifest URL (supported natively by hls_aac.c) */
        if (rc != 0) {
            char hls[1024] = "";
            if (find_jstr_in(json, end, "hlsManifestUrl", hls, sizeof hls) && !strncmp(hls, "http", 4)) {
                snprintf(out_url, url_cap, "%s", hls);
                if (is_hls) *is_hls = 1;
                if (codec_out && codec_cap) snprintf(codec_out, codec_cap, "HLS AAC");
                rc = 0;
            }
        }
    }
    free(json);
    return rc;
}

static int ytm_search_pick(char *json, size_t jcap, const char *query, const char *params,
                           const char *artist, const char *title, long dur_ms,
                           char out_id[16], int *out_score) {
    char qesc[600], body[1024];
    jesc(qesc, 0, sizeof qesc, query);
    snprintf(body, sizeof body,
             "{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20261201.01.00\",\"hl\":\"en\",\"gl\":\"US\"}},"
             "\"query\":%s%s%s%s}",
             qesc, (params && params[0]) ? ",\"params\":\"" : "", (params && params[0]) ? params : "",
             (params && params[0]) ? "\"" : "");
    size_t len = 0;
    if (innertube_post(YTM_MUSIC_BASE "/search", body, NULL, json, jcap, &len) != 200) return -1;
    struct ytm_track rows[15];
    int n = ytm_parse_tracks_json(json, rows, 15);
    if (n <= 0) return -1;
    int sc = -99999;
    int best = ytm_pick_best_match(rows, n, artist, title, dur_ms, &sc);
    if (best < 0) return -1;
    snprintf(out_id, 16, "%s", rows[best].id);
    if (out_score) *out_score = sc;
    return 0;
}

int ytm_match_track(const char *artist, const char *title, long dur_ms, char out_id[16]) {
    char *json = malloc(384 * 1024);
    if (!json) return -1;

    static const char *const SONGS_PARAMS = "EgWKAQIIAWoKEAMQBBAJEAoQBQ%3D%3D";
    char best_id[16] = "";
    int best_sc = -99999;

    /* Pass 1: Full artist + title under YouTube Music official Songs filter */
    char q1[300];
    snprintf(q1, sizeof q1, "%s %s", artist ? artist : "", title ? title : "");
    char id1[16] = "";
    int sc1 = -99999;
    if (ytm_search_pick(json, 384 * 1024, q1, SONGS_PARAMS, artist, title, dur_ms, id1, &sc1) == 0) {
        snprintf(best_id, sizeof best_id, "%s", id1);
        best_sc = sc1;
    }

    /* Pass 2: If Pass 1 wasn't a strong match, retry with primary artist + cleaned core title (drops remaster/feat clutter) */
    if (best_sc < 95) {
        char parts[4][96], ct[192], q2[300], id2[16] = "";
        int na = split_artists(artist, parts);
        core_title(title, ct, sizeof ct);
        snprintf(q2, sizeof q2, "%s %s", na > 0 ? parts[0] : (artist ? artist : ""), ct[0] ? ct : (title ? title : ""));
        if (strcasecmp(q2, q1) != 0) {
            int sc2 = -99999;
            if (ytm_search_pick(json, 384 * 1024, q2, SONGS_PARAMS, artist, title, dur_ms, id2, &sc2) == 0 && sc2 > best_sc) {
                snprintf(best_id, sizeof best_id, "%s", id2);
                best_sc = sc2;
            }
        }
    }

    /* Pass 3: Rare/indie fallback outside Songs-only shelf if both filtered passes scored poorly */
    if (best_sc < 30) {
        char parts[4][96], ct[192], q3[320], id3[16] = "";
        int na = split_artists(artist, parts);
        core_title(title, ct, sizeof ct);
        snprintf(q3, sizeof q3, "%s %s official audio", na > 0 ? parts[0] : (artist ? artist : ""), ct[0] ? ct : (title ? title : ""));
        int sc3 = -99999;
        if (ytm_search_pick(json, 384 * 1024, q3, "", artist, title, dur_ms, id3, &sc3) == 0 && sc3 > best_sc) {
            snprintf(best_id, sizeof best_id, "%s", id3);
            best_sc = sc3;
        }
    }

    free(json);
    if (!best_id[0]) return -1;
    snprintf(out_id, 16, "%s", best_id);
    return 0;
}

int ytm_related_tracks(const char *dir, const char *video_id, struct ytm_track *rows, int max) {
    char bearer[1024] = "", body[512];
    ytm_get_bearer(dir, bearer, sizeof bearer);
    snprintf(body, sizeof body,
             "{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20261201.01.00\",\"hl\":\"en\",\"gl\":\"US\"}},"
             "\"videoId\":\"%s\",\"playlistId\":\"RDAMVM%s\"}", video_id, video_id);
    char *json = malloc(384 * 1024);
    if (!json) return 0;
    size_t len = 0;
    int n = 0;
    if (innertube_post(YTM_MUSIC_BASE "/next", body, bearer[0] ? bearer : NULL, json, 384 * 1024, &len) == 200)
        n = ytm_parse_tracks_json(json, rows, max);
    free(json);
    return n;
}

static size_t tracks_to_json(const struct ytm_track *rows, int n, char *out, size_t cap) {
    size_t o = 0;
    out[o++] = '[';
    for (int i = 0; i < n && o + 600 < cap; i++) {
        o += (size_t)snprintf(out + o, cap - o, "%s{\"id\":", i ? "," : "");
        o = jesc(out, o, cap, rows[i].id);
        o += (size_t)snprintf(out + o, cap - o, ",\"title\":");
        o = jesc(out, o, cap, rows[i].title);
        o += (size_t)snprintf(out + o, cap - o, ",\"artist\":");
        o = jesc(out, o, cap, rows[i].artist);
        o += (size_t)snprintf(out + o, cap - o, ",\"dur\":%d,\"thumb\":", rows[i].dur_s);
        o = jesc(out, o, cap, rows[i].thumb);
        o += (size_t)snprintf(out + o, cap - o, "}");
    }
    out[o++] = ']';
    out[o] = 0;
    return o;
}

int ytm_web_op(const char *dir, const char *op, char *body, char *out, size_t cap) {
    char *f[4] = { "", "", "", "" };
    int nf = 0;
    for (char *p = body; p && nf < 4; nf++) {
        char *nl = strchr(p, '\n');
        f[nf] = p;
        if (nl) { *nl = 0; if (nl > p && nl[-1] == '\r') nl[-1] = 0; }
        p = nl ? nl + 1 : NULL;
    }

    if (!strcmp(op, "catalog")) return (int)ytm_catalog_json(out, cap);

    if (!strcmp(op, "status")) {
        struct ytm_tokens t;
        int signed_in = ytm_tok_load(dir, &t);
        int quality = 2, endless = 1;
        ytm_prefs_get(dir, &quality, &endless);
        size_t o = (size_t)snprintf(out, cap, "{\"signed_in\":%s,\"quality\":%d,\"endless\":%s,\"pending_code\":",
                                    signed_in ? "true" : "false", quality, endless ? "true" : "false");
        o = jesc(out, o, cap, (!signed_in && t.user_code[0]) ? t.user_code : "");
        o += (size_t)snprintf(out + o, cap - o, ",\"verify_url\":");
        o = jesc(out, o, cap, (!signed_in && t.verify_url[0]) ? t.verify_url : "https://www.google.com/device");
        o += (size_t)snprintf(out + o, cap - o, "}");
        return (int)o;
    }

    if (!strcmp(op, "prefs")) {
        int q = atoi(f[0]), e = atoi(f[1]);
        if (q < 0) q = 0;
        if (q > 2) q = 2;
        ytm_prefs_save(dir, q, !!e);
        return snprintf(out, cap, "{\"ok\":true,\"quality\":%d,\"endless\":%s}", q, e ? "true" : "false");
    }

    if (!strcmp(op, "auth_start")) {
        char req[256], resp[4096];
        snprintf(req, sizeof req, "client_id=%s&scope=http://gdata.youtube.com%%20https://www.googleapis.com/auth/youtube", YTM_TV_CLIENT_ID);
        const char *hdrs[] = { "Content-Type: application/x-www-form-urlencoded", NULL };
        size_t len = 0;
        long st = http_request("https://oauth2.googleapis.com/device/code", hdrs, req, resp, sizeof resp, &len);
        if (st != 200) return -snprintf(out, cap, "{\"error\":\"Google device code service did not answer (HTTP %ld)\"}", st);
        struct ytm_tokens t;
        memset(&t, 0, sizeof t);
        find_jstr_in(resp, resp + len, "device_code", t.device_code, sizeof t.device_code);
        find_jstr_in(resp, resp + len, "user_code", t.user_code, sizeof t.user_code);
        if (!find_jstr_in(resp, resp + len, "verification_url", t.verify_url, sizeof t.verify_url))
            snprintf(t.verify_url, sizeof t.verify_url, "https://www.google.com/device");
        if (!t.device_code[0] || !t.user_code[0])
            return -snprintf(out, cap, "{\"error\":\"Google returned an unexpected device-code response\"}");
        ytm_tok_save(dir, &t);
        size_t o = (size_t)snprintf(out, cap, "{\"user_code\":");
        o = jesc(out, o, cap, t.user_code);
        o += (size_t)snprintf(out + o, cap - o, ",\"verification_url\":");
        o = jesc(out, o, cap, t.verify_url);
        o += (size_t)snprintf(out + o, cap - o, "}");
        return (int)o;
    }

    if (!strcmp(op, "auth_poll")) {
        struct ytm_tokens t;
        ytm_tok_load(dir, &t);
        if (!t.device_code[0]) return -snprintf(out, cap, "{\"error\":\"No active sign-in code\"}");
        char req[1024], resp[4096];
        snprintf(req, sizeof req,
                 "client_id=%s&client_secret=%s&device_code=%s&grant_type=urn:ietf:params:oauth:grant-type:device_code",
                 YTM_TV_CLIENT_ID, YTM_TV_CLIENT_SECRET, t.device_code);
        const char *hdrs[] = { "Content-Type: application/x-www-form-urlencoded", NULL };
        size_t len = 0;
        long st = http_request("https://oauth2.googleapis.com/token", hdrs, req, resp, sizeof resp, &len);
        if (st == 200 && find_jstr_in(resp, resp + len, "access_token", t.access, sizeof t.access)) {
            find_jstr_in(resp, resp + len, "refresh_token", t.refresh, sizeof t.refresh);
            long exp = find_jlong_in(resp, resp + len, "expires_in", 3500);
            t.expires_at = (long long)time(NULL) + (exp > 120 ? exp : 3500);
            t.device_code[0] = t.user_code[0] = 0;
            ytm_tok_save(dir, &t);
            return snprintf(out, cap, "{\"signed_in\":true}");
        }
        char err[64] = "";
        find_jstr_in(resp, resp + len, "error", err, sizeof err);
        if (!err[0] || !strcmp(err, "authorization_pending") || !strcmp(err, "slow_down"))
            return snprintf(out, cap, "{\"signed_in\":false,\"pending\":true}");
        return snprintf(out, cap, "{\"signed_in\":false,\"pending\":false,\"error\":\"%s\"}", err);
    }

    if (!strcmp(op, "auth_logout")) {
        char path[256];
        snprintf(path, sizeof path, "%s/ytm_auth.txt", dir);
        remove(path);
        return snprintf(out, cap, "{\"signed_in\":false}");
    }

    if (!strcmp(op, "playlists")) {
        char bearer[1024] = "";
        if (!ytm_get_bearer(dir, bearer, sizeof bearer))
            return snprintf(out, cap, "[{\"id\":\"LM\",\"title\":\"Liked Music (Sign in to sync)\",\"sub\":\"Sign in via TV code\"}]");
        char *json = malloc(512 * 1024);
        if (!json) return -snprintf(out, cap, "{\"error\":\"out of memory\"}");
        size_t o = (size_t)snprintf(out, cap, "[{\"id\":\"LM\",\"title\":\"Liked Music\",\"sub\":\"Your YouTube Music Likes\"}");
        static const char *const bids[] = { "FEplaylist_aggregation", "FElibrary" };
        char seen[64][48]; int ns = 0;
        for (int b = 0; b < 2 && ns == 0; b++) {
            char req[320];
            snprintf(req, sizeof req,
                     "{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",\"clientVersion\":\"7.20260707.07.00\","
                     "\"deviceMake\":\"Sony\",\"deviceModel\":\"PS5\",\"hl\":\"en\",\"gl\":\"US\"}},"
                     "\"browseId\":\"%s\"}", bids[b]);
            size_t len = 0;
            if (innertube_post(YTM_BASE "/browse", req, bearer, json, 512 * 1024, &len) != 200) continue;
            const char *p = json, *end = json + len;
            while (ns < 64) {
                char bid[56] = "";
                const char *nxt = find_jstr_in(p, end, "browseId", bid, sizeof bid);
                if (!nxt) break;
                const char *hit = nxt - strlen(bid) - 2;
                p = nxt;
                if (strncmp(bid, "VL", 2) || strlen(bid) <= 4) continue;
                const char *pid = bid + 2;
                int dup = !strcmp(pid, "WL") || !strcmp(pid, "LM");
                for (int i = 0; i < ns && !dup; i++) if (!strcmp(seen[i], pid)) dup = 1;
                if (dup) continue;
                snprintf(seen[ns++], 48, "%s", pid);
                char title[128] = "";
                const char *w = (hit - json > 800) ? hit - 800 : json;
                const char *tp = strstr(hit, "\"title\"");
                if (tp && tp < end && tp - hit < 1200) {
                    if (!find_jstr_in(tp, end, "text", title, sizeof title))
                        find_jstr_in(tp, end, "simpleText", title, sizeof title);
                }
                if (!title[0]) find_jstr_in(w, hit + 600 < end ? hit + 600 : end, "simpleText", title, sizeof title);
                if (!title[0]) snprintf(title, sizeof title, "Playlist %s", pid);
                if (o + 300 < cap) {
                    o += (size_t)snprintf(out + o, cap - o, ",{\"id\":");
                    o = jesc(out, o, cap, pid);
                    o += (size_t)snprintf(out + o, cap - o, ",\"title\":");
                    o = jesc(out, o, cap, title);
                    o += (size_t)snprintf(out + o, cap - o, ",\"sub\":\"Saved Playlist\"}");
                }
            }
        }
        free(json);
        o += (size_t)snprintf(out + o, cap - o, "]");
        return (int)o;
    }

    if (!strcmp(op, "search")) {
        char qesc[512], req[1024];
        jesc(qesc, 0, sizeof qesc, f[0]);
        const char *mode = f[1][0] ? f[1] : "songs";
        const char *params = !strcmp(mode, "podcasts") ? "EgWKAQJYAWoKEAMQBBAJEAoQBQ%3D%3D"
                           : !strcmp(mode, "all")      ? ""
                           :                             "EgWKAQIIAWoKEAMQBBAJEAoQBQ%3D%3D";
        snprintf(req, sizeof req,
                 "{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20261201.01.00\",\"hl\":\"en\",\"gl\":\"US\"}},"
                 "\"query\":%s%s%s%s}", qesc, params[0] ? ",\"params\":\"" : "", params, params[0] ? "\"" : "");
        char *json = malloc(512 * 1024);
        if (!json) return -snprintf(out, cap, "{\"error\":\"out of memory\"}");
        size_t len = 0;
        long st = innertube_post(YTM_MUSIC_BASE "/search", req, NULL, json, 512 * 1024, &len);
        if (st != 200) { free(json); return -snprintf(out, cap, "{\"error\":\"YouTube Music search failed (HTTP %ld)\"}", st); }
        struct ytm_track rows[30];
        int n = ytm_parse_tracks_json(json, rows, 30);
        free(json);
        return (int)tracks_to_json(rows, n, out, cap);
    }

    if (!strcmp(op, "load_mood")) {
        const char *mid = f[0], *cc = f[1][0] ? f[1] : "US";
        const char *query = mid, *label = mid;
        for (size_t i = 0; i < sizeof YTM_MOODS / sizeof *YTM_MOODS; i++) {
            if (!strcmp(YTM_MOODS[i].id, mid)) { query = YTM_MOODS[i].query; label = YTM_MOODS[i].label; break; }
        }
        char qbuf[256], qesc[512], req[1024];
        if (!strncmp(mid, "chart:", 6)) {
            snprintf(qbuf, sizeof qbuf, "top songs music chart %s 2026 official audio", mid + 6);
            query = qbuf;
            label = mid;
        }
        jesc(qesc, 0, sizeof qesc, query);
        snprintf(req, sizeof req,
                 "{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20261201.01.00\",\"hl\":\"en\",\"gl\":\"%.*s\"}},"
                 "\"query\":%s,\"params\":\"EgWKAQIIAWoKEAMQBBAJEAoQBQ%%3D%%3D\"}", 2, cc, qesc);
        char *json = malloc(512 * 1024);
        if (!json) return -snprintf(out, cap, "{\"error\":\"out of memory\"}");
        size_t len = 0;
        long st = innertube_post(YTM_MUSIC_BASE "/search", req, NULL, json, 512 * 1024, &len);
        if (st != 200) { free(json); return -snprintf(out, cap, "{\"error\":\"YouTube Music did not answer (HTTP %ld)\"}", st); }
        struct ytm_track rows[40];
        int n = ytm_parse_tracks_json(json, rows, 40);
        free(json);
        if (!n) return -snprintf(out, cap, "{\"error\":\"No tracks found for this mood/genre\"}");
        int w = ytm_write_list(dir, label, rows, n);
        return snprintf(out, cap, "{\"ok\":true,\"tracks\":%d,\"source\":\"%s\"}", w, label);
    }

    if (!strcmp(op, "load_playlist") || !strcmp(op, "load_url")) {
        char pid[128] = "", vid[16] = "";
        const char *label = f[1][0] ? f[1] : "YouTube Music";
        struct ytm_track *rows = calloc(120, sizeof *rows);
        if (!rows) return -snprintf(out, cap, "{\"error\":\"out of memory\"}");
        int n = 0;
        if (ytm_extract_playlist_id(f[0], pid, sizeof pid)) {
            char bearer[1024] = "", req[768];
            ytm_get_bearer(dir, bearer, sizeof bearer);
            char *json = malloc(768 * 1024);
            if (json) {
                if (!strncmp(pid, "RD", 2)) {
                    snprintf(req, sizeof req,
                             "{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20261201.01.00\",\"hl\":\"en\",\"gl\":\"US\"}},"
                             "\"playlistId\":\"%s\"}", pid);
                    size_t len = 0;
                    if (innertube_post(YTM_MUSIC_BASE "/next", req, bearer[0] ? bearer : NULL, json, 768 * 1024, &len) == 200)
                        n = ytm_parse_tracks_json(json, rows, 120);
                } else {
                    snprintf(req, sizeof req,
                             "{\"context\":{\"client\":{\"clientName\":\"%s\",\"clientVersion\":\"%s\",\"hl\":\"en\",\"gl\":\"US\"}},"
                             "\"browseId\":\"VL%s\"}",
                             bearer[0] ? "TVHTML5" : "WEB_REMIX",
                             bearer[0] ? "7.20260707.07.00" : "1.20261201.01.00", pid);
                    size_t len = 0;
                    const char *ep = bearer[0] ? YTM_BASE "/browse" : YTM_MUSIC_BASE "/browse";
                    if (innertube_post(ep, req, bearer[0] ? bearer : NULL, json, 768 * 1024, &len) == 200)
                        n = ytm_parse_tracks_json(json, rows, 120);
                }
                free(json);
            }
        } else if (ytm_extract_video_id(f[0], vid)) {
            /* Single track + seed related mix! */
            snprintf(rows[0].id, sizeof rows[0].id, "%s", vid);
            snprintf(rows[0].title, sizeof rows[0].title, "%s", f[1][0] ? f[1] : vid);
            snprintf(rows[0].artist, sizeof rows[0].artist, "%s", f[2][0] ? f[2] : "YouTube Music");
            snprintf(rows[0].thumb, sizeof rows[0].thumb, "https://i.ytimg.com/vi/%s/hqdefault.jpg", vid);
            n = 1;
            struct ytm_track rel[24];
            int rn = ytm_related_tracks(dir, vid, rel, 24);
            for (int i = 0; i < rn && n < 25; i++)
                if (strcmp(rel[i].id, vid)) rows[n++] = rel[i];
        }
        if (!n) { free(rows); return -snprintf(out, cap, "{\"error\":\"Could not read playlist or song (private playlists require TV sign-in)\"}"); }
        int w = ytm_write_list(dir, label, rows, n);
        free(rows);
        return snprintf(out, cap, "{\"ok\":true,\"tracks\":%d,\"source\":\"%s\"}", w, label);
    }

    return -snprintf(out, cap, "{\"error\":\"unknown ytm operation\"}");
}
#endif
