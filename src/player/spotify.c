// Spotify Web API + OAuth2 PKCE + Vibe Tuner + Standalone/Bridge Resolver (see spotify.h).
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "spotify.h"
#include "ytmusic.h"
#include "jsmin.h"
#ifndef SP_NO_NET
#include <pthread.h>
#include "audio_stream.h"
#endif

#define SP_API "https://api.spotify.com/v1"
#define SP_MAX_TRACKS 1200

struct sp_cat { const char *id, *label, *group, *query; };
static const struct sp_cat SP_CATALOG[] = {
    /* 12 Driving Moods & Vibes */
    { "night-drive",  "Night Drive (Vice City)", "mood",  "synthwave outrun night drive" },
    { "high-energy",  "High Energy / Chase",     "mood",  "high energy chase trap drum and bass" },
    { "chill-cruise", "Chill & Cruise",          "mood",  "chill cruise smooth electronic lofi" },
    { "sunset-beach", "Sunset Beach",            "mood",  "sunset beach tropical house chill" },
    { "rainy-night",  "Rainy Neon Night",        "mood",  "rainy night jazzhop chill beats" },
    { "road-trip",    "Highway Road Trip",       "mood",  "road trip classic rock sing along" },
    { "party-club",   "Party & Club",            "mood",  "club banger dance party hits" },
    { "workout",      "Workout & Beast Mode",    "mood",  "workout hip hop gym pump" },
    { "focus",        "Deep Focus",              "mood",  "deep focus instrumental ambient" },
    { "throwback-80", "80s Vice Classics",       "era",   "80s new wave synthpop classic hits" },
    { "throwback-90", "90s Golden Era",          "era",   "90s hip hop west coast east coast classics" },
    { "throwback-00", "2000s Club & R&B",        "era",   "2000s hip hop rnb club classics" },
    /* 24 Music Types / Genres */
    { "hip-hop",       "Hip-Hop & Rap",          "genre", "hip hop rap hits" },
    { "pop",           "Pop",                    "genre", "today top pop hits" },
    { "rock",          "Rock",                   "genre", "rock anthems classics" },
    { "classic-rock",  "Classic Rock",           "genre", "classic rock legends 70s 80s" },
    { "electronic",    "Electronic / EDM",       "genre", "electronic edm dance hits" },
    { "house",         "House",                  "genre", "deep house tech house groovy" },
    { "techno",        "Techno",                 "genre", "techno underground peak time" },
    { "drum-and-bass", "Drum & Bass",            "genre", "drum and bass liquid neurofunk" },
    { "lofi",          "Lo-Fi & Chillhop",       "genre", "lofi beats chillhop instrumental" },
    { "jazz",          "Jazz",                   "genre", "jazz smooth classic blue note" },
    { "classical",     "Classical",              "genre", "classical essential orchestra piano" },
    { "r-n-b",         "R&B & Soul",             "genre", "rnb soul modern classic grooves" },
    { "metal",         "Metal",                  "genre", "heavy metal thrash modern metal" },
    { "indie",         "Indie & Alternative",    "genre", "indie rock alternative hits" },
    { "latin",         "Latin & Reggaeton",      "genre", "reggaeton latin hits perreo" },
    { "afrobeats",     "Afrobeats",              "genre", "afrobeats amapiano vibes" },
    { "synthwave",     "Synthwave / Retrowave",  "genre", "synthwave retrowave kavinsky midnight" },
    { "funk",          "Funk & Disco",           "genre", "funk disco 70s groove classics" },
    { "punk",          "Punk & Pop Punk",        "genre", "punk rock pop punk classics" },
    { "k-pop",         "K-Pop",                  "genre", "kpop hits 2026" },
    { "country",       "Country",                "genre", "country road classics modern" },
    { "blues",         "Blues",                  "genre", "electric blues guitar classics" },
    { "reggae",        "Reggae & Dub",           "genre", "reggae roots dub classics" },
    { "soundtrack",    "Soundtrack & Gaming",    "genre", "epic cinema gaming soundtrack score" },
};

int sp_is_uri(const char *url) {
    if (!url) return 0;
    if (!strncmp(url, "spotify:track:", 14)) return 1;
    const char *h = strstr(url, "://");
    if (!h) return 0;
    h += 3;
    return !strncasecmp(h, "open.spotify.com/", 17) || !strncasecmp(h, "play.spotify.com/", 17);
}

int sp_parse_track_uri(const char *uri, char id[32], char *artist, size_t acap,
                       char *title, size_t tcap, long *dur_ms) {
    if (!uri || strncmp(uri, "spotify:track:", 14)) return 0;
    const char *p = uri + 14;
    const char *b1 = strchr(p, '|');
    size_t idl = b1 ? (size_t)(b1 - p) : strlen(p);
    if (!idl || idl >= 32) return 0;
    memcpy(id, p, idl); id[idl] = 0;
    if (artist && acap) artist[0] = 0;
    if (title && tcap) title[0] = 0;
    if (dur_ms) *dur_ms = 0;
    if (!b1) return 1;
    const char *a = b1 + 1, *b2 = strchr(a, '|');
    if (artist && acap) snprintf(artist, acap, "%.*s", b2 ? (int)(b2 - a) : (int)strlen(a), a);
    if (!b2) return 1;
    const char *t = b2 + 1, *b3 = strchr(t, '|');
    if (title && tcap) snprintf(title, tcap, "%.*s", b3 ? (int)(b3 - t) : (int)strlen(t), t);
    if (b3 && dur_ms) *dur_ms = atol(b3 + 1);
    return 1;
}

