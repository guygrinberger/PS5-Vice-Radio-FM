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

    puts("ok: Spotify URI, web URL parser, and catalog verified");
    return 0;
}
