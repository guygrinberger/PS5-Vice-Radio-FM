// Native YouTube Music engine for Vice Radio FM (InnerTube API + Google TV Device Code OAuth).
// Supports:
//   - Account-free Search, Moods & Genres (24+ types), Charts by country, Podcasts, Public Playlists, Endless Auto-Mix
//   - Optional TV Device Code Sign-In (zero cookies/passwords) for private Saved Playlists and Liked Music
//   - Multi-client audio stream resolution (ANDROID_VR / IOS / ANDROID_MUSIC / TVHTML5 -> M4A AAC or HLS AAC)
//   - Best-match track lookup used by Spotify Standalone Mode
#pragma once
#include <stddef.h>

/* 1 when `url` is a ytm:// URI or a YouTube / YouTube Music track URL. */
int ytm_is_uri(const char *url);
/* Extracts an 11-character YouTube video ID from ytm://ID, youtube.com/watch?v=ID, music.youtube.com, youtu.be/ID. */
int ytm_extract_video_id(const char *in, char out[16]);
/* Extracts a YouTube playlist ID (PL..., RD..., LM, OLAK..., VL...) from a URL or bare ID. */
int ytm_extract_playlist_id(const char *in, char *out, size_t cap);
/* Cleans " - Topic" and "VEVO" suffixes from YouTube Music artist names. */
void ytm_clean_artist(char *s);
/* Writes JSON describing all built-in YouTube Music moods, genres, and chart countries. */
size_t ytm_catalog_json(char *out, size_t cap);
/* Parses an InnerTube search/browse JSON response into track rows (pure, host-testable). */
struct ytm_track {
    char id[16];
    char title[160];
    char artist[96];
    char thumb[256];
    int dur_s;
    int is_atv;   /* 1 when tagged MUSIC_VIDEO_TYPE_ATV (official studio Audio Track Version) */
};
int ytm_parse_tracks_json(const char *json, struct ytm_track *rows, int max);

/* Scores `rows[0..n-1]` against Spotify/external metadata (`artist`, `title`, `dur_ms`) and returns
 * the best index (or -1 if `n <= 0`), writing its score to `*best_score` when non-NULL. Pure/host-testable. */
int ytm_pick_best_match(const struct ytm_track *rows, int n, const char *artist, const char *title,
                        long dur_ms, int *best_score);

/* Resolves `ytm://<id>` or YouTube URL to a playable audio stream URL (`out_url`).
 * Sets `*is_hls` (0 = progressive MP4/M4A AAC, 1 = HLS .m3u8), `*dur_ms`, and optional `title`/`codec_out`.
 * `quality`: 0 = saver (48k), 1 = standard (128k), 2 = high (best AAC). Returns 0 on success. */
int ytm_resolve_stream(const char *uri, int quality, char *out_url, size_t url_cap,
                       char *title, size_t title_cap, int *is_hls, long *dur_ms,
                       char *codec_out, size_t codec_cap);

/* Finds the best-matching YouTube Music video ID for `artist` + `title` (used by Spotify Standalone Mode). */
int ytm_match_track(const char *artist, const char *title, long dur_ms, char out_id[16]);

/* Web API dispatcher for POST /api/ytm/<op>:
 *   status | auth_start | auth_poll | auth_logout | catalog | playlists | search |
 *   load_playlist | load_mood | load_url | endless | prefs
 * Writes JSON to `out` and returns its length (negative on error). */
int ytm_web_op(const char *dir, const char *op, char *body, char *out, size_t cap);

/* Loads saved YouTube Music preferences (quality, endless) from <dir>/ytm_prefs.txt. */
void ytm_prefs_get(const char *dir, int *quality, int *endless);

/* Fetches related tracks for `video_id` via InnerTube /next and appends up to `max` to `rows`. */
int ytm_related_tracks(const char *dir, const char *video_id, struct ytm_track *rows, int max);