int sp_parse_web_url(const char *url, char kind[16], char id[32]) {
    if (!url || !kind || !id) return 0;
    kind[0] = id[0] = 0;
    if (strncmp(url, "spotify:", 8) != 0 && !sp_is_uri(url)) return 0;
    static const char *const kinds[] = { "playlist", "album", "artist", "track" };
    for (size_t i = 0; i < 4; i++) {
        char pat[24];
        snprintf(pat, sizeof pat, "/%s/", kinds[i]);
        const char *p = strstr(url, pat);
        if (!p) {
            snprintf(pat, sizeof pat, "spotify:%s:", kinds[i]);
            p = strstr(url, pat);
        }
        if (!p) continue;
        p += strlen(pat);
        size_t n = strcspn(p, "?&#/|\r\n ");
        if (n >= 16 && n < 32) {
            snprintf(kind, 16, "%s", kinds[i]);
            memcpy(id, p, n); id[n] = 0;
            return 1;
        }
    }
    return 0;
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

size_t sp_catalog_json(char *out, size_t cap) {
    size_t o = (size_t)snprintf(out, cap, "{\"items\":[");
    for (size_t i = 0; i < sizeof SP_CATALOG / sizeof *SP_CATALOG && o + 180 < cap; i++) {
        o += (size_t)snprintf(out + o, cap - o, "%s{\"id\":", i ? "," : "");
        o = jesc(out, o, cap, SP_CATALOG[i].id);
        o += (size_t)snprintf(out + o, cap - o, ",\"label\":");
        o = jesc(out, o, cap, SP_CATALOG[i].label);
        o += (size_t)snprintf(out + o, cap - o, ",\"group\":");
        o = jesc(out, o, cap, SP_CATALOG[i].group);
        o += (size_t)snprintf(out + o, cap - o, "}");
    }
    o += (size_t)snprintf(out + o, cap - o,
        "],\"energies\":[\"low\",\"medium\",\"high\"],\"tempos\":[\"chill\",\"cruise\",\"fast\"],"
        "\"decades\":[\"all\",\"80s\",\"90s\",\"2000s\",\"2010s\",\"2020s\"]}");
    return o;
}

static void tidy_col(char *s) {
    char *o = s;
    for (unsigned char *p = (unsigned char *)s; *p; p++) {
        if (p[0] == 0xC2 && p[1] == 0xA0) { *o++ = ' '; p++; } /* UTF-8 NBSP -> space */
        else if (*p == '\t' || *p == '\n' || *p == '\r' || *p == '=' || *p == '|') *o++ = ' ';
        else *o++ = (char)*p;
    }
    *o = 0;
}

static int sp_parse_one_track(const char *obj, struct sp_track *out, int allow_explicit) {
    obj = js_ws(obj);
    if (!obj || *obj != '{') return 0;
    if (js_true(js_get(obj, "is_local"))) return 0;

    /* Unwrap 2026 /playlists/.../items ("item") or legacy /tracks & /me/tracks ("track"). */
    const char *trk = obj;
    const char *inner = js_ws(js_get(obj, "item"));
    if (!inner || *inner != '{') inner = js_ws(js_get(obj, "track"));
    if (inner && *inner == '{') trk = inner;
    if (js_true(js_get(trk, "is_local"))) return 0;

    struct sp_track t;
    memset(&t, 0, sizeof t);
    t.is_explicit = js_true(js_get(trk, "explicit")) || js_true(js_get(trk, "isExplicit"));
    if (t.is_explicit && !allow_explicit) return 0;

    char uri[96] = "";
    js_get_str(trk, "uri", uri, sizeof uri);
    if (!strncmp(uri, "spotify:local:", 14)) return 0;
    if (!js_get_str(trk, "id", t.id, sizeof t.id) || !t.id[0]) {
        const char *col = strrchr(uri, ':');
        if (col && col[1] && strlen(col + 1) < sizeof t.id) snprintf(t.id, sizeof t.id, "%s", col + 1);
    }
    if (!t.id[0]) return 0;

    if (!js_get_str(trk, "name", t.title, sizeof t.title) || !t.title[0])
        js_get_str(trk, "title", t.title, sizeof t.title);
    if (!t.title[0]) return 0;

    const char *arts = js_get(trk, "artists");
    if (arts && *js_ws(arts) == '[') {
        size_t o = 0;
        int na = 0;
        for (const char *a = js_first(arts); a && na < 3; a = js_next(a)) {
            char an[64] = "";
            if (js_get_str(a, "name", an, sizeof an) && an[0]) {
                o += (size_t)snprintf(t.artist + o, sizeof t.artist - o, "%s%s", na ? ", " : "", an);
                na++;
            }
        }
    }
    if (!t.artist[0]) js_get_str(trk, "subtitle", t.artist, sizeof t.artist);
    if (!t.artist[0]) {
        const char *sh = js_get(trk, "show");
        if (sh) js_get_str(sh, "name", t.artist, sizeof t.artist);
    }

    t.dur_ms = (long)js_num(js_get(trk, "duration_ms"), 0);
    if (!t.dur_ms) t.dur_ms = (long)js_num(js_get(trk, "duration"), 0);

    const char *alb = js_get(trk, "album");
    const char *imgs = alb ? js_get(alb, "images") : js_get(trk, "images");
    const char *img0 = imgs ? js_first(imgs) : NULL;
    if (img0) js_get_str(img0, "url", t.art, sizeof t.art);

    tidy_col(t.artist);
    tidy_col(t.title);
    if (!t.title[0]) return 0;
    *out = t;
    return 1;
}

static int sp_parse_track_array(const char *arr, struct sp_track *rows, int n, int max, int allow_explicit) {
    for (const char *el = js_first(arr); el && n < max; el = js_next(el)) {
        struct sp_track t;
        if (!sp_parse_one_track(el, &t, allow_explicit)) continue;
        int dup = 0;
        for (int i = 0; i < n; i++) if (!strcmp(rows[i].id, t.id)) { dup = 1; break; }
        if (!dup) rows[n++] = t;
    }
    return n;
}

int sp_parse_tracks_json(const char *json, struct sp_track *rows, int max, int allow_explicit) {
    if (!json || !rows || max <= 0) return 0;
    const char *root = js_ws(json);
    if (!root || *root != '{') return 0;

    const char *arr = NULL;
    const char *items = js_ws(js_get(root, "items"));
    if (items && *items == '[') arr = items;
    else if (items && *items == '{') arr = js_ws(js_get(items, "items"));
    if (!arr || *arr != '[') {
        const char *trks = js_ws(js_get(root, "tracks"));
        if (trks && *trks == '[') arr = trks;
        else if (trks && *trks == '{') arr = js_ws(js_get(trks, "items"));
    }
    if (!arr || *arr != '[') arr = js_ws(js_get(root, "trackList"));
    if (arr && *arr == '[') return sp_parse_track_array(arr, rows, 0, max, allow_explicit);

    struct sp_track single;
    if (sp_parse_one_track(root, &single, allow_explicit)) { rows[0] = single; return 1; }
    return 0;
}

int sp_parse_embed_html(const char *html, struct sp_track *rows, int max, int allow_explicit) {
    if (!html || !rows || max <= 0) return 0;
    const char *p = strstr(html, "__NEXT_DATA__");
    const char *j = p ? strchr(p, '>') : NULL;
    if (j) j = js_ws(j + 1);
    if (!j || *j != '{') j = js_ws(html);

    const char *ent = js_get(js_get(js_get(js_get(js_get(j, "props"), "pageProps"), "state"), "data"), "entity");
    char fallback_art[256] = "";
    if (ent) {
        const char *src0 = js_first(js_get(js_get(ent, "coverArt"), "sources"));
        if (src0) js_get_str(src0, "url", fallback_art, sizeof fallback_art);
        int n = sp_parse_tracks_json(ent, rows, max, allow_explicit);
        if (n > 0) {
            if (fallback_art[0])
                for (int i = 0; i < n; i++) if (!rows[i].art[0]) snprintf(rows[i].art, sizeof rows[i].art, "%s", fallback_art);
            return n;
        }
    }
    const char *tl = strstr(html, "\"trackList\"");
    if (tl) {
        const char *arr = strchr(tl + 11, '[');
        if (arr) return sp_parse_track_array(arr, rows, 0, max, allow_explicit);
    }
    return 0;
}

#ifndef SP_NO_NET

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

static void url_enc(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (; *in && o + 4 < cap; in++) {
        unsigned char c = (unsigned char)*in;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out[o++] = (char)c;
        else o += (size_t)snprintf(out + o, 4, "%%%02X", c);
    }
    out[o] = 0;
}

static void safe_fn(char *s) {
    for (; *s; s++)
        if (strchr("/\\:*?\"<>|=|", *s)) *s = '_';
}

struct sp_auth {
    char client_id[96];
    char access[1024];
    char refresh[1024];
    char bridge_url[256];
    char user_name[96];
    long long expires_at;
    int quality;      /* 0=saver, 1=standard, 2=high */
    int explicit_ok;  /* 1=allow explicit tracks */
    int auto_radio;   /* 1=endless continuation */
};

static void sp_auth_load(const char *dir, struct sp_auth *a) {
    memset(a, 0, sizeof *a);
    a->quality = 2; a->explicit_ok = 1; a->auto_radio = 1;
    char path[256], line[1200];
    snprintf(path, sizeof path, "%s/spotify_auth.txt", dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "client_id=", 10)) snprintf(a->client_id, sizeof a->client_id, "%s", line + 10);
        else if (!strncmp(line, "access=", 7)) snprintf(a->access, sizeof a->access, "%s", line + 7);
        else if (!strncmp(line, "refresh=", 8)) snprintf(a->refresh, sizeof a->refresh, "%s", line + 8);
        else if (!strncmp(line, "bridge=", 7)) snprintf(a->bridge_url, sizeof a->bridge_url, "%s", line + 7);
        else if (!strncmp(line, "user=", 5)) snprintf(a->user_name, sizeof a->user_name, "%s", line + 5);
        else if (!strncmp(line, "expires=", 8)) a->expires_at = atoll(line + 8);
        else if (!strncmp(line, "quality=", 8)) a->quality = atoi(line + 8);
        else if (!strncmp(line, "explicit=", 9)) a->explicit_ok = atoi(line + 9) != 0;
        else if (!strncmp(line, "auto_radio=", 11)) a->auto_radio = atoi(line + 11) != 0;
    }
    fclose(f);
}

