// Host test of Spotify URI/URL parsing and catalog JSON generation.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "spotify.h"

int main(void) {
    assert(sp_is_uri("spotify:track:4cOdK2wGLETKBW3PvgPWqT|Rick Astley|Never Gonna Give You Up|213573"));
    assert(sp_is_uri("https://open.spotify.com/playlist/37i9dQZF1DXdLEN7aqioXM?si=123"));
    assert(!sp_is_uri("https://soundcloud.com/foo/bar"));
    assert(!sp_is_uri("ytm://dQw4w9WgXcQ"));

    char id[32], artist[96], title[128], kind[16];
    long dur = 0;
    assert(sp_parse_track_uri("spotify:track:0VjIjW4GlUZAMYd2vXMi3b|The Weeknd|Blinding Lights|200040",
                              id, artist, sizeof artist, title, sizeof title, &dur) == 1);
    assert(!strcmp(id, "0VjIjW4GlUZAMYd2vXMi3b") && !strcmp(artist, "The Weeknd") &&
           !strcmp(title, "Blinding Lights") && dur == 200040);

    assert(sp_parse_web_url("https://open.spotify.com/intl-en/playlist/37i9dQZF1DXdLEN7aqioXM?si=abc", kind, id) == 1);
    assert(!strcmp(kind, "playlist") && !strcmp(id, "37i9dQZF1DXdLEN7aqioXM"));

    assert(sp_parse_web_url("https://open.spotify.com/album/4yP0hdKOZPNshxUOjY0cZj", kind, id) == 1);
    assert(!strcmp(kind, "album") && !strcmp(id, "4yP0hdKOZPNshxUOjY0cZj"));

    assert(sp_parse_web_url("https://open.spotify.com/track/0VjIjW4GlUZAMYd2vXMi3b", kind, id) == 1);
    assert(!strcmp(kind, "track") && !strcmp(id, "0VjIjW4GlUZAMYd2vXMi3b"));

    assert(sp_parse_web_url("https://example.com/playlist/37i9dQZF1DXdLEN7aqioXM", kind, id) == 0);

    char cat[16384];
    size_t n = sp_catalog_json(cat, sizeof cat);
    assert(n > 500 && strstr(cat, "\"night-drive\"") && strstr(cat, "\"hip-hop\"") && strstr(cat, "\"synthwave\""));

    /* 2026 Spotify Web API /playlists/{id}/items (uri before name, item wrapper, local track skipped) */
    const char *api_2026 =
        "{\n  \"items\": [\n"
        "    { \"is_local\": true, \"item\": { \"uri\": \"spotify:local:::x:1\", \"name\": \"Local\" } },\n"
        "    { \"is_local\": false, \"item\": {\n"
        "        \"uri\": \"spotify:track:0VjIjW4GlUZAMYd2vXMi3b\",\n"
        "        \"id\": \"0VjIjW4GlUZAMYd2vXMi3b\",\n"
        "        \"name\": \"Blinding Lights\",\n"
        "        \"duration_ms\": 200040,\n"
        "        \"explicit\": false,\n"
        "        \"artists\": [{\"name\": \"The Weeknd\"}],\n"
        "        \"album\": {\"images\": [{\"url\": \"https://i.scdn.co/image/abc\"}]}\n"
        "    } }\n  ]\n}";
    struct sp_track rows[8];
    int got = sp_parse_tracks_json(api_2026, rows, 8, 1);
    assert(got == 1 && !strcmp(rows[0].id, "0VjIjW4GlUZAMYd2vXMi3b") &&
           !strcmp(rows[0].title, "Blinding Lights") && !strcmp(rows[0].artist, "The Weeknd") &&
           rows[0].dur_ms == 200040 && !strcmp(rows[0].art, "https://i.scdn.co/image/abc"));

    /* Legacy /playlists/{id}/tracks + /me/tracks wrapper ("track") with multiple artists */
    const char *api_legacy =
        "{\"items\":[{\"track\":{\"id\":\"4cOdK2wGLETKBW3PvgPWqT\",\"name\":\"Never Gonna Give You Up\","
        "\"artists\":[{\"name\":\"Rick Astley\"},{\"name\":\"Friends\"}],\"duration_ms\":213573,\"explicit\":true}}]}";
    assert(sp_parse_tracks_json(api_legacy, rows, 8, 0) == 0); /* explicit filtered out */
    got = sp_parse_tracks_json(api_legacy, rows, 8, 1);
    assert(got == 1 && !strcmp(rows[0].artist, "Rick Astley, Friends") && rows[0].dur_ms == 213573);

    /* Public Spotify Embed HTML (__NEXT_DATA__ with NBSP in subtitle + coverArt fallback) */
    const char *embed_html =
        "<html><body><script id=\"__NEXT_DATA__\" type=\"application/json\">"
        "{\"props\":{\"pageProps\":{\"state\":{\"data\":{\"entity\":{"
        "\"coverArt\":{\"sources\":[{\"url\":\"https://i.scdn.co/image/cover1\"}]},"
        "\"trackList\":[{\"uri\":\"spotify:track:3h5T5JypYU7huFiVYhv1dr\",\"title\":\"BbY WOW\","
        "\"subtitle\":\"KAROL G,\\u00a0Judeline\",\"isExplicit\":false,\"duration\":225834}]"
        "}}}}}}</script></body></html>";
    got = sp_parse_embed_html(embed_html, rows, 8, 1);
    assert(got == 1 && !strcmp(rows[0].id, "3h5T5JypYU7huFiVYhv1dr") &&
           !strcmp(rows[0].title, "BbY WOW") && !strcmp(rows[0].artist, "KAROL G, Judeline") &&
           rows[0].dur_ms == 225834 && !strcmp(rows[0].art, "https://i.scdn.co/image/cover1"));

    puts("ok: Spotify URI, web URL, 2026 API JSON, Embed HTML, and catalog verified");
    return 0;
}
