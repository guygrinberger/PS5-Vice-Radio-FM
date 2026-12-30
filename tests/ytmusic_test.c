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

    /* Regression: musicShelfRenderer "title":"Songs" right before item 0 must NOT corrupt item 0! */
    const char *shelf_it =
        "{\"musicShelfRenderer\":{\"title\":{\"runs\":[{\"text\":\"Songs\"}]},\"contents\":["
        "{\"musicResponsiveListItemRenderer\":{"
        "\"overlay\":{\"musicItemThumbnailOverlayRenderer\":{\"content\":{\"musicPlayButtonRenderer\":{"
        "\"playNavigationEndpoint\":{\"watchEndpoint\":{\"videoId\":\"J7p4bzqLvCw\","
        "\"watchEndpointMusicSupportedConfigs\":{\"watchEndpointMusicConfig\":{\"musicVideoType\":\"MUSIC_VIDEO_TYPE_ATV\"}}}}}}}},"
        "\"flexColumns\":["
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":[{\"text\":\"Blinding Lights\"}]}}},"
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":[{\"text\":\"The Weeknd\"},{\"text\":\" \xe2\x80\xa2 \"},{\"text\":\"After Hours\"},{\"text\":\" \xe2\x80\xa2 \"},{\"text\":\"3:22\"}]}}}"
        "]}},"
        "{\"musicResponsiveListItemRenderer\":{"
        "\"overlay\":{\"musicItemThumbnailOverlayRenderer\":{\"content\":{\"musicPlayButtonRenderer\":{"
        "\"playNavigationEndpoint\":{\"watchEndpoint\":{\"videoId\":\"r7Rn4ryE_w8\","
        "\"watchEndpointMusicSupportedConfigs\":{\"watchEndpointMusicConfig\":{\"musicVideoType\":\"MUSIC_VIDEO_TYPE_ATV\"}}}}}}}},"
        "\"flexColumns\":["
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":[{\"text\":\"Sunflower (Spider-Man: Into the Spider-Verse)\"}]}}},"
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":[{\"text\":\"Post Malone\"},{\"text\":\" & \"},{\"text\":\"Swae Lee\"},{\"text\":\" \xe2\x80\xa2 \"},{\"text\":\"Hollywood's Bleeding\"},{\"text\":\" \xe2\x80\xa2 \"},{\"text\":\"2:39\"}]}}}"
        "]}}"
        "]}}";
    int got3 = ytm_parse_tracks_json(shelf_it, rows, 4);
    assert(got3 == 2);
    assert(!strcmp(rows[0].id, "J7p4bzqLvCw") && !strcmp(rows[0].title, "Blinding Lights") &&
           !strcmp(rows[0].artist, "The Weeknd") && rows[0].dur_s == 202 && rows[0].is_atv == 1);
    assert(!strcmp(rows[1].id, "r7Rn4ryE_w8") && !strcmp(rows[1].artist, "Post Malone & Swae Lee") &&
           rows[1].dur_s == 159 && rows[1].is_atv == 1);

    /* Scoring: must reject karaoke/instrumental/cover channels even if they appear first! */
    struct ytm_track cands[5];
    memset(cands, 0, sizeof cands);
    snprintf(cands[0].id, sizeof cands[0].id, "OZucnhcFcKY");
    snprintf(cands[0].title, sizeof cands[0].title, "Blinding Lights (Made Popular By The Weeknd) [Instrumental Version]");
    snprintf(cands[0].artist, sizeof cands[0].artist, "Party Tyme Karaoke");
    cands[0].dur_s = 200; cands[0].is_atv = 1;

    snprintf(cands[1].id, sizeof cands[1].id, "DBJFbcFzriA");
    snprintf(cands[1].title, sizeof cands[1].title, "Blinding Lights");
    snprintf(cands[1].artist, sizeof cands[1].artist, "Hans");
    cands[1].dur_s = 200; cands[1].is_atv = 1;

    snprintf(cands[2].id, sizeof cands[2].id, "J7p4bzqLvCw");
    snprintf(cands[2].title, sizeof cands[2].title, "Blinding Lights");
    snprintf(cands[2].artist, sizeof cands[2].artist, "The Weeknd");
    cands[2].dur_s = 202; cands[2].is_atv = 1;

    int sc = 0;
    assert(ytm_pick_best_match(cands, 3, "The Weeknd", "Blinding Lights", 200040, &sc) == 2 && sc > 130);

    /* Explicit instrumental request should still match an instrumental when Spotify actually asks for one */
    struct ytm_track inst[2];
    memset(inst, 0, sizeof inst);
    snprintf(inst[0].id, sizeof inst[0].id, "aaaaaaaaaaa");
    snprintf(inst[0].title, sizeof inst[0].title, "Nightcall");
    snprintf(inst[0].artist, sizeof inst[0].artist, "Kavinsky");
    inst[0].dur_s = 258; inst[0].is_atv = 1;
    snprintf(inst[1].id, sizeof inst[1].id, "bbbbbbbbbbb");
    snprintf(inst[1].title, sizeof inst[1].title, "Nightcall (Instrumental)");
    snprintf(inst[1].artist, sizeof inst[1].artist, "Kavinsky");
    inst[1].dur_s = 258; inst[1].is_atv = 1;
    assert(ytm_pick_best_match(inst, 2, "Kavinsky", "Nightcall", 258000, NULL) == 0);
    assert(ytm_pick_best_match(inst, 2, "Kavinsky", "Nightcall (Instrumental)", 258000, NULL) == 1);

    /* Multi-artist comma vs ampersand, dash vs parentheses, and word-boundary "live" vs "Alive" */
    struct ytm_track multi[3];
    memset(multi, 0, sizeof multi);
    snprintf(multi[0].id, sizeof multi[0].id, "3HAqrhs8-O8");
    snprintf(multi[0].title, sizeof multi[0].title, "Sunflower (Cover)");
    snprintf(multi[0].artist, sizeof multi[0].artist, "DJ LALA");
    multi[0].dur_s = 158; multi[0].is_atv = 1;
    snprintf(multi[1].id, sizeof multi[1].id, "r7Rn4ryE_w8");
    snprintf(multi[1].title, sizeof multi[1].title, "Sunflower (Spider-Man: Into the Spider-Verse)");
    snprintf(multi[1].artist, sizeof multi[1].artist, "Post Malone & Swae Lee");
    multi[1].dur_s = 159; multi[1].is_atv = 1;
    assert(ytm_pick_best_match(multi, 2, "Post Malone, Swae Lee", "Sunflower - Spider-Man: Into the Spider-Verse", 158040, NULL) == 1);

    /* Word-boundary safety: "Alive" must NOT trigger the "live" penalty */
    struct ytm_track alive[2];
    memset(alive, 0, sizeof alive);
    snprintf(alive[0].id, sizeof alive[0].id, "11111111111");
    snprintf(alive[0].title, sizeof alive[0].title, "Alive (Live at Red Rocks)");
    snprintf(alive[0].artist, sizeof alive[0].artist, "Pearl Jam");
    alive[0].dur_s = 341; alive[0].is_atv = 1;
    snprintf(alive[1].id, sizeof alive[1].id, "22222222222");
    snprintf(alive[1].title, sizeof alive[1].title, "Alive");
    snprintf(alive[1].artist, sizeof alive[1].artist, "Pearl Jam");
    alive[1].dur_s = 341; alive[1].is_atv = 1;
    assert(ytm_pick_best_match(alive, 2, "Pearl Jam", "Alive", 341000, NULL) == 1);

    puts("ok: YouTube Music URI/playlist extraction, artist cleanup, catalog, InnerTube parser, and track matcher verified");
    return 0;
}