static void sp_auth_save(const char *dir, const struct sp_auth *a) {
    char path[256], tmp[264];
    snprintf(path, sizeof path, "%s/spotify_auth.txt", dir);
    snprintf(tmp, sizeof tmp, "%s/spotify_auth.txt.tmp", dir);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "client_id=%s\naccess=%s\nrefresh=%s\nbridge=%s\nuser=%s\nexpires=%lld\nquality=%d\nexplicit=%d\nauto_radio=%d\n",
            a->client_id, a->access, a->refresh, a->bridge_url, a->user_name,
            a->expires_at, a->quality, a->explicit_ok, a->auto_radio);
    fclose(f);
    rename(tmp, path);
}

static int sp_bearer(const char *dir, char *out, size_t cap) {
    struct sp_auth a;
    sp_auth_load(dir, &a);
    if (!a.refresh[0] && !a.access[0]) return 0;
    long long now = (long long)time(NULL);
    if (a.access[0] && a.expires_at > now + 60) {
        snprintf(out, cap, "%s", a.access);
        return 1;
    }
    if (!a.refresh[0] || !a.client_id[0]) return 0;
    char body[1536], resp[4096];
    snprintf(body, sizeof body, "grant_type=refresh_token&refresh_token=%s&client_id=%s", a.refresh, a.client_id);
    const char *hdrs[] = { "Content-Type: application/x-www-form-urlencoded", NULL };
    size_t len = 0;
    if (http_request("https://accounts.spotify.com/api/token", hdrs, body, resp, sizeof resp, &len) == 200) {
        if (find_jstr_in(resp, resp + len, "access_token", a.access, sizeof a.access)) {
            char nr[1024] = "";
            if (find_jstr_in(resp, resp + len, "refresh_token", nr, sizeof nr) && nr[0])
                snprintf(a.refresh, sizeof a.refresh, "%s", nr);
            long exp = find_jlong_in(resp, resp + len, "expires_in", 3500);
            a.expires_at = now + (exp > 120 ? exp : 3500);
            sp_auth_save(dir, &a);
            snprintf(out, cap, "%s", a.access);
            return 1;
        }
    }
    return 0;
}

