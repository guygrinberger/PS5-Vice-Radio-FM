// Host test of YouTube Music URI/ID extraction, artist cleanup, catalog JSON, and InnerTube track parser.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ytmusic.h"

int main(void) {
    assert(ytm_is_uri("ytm://dQw4w9WgXcQ"));
    assert(ytm_is_uri("https://music.youtube.com/watch?v=dQw4w9WgXcQ&list=RDAMVM"));
    assert(ytm_is_uri("https://youtu.be/dQw4w9WgXcQ"));
    assert(!ytm_is_uri("spotify:track:0VjIjW4GlUZAMYd2vXMi3b"));

    char id[16], pid[64];
    assert(ytm_extract_video_id("ytm://MV_3Dpw-BRY", id) == 1 && !strcmp(id, "MV_3Dpw-BRY"));
    assert(ytm_extract_video_id("https://music.youtube.com/watch?v=MV_3Dpw-BRY&feature=share", id) == 1 && !strcmp(id, "MV_3Dpw-BRY"));
    assert(ytm_extract_video_id("https://youtu.be/MV_3Dpw-BRY?t=12", id) == 1 && !strcmp(id, "MV_3Dpw-BRY"));
    assert(ytm_extract_video_id("https://example.com/watch?v=short", id) == 0);

    assert(ytm_extract_playlist_id("https://music.youtube.com/playlist?list=PL4fGSI1pDJn6puJdseH2Rt9sMvt9E2M4i", pid, sizeof pid) == 1);
    assert(!strcmp(pid, "PL4fGSI1pDJn6puJdseH2Rt9sMvt9E2M4i"));
    assert(ytm_extract_playlist_id("LM", pid, sizeof pid) == 1 && !strcmp(pid, "LM"));

    char a1[64] = "Kavinsky - Topic";
    ytm_clean_artist(a1);
    assert(!strcmp(a1, "Kavinsky"));
    char a2[64] = "DaftPunkVEVO";
    ytm_clean_artist(a2);
    assert(!strcmp(a2, "DaftPunk"));

    char cat[16384];
    size_t n = ytm_catalog_json(cat, sizeof cat);
    assert(n > 500 && strstr(cat, "\"vice_night\"") && strstr(cat, "\"charts\"") && strstr(cat, "\"IL\""));

    const char *sample_it =
        "{\"contents\":{\"musicResponsiveListItemRenderer\":{"
        "\"flexColumns\":["
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":[{\"text\":\"Nightcall\"}]}}},"
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":[{\"text\":\"Kavinsky - Topic\"},{\"text\":\" • \"},{\"text\":\"4:18\"}]}}}"
        "],"
        "\"overlay\":{\"musicItemThumbnailOverlayRenderer\":{\"content\":{\"musicPlayButtonRenderer\":{\"playNavigationEndpoint\":{\"watchEndpoint\":{\"videoId\":\"MV_3Dpw-BRY\"}}}}}}"
        "}}}";
    struct ytm_track rows[4];
    int got = ytm_parse_tracks_json(sample_it, rows, 4);
    assert(got == 1 && !strcmp(rows[0].id, "MV_3Dpw-BRY") && !strcmp(rows[0].title, "Nightcall") &&
           !strcmp(rows[0].artist, "Kavinsky") && rows[0].dur_s == 258);

    /* Pretty-printed JSON with whitespace after colons (as returned by Google OAuth & TV APIs) */
    const char *pretty_it =
        "{\n  \"videoId\": \"dQw4w9WgXcQ\",\n"
        "  \"title\": { \"simpleText\": \"Never Gonna Give You Up\" },\n"
        "  \"ownerText\": { \"runs\": [ { \"text\": \"Rick Astley - Topic\" } ] },\n"
        "  \"lengthSeconds\": \"213\"\n}";
    int got2 = ytm_parse_tracks_json(pretty_it, rows, 4);
    assert(got2 == 1 && !strcmp(rows[0].id, "dQw4w9WgXcQ") &&
           !strcmp(rows[0].title, "Never Gonna Give You Up") &&
           !strcmp(rows[0].artist, "Rick Astley") && rows[0].dur_s == 213);

    puts("ok: YouTube Music URI/playlist extraction, artist cleanup, catalog, and InnerTube parser verified");
    return 0;
}
