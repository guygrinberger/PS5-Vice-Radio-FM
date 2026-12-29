// Spotify integration for Vice Radio FM:
//   - OAuth 2.0 PKCE sign-in right from the PS5 Web UI (no client secret needed)
//   - Saved Playlists, Liked Songs, Top Tracks, Recently Played, Saved Albums, Search
//   - 24+ Genres, 12 Driving Moods, and Smart Vibe Tuner (Energy, Tempo/BPM, Decade, Explicit filter)
//   - Public Spotify URL import (playlist / album / track) even without logging in
//   - Standalone PS5 playback (resolves tracks to full-length AAC streams via built-in YouTube Music engine,
//     keeping authentic Spotify metadata & HD cover art) + optional LAN Spotify Bridge / librespot URL
#pragma once
#include <stddef.h>

/* 1 when `url` is a spotify:track:... URI or an open.spotify.com URL. */
int sp_is_uri(const char *url);

/* Parses "spotify:track:<id>|<artist>|<title>|<dur_ms>" (stored in spotify.list). Returns 1 on success. */
int sp_parse_track_uri(const char *uri, char id[32], char *artist, size_t acap,
                       char *title, size_t tcap, long *dur_ms);

/* Parses an open.spotify.com URL into `kind` ("playlist", "album", "artist", "track") and `id` (22 chars). */
int sp_parse_web_url(const char *url, char kind[16], char id[32]);

/* Writes JSON describing Spotify's built-in Genres, Driving Moods, and Vibe Tuner presets. */
size_t sp_catalog_json(char *out, size_t cap);

/* Resolves a `spotify:track:...` URI to a playable audio URL (either configured LAN bridge or standalone YTM AAC).
 * Sets `*is_hls`, `*is_mp4`, `*dur_ms`, `title`, and `codec_out`. Returns 0 on success. */
int sp_resolve(const char *dir, const char *uri, char *out_url, size_t url_cap,
               char *title, size_t title_cap, int *is_hls, int *is_mp4, long *dur_ms,
               char *codec_out, size_t codec_cap);

/* Web API dispatcher for POST /api/spotify/<op>:
 *   status | catalog | config | exchange | logout | playlists | search |
 *   load_playlist | load_liked | load_top | load_recent | load_mood | load_vibe | load_url
 * Writes JSON to `out` and returns length (negative on error). */
int sp_web_op(const char *dir, const char *op, char *body, char *out, size_t cap);