static long sp_api_get(const char *dir, const char *path, char *out, size_t cap, size_t *len) {
    char bearer[1024] = "", url[1024], auth[1100];
    if (!sp_bearer(dir, bearer, sizeof bearer)) return 401;
    snprintf(url, sizeof url, "%s%s", !strncmp(path, "http", 4) ? "" : SP_API, path);
    snprintf(auth, sizeof auth, "Authorization: Bearer %s", bearer);
    const char *hdrs[] = { auth, "Accept: application/json", NULL };
    return http_request(url, hdrs, NULL, out, cap, len);
}

struct sp_cov_item { char path[400], url[256]; };
struct sp_cov_batch { int n; struct sp_cov_item items[32]; };
static void *sp_cover_thread(void *arg) {
    struct sp_cov_batch *b = arg;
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

static int sp_write_list(const char *dir, const char *source_name, const struct sp_track *rows, int n) {
    char path[300], tmp[310], cdir[300];
    snprintf(cdir, sizeof cdir, "%s/spcovers", dir);
    mkdir(cdir, 0755);

    snprintf(tmp, sizeof tmp, "%s/spotify.list.tmp", dir);
    snprintf(path, sizeof path, "%s/spotify.list", dir);
    FILE *fl = fopen(tmp, "w");
    char ptmp[310], ppath[300];
    snprintf(ptmp, sizeof ptmp, "%s/spotify.parts.tmp", dir);
    snprintf(ppath, sizeof ppath, "%s/spotify.parts", dir);
    FILE *fp = fopen(ptmp, "w");
    if (!fl || !fp) { if (fl) fclose(fl); if (fp) fclose(fp); return -1; }

    struct sp_cov_batch *cb = calloc(1, sizeof *cb);
    int written = 0;
    for (int i = 0; i < n && written < SP_MAX_TRACKS; i++) {
        char name[256];
        int has_distinct_artist = rows[i].artist[0] && strcasecmp(rows[i].artist, rows[i].title) != 0;
        if (has_distinct_artist) snprintf(name, sizeof name, "%s - %s", rows[i].artist, rows[i].title);
        else snprintf(name, sizeof name, "%s", rows[i].title);
        tidy_col(name);
        fprintf(fl, "%s=spotify:track:%s|%s|%s|%ld\n", name, rows[i].id,
                has_distinct_artist ? rows[i].artist : "Spotify", rows[i].title, rows[i].dur_ms);
        fprintf(fp, "%s\t%s\t%s\n", has_distinct_artist ? rows[i].artist : "Spotify", rows[i].title, source_name);
        if (cb && cb->n < 32 && rows[i].art[0]) {
            char safe[256];
            snprintf(safe, sizeof safe, "%s", name);
            safe_fn(safe);
            snprintf(cb->items[cb->n].path, sizeof cb->items[0].path, "%s/%s.jpg", cdir, safe);
            snprintf(cb->items[cb->n].url, sizeof cb->items[0].url, "%s", rows[i].art);
            if (access(cb->items[cb->n].path, F_OK)) cb->n++;
        }
        written++;
    }
    fclose(fl);
    fclose(fp);
    rename(tmp, path);
    rename(ptmp, ppath);

    snprintf(path, sizeof path, "%s/spotify.sources", dir);
    FILE *fs = fopen(path, "w");
    if (fs) { fprintf(fs, "%s\t%d\n", source_name, written); fclose(fs); }

    if (cb && cb->n > 0) {
        pthread_t th;
        if (!pthread_create(&th, NULL, sp_cover_thread, cb)) pthread_detach(th);
        else free(cb);
    } else free(cb);
    return written;
}

/* Looks up cached Spotify track ID -> YouTube video ID mapping in <dir>/sp_ytm_v2.cache.
 * (v2 cache automatically discards pre-v1.2.1 mismatches caused by the Songs-header parser bug.) */
static int sp_cache_get(const char *dir, const char *sp_id, char vid[16]) {
    char path[256], line[64];
    snprintf(path, sizeof path, "%s/sp_ytm_v2.cache", dir);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    size_t sl = strlen(sp_id);
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, sp_id, sl) && line[sl] == '\t') {
            snprintf(vid, 16, "%.*s", 11, line + sl + 1);
            fclose(f);
            return strlen(vid) == 11;
        }
    }
    fclose(f);
    return 0;
}

static void sp_cache_put(const char *dir, const char *sp_id, const char *vid) {
    char path[256];
    snprintf(path, sizeof path, "%s/sp_ytm_v2.cache", dir);
    FILE *f = fopen(path, "a");
    if (f) { fprintf(f, "%s\t%s\n", sp_id, vid); fclose(f); }
}

int sp_resolve(const char *dir, const char *uri, char *out_url, size_t url_cap,
               char *title, size_t title_cap, int *is_hls, int *is_mp4, long *dur_ms,
               char *codec_out, size_t codec_cap) {
    char sp_id[32], artist[96], song[160];
    long known_ms = 0;
    if (!sp_parse_track_uri(uri, sp_id, artist, sizeof artist, song, sizeof song, &known_ms)) return -1;
    if (is_hls) *is_hls = 0;
    if (is_mp4) *is_mp4 = 0;
    if (dur_ms) *dur_ms = known_ms;
    if (title && title_cap) {
        if (artist[0] && song[0]) snprintf(title, title_cap, "%s - %s", artist, song);
        else snprintf(title, title_cap, "%s", song[0] ? song : sp_id);
    }

    struct sp_auth a;
    sp_auth_load(dir, &a);

    /* Mode B: Optional user-hosted Spotify Companion Bridge / librespot relay */
    if (a.bridge_url[0] && (!strncmp(a.bridge_url, "http://", 7) || !strncmp(a.bridge_url, "https://", 8))) {
        const char *ph = strstr(a.bridge_url, "{uri}");
        if (ph) {
            snprintf(out_url, url_cap, "%.*sspotify:track:%s%s", (int)(ph - a.bridge_url), a.bridge_url, sp_id, ph + 5);
        } else {
            snprintf(out_url, url_cap, "%s%sspotify:track:%s", a.bridge_url, strchr(a.bridge_url, '?') ? "&uri=" : "?uri=", sp_id);
        }
        if (codec_out && codec_cap) snprintf(codec_out, codec_cap, "Spotify Bridge");
        return 0;
    }

    /* Mode A: Standalone on PS5 — match Spotify track to official YouTube Music audio stream */
    char vid[16] = "";
    if (!sp_cache_get(dir, sp_id, vid)) {
        if (ytm_match_track(artist, song, known_ms, vid) != 0) return -1;
        sp_cache_put(dir, sp_id, vid);
    }
    char ytm_uri[32];
    snprintf(ytm_uri, sizeof ytm_uri, "ytm://%s", vid);
    int hls = 0;
    long yms = 0;
    if (ytm_resolve_stream(ytm_uri, a.quality, out_url, url_cap, NULL, 0, &hls, &yms, codec_out, codec_cap) != 0)
        return -1;
    if (is_hls) *is_hls = hls;
    if (is_mp4) *is_mp4 = !hls;
    if (dur_ms && !*dur_ms && yms > 0) *dur_ms = yms;
    return 0;
}

/* Fallback loader when user hasn't signed into Spotify OAuth yet: populates authentic curated tracks
 * from our built-in YouTube Music search engine wrapped as Spotify entries so genres/moods/vibe tuner
 * work IMMEDIATELY out of the box! */
static int sp_load_via_search_fallback(const char *dir, const char *query, const char *label, char *out, size_t cap) {
    char body[512];
    snprintf(body, sizeof body, "%s\nsongs", query);
    char *tmp = malloc(128 * 1024);
    if (!tmp) return -snprintf(out, cap, "{\"error\":\"out of memory\"}");
    int r = ytm_web_op(dir, "search", body, tmp, 128 * 1024);
    if (r <= 0) { free(tmp); return -snprintf(out, cap, "{\"error\":\"Could not fetch tracks for this vibe\"}"); }
    struct sp_track *rows = calloc(40, sizeof *rows);
    int n = 0;
    const char *p = tmp, *end = tmp + r;
    while (rows && n < 40 && (p = strstr(p, "\"id\":\""))) {
        const char *obj_end = strchr(p, '}');
        if (!obj_end || obj_end > end) break;
        char vid[16] = "", ti[160] = "", ar[96] = "", th[256] = "";
        find_jstr_in(p, obj_end, "id", vid, sizeof vid);
        find_jstr_in(p, obj_end, "title", ti, sizeof ti);
        find_jstr_in(p, obj_end, "artist", ar, sizeof ar);
        find_jstr_in(p, obj_end, "thumb", th, sizeof th);
        const char *dp = strstr(p, "\"dur\":");
        if (vid[0] && ti[0]) {
            snprintf(rows[n].id, sizeof rows[n].id, "yt%s", vid);
            snprintf(rows[n].artist, sizeof rows[n].artist, "%s", ar[0] ? ar : "Spotify Radio");
            snprintf(rows[n].title, sizeof rows[n].title, "%s", ti);
            snprintf(rows[n].art, sizeof rows[n].art, "%s", th);
            rows[n].dur_ms = (dp && dp < obj_end) ? atol(dp + 6) * 1000L : 0;
            sp_cache_put(dir, rows[n].id, vid);
            n++;
        }
        p = obj_end + 1;
    }
    free(tmp);
    int w = rows && n ? sp_write_list(dir, label, rows, n) : 0;
    free(rows);
    if (!w) return -snprintf(out, cap, "{\"error\":\"No tracks returned\"}");
    return snprintf(out, cap, "{\"ok\":true,\"tracks\":%d,\"source\":\"%s\",\"mode\":\"standalone\"}", w, label);
}

int sp_web_op(const char *dir, const char *op, char *body, char *out, size_t cap) {
    char *f[6] = { "", "", "", "", "", "" };
    int nf = 0;
    for (char *p = body; p && nf < 6; nf++) {
        char *nl = strchr(p, '\n');
        f[nf] = p;
        if (nl) { *nl = 0; if (nl > p && nl[-1] == '\r') nl[-1] = 0; }
        p = nl ? nl + 1 : NULL;
    }

    if (!strcmp(op, "catalog")) return (int)sp_catalog_json(out, cap);

    if (!strcmp(op, "status")) {
        struct sp_auth a;
        sp_auth_load(dir, &a);
        int connected = a.refresh[0] != 0 || (a.access[0] != 0 && a.expires_at > (long long)time(NULL));
        size_t o = (size_t)snprintf(out, cap, "{\"connected\":%s,\"client_id\":", connected ? "true" : "false");
        o = jesc(out, o, cap, a.client_id);
        o += (size_t)snprintf(out + o, cap - o, ",\"user\":");
        o = jesc(out, o, cap, a.user_name);
        o += (size_t)snprintf(out + o, cap - o, ",\"bridge\":");
        o = jesc(out, o, cap, a.bridge_url);
        o += (size_t)snprintf(out + o, cap - o, ",\"quality\":%d,\"explicit\":%s,\"auto_radio\":%s}",
                              a.quality, a.explicit_ok ? "true" : "false", a.auto_radio ? "true" : "false");
        return (int)o;
    }

    if (!strcmp(op, "config")) {
        /* lines: client_id, bridge_url, quality, explicit_ok, auto_radio */
        struct sp_auth a;
        sp_auth_load(dir, &a);
        if (f[0][0]) snprintf(a.client_id, sizeof a.client_id, "%s", f[0]);
        snprintf(a.bridge_url, sizeof a.bridge_url, "%s", f[1]);
        if (f[2][0]) a.quality = atoi(f[2]);
        if (f[3][0]) a.explicit_ok = atoi(f[3]) != 0;
        if (f[4][0]) a.auto_radio = atoi(f[4]) != 0;
        sp_auth_save(dir, &a);
        return snprintf(out, cap, "{\"ok\":true}");
    }

    if (!strcmp(op, "exchange")) {
        /* lines: code, code_verifier, redirect_uri, client_id */
        struct sp_auth a;
        sp_auth_load(dir, &a);
        if (f[3][0]) snprintf(a.client_id, sizeof a.client_id, "%s", f[3]);
        if (!a.client_id[0] || !f[0][0] || !f[1][0] || !f[2][0])
            return -snprintf(out, cap, "{\"error\":\"Missing PKCE parameters\"}");
        char ecode[1024], ever[256], eredi[512], req[3072], resp[4096];
        url_enc(f[0], ecode, sizeof ecode);
        url_enc(f[1], ever, sizeof ever);
        url_enc(f[2], eredi, sizeof eredi);
        snprintf(req, sizeof req,
                 "client_id=%s&grant_type=authorization_code&code=%s&redirect_uri=%s&code_verifier=%s",
                 a.client_id, ecode, eredi, ever);
        const char *hdrs[] = { "Content-Type: application/x-www-form-urlencoded", NULL };
        size_t len = 0;
        long st = http_request("https://accounts.spotify.com/api/token", hdrs, req, resp, sizeof resp, &len);
        if (st != 200 || !find_jstr_in(resp, resp + len, "access_token", a.access, sizeof a.access)) {
            char edesc[160] = "";
            if (!find_jstr_in(resp, resp + len, "error_description", edesc, sizeof edesc))
                find_jstr_in(resp, resp + len, "error", edesc, sizeof edesc);
            if (edesc[0]) {
                for (char *q = edesc; *q; q++) if (*q == '"' || *q == '\\') *q = '\'';
                return -snprintf(out, cap, "{\"error\":\"Spotify token exchange failed (HTTP %ld: %s)\"}", st, edesc);
            }
            return -snprintf(out, cap, "{\"error\":\"Spotify token exchange failed (HTTP %ld)\"}", st);
        }
        find_jstr_in(resp, resp + len, "refresh_token", a.refresh, sizeof a.refresh);
        long exp = find_jlong_in(resp, resp + len, "expires_in", 3500);
        a.expires_at = (long long)time(NULL) + (exp > 120 ? exp : 3500);
        sp_auth_save(dir, &a);
        /* Fetch display name */
        char me[4096];
        if (sp_api_get(dir, "/me", me, sizeof me, &len) == 200) {
            find_jstr_in(me, me + len, "display_name", a.user_name, sizeof a.user_name);
            sp_auth_save(dir, &a);
        }
        size_t o = (size_t)snprintf(out, cap, "{\"connected\":true,\"user\":");
        o = jesc(out, o, cap, a.user_name);
        o += (size_t)snprintf(out + o, cap - o, "}");
        return (int)o;
    }

    if (!strcmp(op, "logout")) {
        struct sp_auth a;
        sp_auth_load(dir, &a);
        a.access[0] = a.refresh[0] = a.user_name[0] = 0;
        a.expires_at = 0;
        sp_auth_save(dir, &a);
        return snprintf(out, cap, "{\"connected\":false}");
    }

    if (!strcmp(op, "playlists")) {
        size_t o = (size_t)snprintf(out, cap,
            "[{\"id\":\"liked\",\"kind\":\"liked\",\"name\":\"Liked Songs\",\"sub\":\"Your Spotify Library\"},"
            "{\"id\":\"top_short\",\"kind\":\"top\",\"name\":\"Top Tracks (Recent)\",\"sub\":\"Last 4 Weeks\"},"
            "{\"id\":\"top_medium\",\"kind\":\"top\",\"name\":\"Top Tracks (6 Months)\",\"sub\":\"Medium Term\"},"
            "{\"id\":\"top_long\",\"kind\":\"top\",\"name\":\"Top Tracks (All Time)\",\"sub\":\"Long Term\"},"
            "{\"id\":\"recent\",\"kind\":\"recent\",\"name\":\"Recently Played\",\"sub\":\"Listening History\"}");
        char *json = malloc(512 * 1024);
        size_t len = 0;
        if (json && sp_api_get(dir, "/me/playlists?limit=50", json, 512 * 1024, &len) == 200) {
            const char *items = js_get(json, "items");
            for (const char *el = js_first(items); el && o + 320 < cap; el = js_next(el)) {
                char pid[48] = "", nm[128] = "", sub[96] = "Saved Playlist";
                if (!js_get_str(el, "id", pid, sizeof pid) || !pid[0]) continue;
                js_get_str(el, "name", nm, sizeof nm);
                if (!nm[0]) snprintf(nm, sizeof nm, "Playlist %s", pid);
                const char *cnt_obj = js_get(el, "items");
                if (!cnt_obj) cnt_obj = js_get(el, "tracks");
                long long total = cnt_obj ? js_num(js_get(cnt_obj, "total"), -1) : -1;
                if (total >= 0) snprintf(sub, sizeof sub, "Saved Playlist · %lld tracks", total);
                o += (size_t)snprintf(out + o, cap - o, ",{\"id\":");
                o = jesc(out, o, cap, pid);
                o += (size_t)snprintf(out + o, cap - o, ",\"kind\":\"playlist\",\"name\":");
                o = jesc(out, o, cap, nm);
                o += (size_t)snprintf(out + o, cap - o, ",\"sub\":");
                o = jesc(out, o, cap, sub);
                o += (size_t)snprintf(out + o, cap - o, "}");
            }
        }
        free(json);
        o += (size_t)snprintf(out + o, cap - o, "]");
        return (int)o;
    }

    if (!strcmp(op, "load_playlist") || !strcmp(op, "load_liked") || !strcmp(op, "load_top") || !strcmp(op, "load_recent")) {
        struct sp_auth a;
        sp_auth_load(dir, &a);
        const char *label = f[1][0] ? f[1] : "Spotify";
        enum { SP_BUF = 1024 * 1024 };
        char *json = malloc(SP_BUF);
        struct sp_track *rows = calloc(100, sizeof *rows);
        if (!json || !rows) { free(json); free(rows); return -snprintf(out, cap, "{\"error\":\"out of memory\"}"); }

        int n = 0;
        long st1 = 0, st2 = 0, st3 = 0;
        size_t len = 0;
        if (!strcmp(op, "load_playlist")) {
            char ep[256];
            /* 1. Spotify 2026 Web API: /playlists/{id}/items (limit=50 keeps JSON well under 1 MB) */
            snprintf(ep, sizeof ep, "/playlists/%s/items?limit=50", f[0]);
            st1 = sp_api_get(dir, ep, json, SP_BUF, &len);
            if (st1 == 200) n = sp_parse_tracks_json(json, rows, 100, a.explicit_ok);
            /* Paginate a second page (tracks 51..100) if available */
            if (st1 == 200 && n > 0 && n < 100 && js_get(json, "next") && *js_ws(js_get(json, "next")) == '"') {
                snprintf(ep, sizeof ep, "/playlists/%s/items?limit=50&offset=50", f[0]);
                if (sp_api_get(dir, ep, json, SP_BUF, &len) == 200) {
                    struct sp_track *more = calloc(50, sizeof *more);
                    int m = more ? sp_parse_tracks_json(json, more, 50, a.explicit_ok) : 0;
                    for (int i = 0; i < m && n < 100; i++) rows[n++] = more[i];
                    free(more);
                }
            }
            /* 2. Legacy Web API fallback: /playlists/{id}/tracks */
            if (!n) {
                snprintf(ep, sizeof ep, "/playlists/%s/tracks?limit=50", f[0]);
                st2 = sp_api_get(dir, ep, json, SP_BUF, &len);
                if (st2 == 200) n = sp_parse_tracks_json(json, rows, 100, a.explicit_ok);
            }
            /* 3. Full playlist object fallback: /playlists/{id} */
            if (!n) {
                snprintf(ep, sizeof ep, "/playlists/%s", f[0]);
                long stp = sp_api_get(dir, ep, json, SP_BUF, &len);
                if (stp == 200) n = sp_parse_tracks_json(json, rows, 100, a.explicit_ok);
            }
            /* 4. Public Spotify embed fallback (works for Spotify-owned & followed playlists restricted in 2026 Personal tier!) */
            if (!n) {
                char embed[160];
                snprintf(embed, sizeof embed, "https://open.spotify.com/embed/playlist/%s", f[0]);
                void *keep = NULL;
                st3 = http_fetch(&keep, embed, json, SP_BUF, &len);
                http_keep_close(&keep);
                if (st3 == 200) n = sp_parse_embed_html(json, rows, 100, a.explicit_ok);
            }
        } else {
            char ep[256];
            if (!strcmp(op, "load_liked")) { snprintf(ep, sizeof ep, "/me/tracks?limit=50"); label = "Spotify Liked Songs"; }
            else if (!strcmp(op, "load_recent")) { snprintf(ep, sizeof ep, "/me/player/recently-played?limit=50"); label = "Spotify Recently Played"; }
            else {
                const char *tr = !strcmp(f[0], "top_short") ? "short_term" : !strcmp(f[0], "top_long") ? "long_term" : "medium_term";
                snprintf(ep, sizeof ep, "/me/top/tracks?time_range=%s&limit=50", tr);
                label = "Spotify Top Tracks";
            }
            st1 = sp_api_get(dir, ep, json, SP_BUF, &len);
            if (st1 != 200) {
                free(json); free(rows);
                return -snprintf(out, cap, "{\"error\":\"Connect your Spotify account first (HTTP %ld)\"}", st1);
            }
            n = sp_parse_tracks_json(json, rows, 100, a.explicit_ok);
        }

        free(json);
        int w = n ? sp_write_list(dir, label, rows, n) : 0;
        free(rows);
        if (!w) return -snprintf(out, cap, "{\"error\":\"Playlist had no playable tracks (items=%ld, tracks=%ld, embed=%ld)\"}", st1, st2, st3);
        return snprintf(out, cap, "{\"ok\":true,\"tracks\":%d,\"source\":\"%s\"}", w, label);
    }

    if (!strcmp(op, "load_mood") || !strcmp(op, "load_vibe") || !strcmp(op, "search")) {
        /* load_mood: f[0]=catalog_id; load_vibe: f[0]=genre, f[1]=energy, f[2]=tempo, f[3]=decade; search: f[0]=query */
        struct sp_auth a;
        sp_auth_load(dir, &a);
        char query[320] = "", label[128] = "Spotify Mix";
        if (!strcmp(op, "load_mood")) {
            snprintf(query, sizeof query, "%s", f[0]);
            snprintf(label, sizeof label, "Spotify: %s", f[0]);
            for (size_t i = 0; i < sizeof SP_CATALOG / sizeof *SP_CATALOG; i++) {
                if (!strcmp(SP_CATALOG[i].id, f[0])) {
                    snprintf(query, sizeof query, "%s", SP_CATALOG[i].query);
                    snprintf(label, sizeof label, "%s", SP_CATALOG[i].label);
                    break;
                }
            }
        } else if (!strcmp(op, "load_vibe")) {
            snprintf(query, sizeof query, "%s %s %s %s",
                     f[0][0] ? f[0] : "electronic",
                     !strcmp(f[1], "high") ? "energetic upbeat" : !strcmp(f[1], "low") ? "chill calm" : "",
                     !strcmp(f[2], "fast") ? "fast bpm" : !strcmp(f[2], "chill") ? "slow" : "",
                     (f[3][0] && strcmp(f[3], "all")) ? f[3] : "");
            snprintf(label, sizeof label, "Vibe: %s (%s)", f[0][0] ? f[0] : "Custom", f[1][0] ? f[1] : "medium");
        } else {
            snprintf(query, sizeof query, "%s", f[0]);
            snprintf(label, sizeof label, "Search: %s", f[0]);
        }

        /* Try Spotify Web API first if user is connected; fall back seamlessly to standalone catalog search! */
        char enc[640], ep[768];
        url_enc(query, enc, sizeof enc);
        snprintf(ep, sizeof ep, "/search?q=%s&type=track&limit=40", enc);
        char *json = malloc(1024 * 1024);
        size_t len = 0;
        if (json && sp_api_get(dir, ep, json, 1024 * 1024, &len) == 200) {
            struct sp_track *rows = calloc(40, sizeof *rows);
            int n = rows ? sp_parse_tracks_json(json, rows, 40, a.explicit_ok) : 0;
            free(json);
            if (!strcmp(op, "search")) {
                size_t o = 0;
                out[o++] = '[';
                for (int i = 0; i < n && o + 600 < cap; i++) {
                    o += (size_t)snprintf(out + o, cap - o, "%s{\"id\":", i ? "," : "");
                    o = jesc(out, o, cap, rows[i].id);
                    o += (size_t)snprintf(out + o, cap - o, ",\"artist\":");
                    o = jesc(out, o, cap, rows[i].artist);
                    o += (size_t)snprintf(out + o, cap - o, ",\"title\":");
                    o = jesc(out, o, cap, rows[i].title);
                    o += (size_t)snprintf(out + o, cap - o, ",\"dur\":%ld,\"art\":", rows[i].dur_ms / 1000);
                    o = jesc(out, o, cap, rows[i].art);
                    o += (size_t)snprintf(out + o, cap - o, "}");
                }
                out[o++] = ']'; out[o] = 0;
                free(rows);
                return (int)o;
            }
            int w = n ? sp_write_list(dir, label, rows, n) : 0;
            free(rows);
            if (w > 0) return snprintf(out, cap, "{\"ok\":true,\"tracks\":%d,\"source\":\"%s\",\"mode\":\"spotify\"}", w, label);
        } else {
            free(json);
        }
        if (!strcmp(op, "search")) {
            char sb[400];
            snprintf(sb, sizeof sb, "%s\nsongs", query);
            return ytm_web_op(dir, "search", sb, out, cap);
        }
        return sp_load_via_search_fallback(dir, query, label, out, cap);
    }

    if (!strcmp(op, "load_url")) {
        char kind[16], id[32];
        if (!sp_parse_web_url(f[0], kind, id))
            return -snprintf(out, cap, "{\"error\":\"Paste a valid open.spotify.com playlist, album, artist, or track URL\"}");
        struct sp_auth a;
        sp_auth_load(dir, &a);
        char ep[128];
        if (!strcmp(kind, "playlist")) snprintf(ep, sizeof ep, "/playlists/%s/items?limit=50", id);
        else if (!strcmp(kind, "album")) snprintf(ep, sizeof ep, "/albums/%s/tracks?limit=50", id);
        else if (!strcmp(kind, "artist")) snprintf(ep, sizeof ep, "/artists/%s/top-tracks?market=US", id);
        else snprintf(ep, sizeof ep, "/tracks/%s", id);

        enum { SP_BUF = 1024 * 1024 };
        char *json = malloc(SP_BUF);
        struct sp_track *rows = calloc(100, sizeof *rows);
        size_t len = 0;
        int n = 0;
        if (json && rows) {
            if (sp_api_get(dir, ep, json, SP_BUF, &len) == 200)
                n = sp_parse_tracks_json(json, rows, 100, a.explicit_ok);
            if (!n && !strcmp(kind, "playlist")) {
                snprintf(ep, sizeof ep, "/playlists/%s/tracks?limit=50", id);
                if (sp_api_get(dir, ep, json, SP_BUF, &len) == 200)
                    n = sp_parse_tracks_json(json, rows, 100, a.explicit_ok);
            }
            if (!n) {
                /* Public embed page fallback (works without Spotify OAuth & for third-party playlists!) */
                char embed[160];
                snprintf(embed, sizeof embed, "https://open.spotify.com/embed/%s/%s", kind, id);
                void *keep = NULL;
                if (http_fetch(&keep, embed, json, SP_BUF, &len) == 200)
                    n = sp_parse_embed_html(json, rows, 100, a.explicit_ok);
                http_keep_close(&keep);
            }
        }
        free(json);
        int w = n ? sp_write_list(dir, f[1][0] ? f[1] : "Spotify Link", rows, n) : 0;
        free(rows);
        if (w > 0) return snprintf(out, cap, "{\"ok\":true,\"tracks\":%d,\"source\":\"Spotify %s\"}", w, kind);
        return -snprintf(out, cap, "{\"error\":\"Could not read Spotify link (connect Spotify for private playlists)\"}");
    }

    return -snprintf(out, cap, "{\"error\":\"unknown spotify operation\"}");
}
#endif
