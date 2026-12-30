// GTA VI (all regions: PPSA01547, PPSA29660, PPSA38500; v1.003+) live AOB pattern scanner, offsets.ini loader, and cave assembler.
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "game_sig.h"
#include "ri_cave.h"
#include "txt_cave.h"
#include "../player/mvfg_bridge.h"

void game_sig_defaults(struct game_offsets *o) {
    memset(o, 0, sizeof *o);
    o->base         = 0x400000ULL;
    o->radio_obj    = 0xDCEC6C0ULL;
    o->o_list       = 0x40;
    o->o_count      = 0x840;
    o->o_wheel      = 0x964;
    o->o_changed    = 0x978;
    o->o_veh        = 0xF98;
    o->o_cur        = 0xF68;
    o->o_on         = 0x1008;
    o->o_room       = 0xA20;
    o->st_asset     = 0x368;
    o->min_stations = 100;
    o->max_stations = 256;
    o->ri_vt        = 0xA395598ULL;
    o->ri_genf      = 0x6049F0ULL;
    o->ri_st        = 0xE7C6E00ULL;
    o->ri_cave      = RI_CAVE_RVA;
    o->mixer_rva    = 0xDD42B98ULL;
    o->mixer_pool   = 0x28;
    o->engine_rva   = 0xE7BB860ULL;
    o->engine_tick  = 0x1548;
    o->wp_sound_id  = 0x34;
    o->txt_obj      = 0x80616726D10ULL;
    o->txt_class    = 0xA3B7D20ULL + 0x400000ULL;
    o->txt_a        = 0xE7C6800ULL;
    o->txt_b        = 0xE7C6A00ULL;
    o->txt_site     = TXT_SITE_RVA;
    o->txt_cave     = TXT_CAVE_RVA;
    o->txt_slot     = TXT_SLOT_RVA;
    o->ts_count     = 0xE76B244ULL;
    o->ts_bitmap    = 0xE76B258ULL;
    o->ts_pool      = 0xE76B238ULL;
    o->ts_stride    = 0xE76B240ULL;
    o->trk_site     = TRK_SITE_RVA;
    o->trk_cave     = TRK_CAVE_RVA;
    o->trk_slot     = TRK_SLOT_RVA;
    o->pad0_rva     = 0xE063630ULL;
    o->pad_held     = 0x30;
    o->ro_callbacks = 0xD88;
    o->rw_cb_vt     = 0xA2EE5A8ULL;
    o->timeflags    = 0xADB71ACULL;
    o->mvfg_bridge  = MVFG_BRIDGE_OFF;
}

static void trim_ws(char *s) {
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
}

int game_sig_parse_ini(const char *text, struct game_offsets *o) {
    if (!text || !o) return 0;
    int applied = 0;
    char line[256];
    for (const char *p = text; *p;) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= sizeof line) len = sizeof line - 1;
        memcpy(line, p, len);
        line[len] = 0;
        p = nl ? nl + 1 : p + strlen(p);

        char *hash = strpbrk(line, "#;");
        if (hash) *hash = 0;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        trim_ws(k);
        trim_ws(v);
        if (!k[0] || !v[0]) continue;

        char *end = NULL;
        unsigned long long val = strtoull(v, &end, 0);
        if (end == v) continue;

        int hit = 1;
        if      (!strcasecmp(k, "base"))         o->base = val;
        else if (!strcasecmp(k, "radio_obj"))    o->radio_obj = val;
        else if (!strcasecmp(k, "o_list"))       o->o_list = (uint32_t)val;
        else if (!strcasecmp(k, "o_count"))      o->o_count = (uint32_t)val;
        else if (!strcasecmp(k, "o_wheel"))      o->o_wheel = (uint32_t)val;
        else if (!strcasecmp(k, "o_changed"))    o->o_changed = (uint32_t)val;
        else if (!strcasecmp(k, "o_veh"))        o->o_veh = (uint32_t)val;
        else if (!strcasecmp(k, "o_cur"))        o->o_cur = (uint32_t)val;
        else if (!strcasecmp(k, "o_on"))         o->o_on = (uint32_t)val;
        else if (!strcasecmp(k, "o_room"))       o->o_room = (uint32_t)val;
        else if (!strcasecmp(k, "st_asset"))     o->st_asset = (uint32_t)val;
        else if (!strcasecmp(k, "ri_vt"))        o->ri_vt = val;
        else if (!strcasecmp(k, "ri_genf"))      o->ri_genf = val;
        else if (!strcasecmp(k, "ri_st"))        o->ri_st = val;
        else if (!strcasecmp(k, "ri_cave"))      o->ri_cave = val;
        else if (!strcasecmp(k, "mixer"))        o->mixer_rva = val;
        else if (!strcasecmp(k, "mixer_pool"))   o->mixer_pool = (uint32_t)val;
        else if (!strcasecmp(k, "audio_engine")) o->engine_rva = val;
        else if (!strcasecmp(k, "engine_tick"))  o->engine_tick = (uint32_t)val;
        else if (!strcasecmp(k, "wp_sound_id"))  o->wp_sound_id = (uint32_t)val;
        else if (!strcasecmp(k, "txt_obj"))      o->txt_obj = val;
        else if (!strcasecmp(k, "txt_class"))    o->txt_class = val;
        else if (!strcasecmp(k, "txt_a"))        o->txt_a = val;
        else if (!strcasecmp(k, "txt_b"))        o->txt_b = val;
        else if (!strcasecmp(k, "txt_site"))     o->txt_site = val;
        else if (!strcasecmp(k, "txt_cave"))     o->txt_cave = val;
        else if (!strcasecmp(k, "txt_slot"))     o->txt_slot = val;
        else if (!strcasecmp(k, "ts_count"))     o->ts_count = val;
        else if (!strcasecmp(k, "ts_bitmap"))    o->ts_bitmap = val;
        else if (!strcasecmp(k, "ts_pool"))      o->ts_pool = val;
        else if (!strcasecmp(k, "ts_stride"))    o->ts_stride = val;
        else if (!strcasecmp(k, "trk_site"))     o->trk_site = val;
        else if (!strcasecmp(k, "trk_cave"))     o->trk_cave = val;
        else if (!strcasecmp(k, "trk_slot"))     o->trk_slot = val;
        else if (!strcasecmp(k, "pad0"))         o->pad0_rva = val;
        else if (!strcasecmp(k, "pad_held"))     o->pad_held = (uint32_t)val;
        else if (!strcasecmp(k, "ro_callbacks")) o->ro_callbacks = (uint32_t)val;
        else if (!strcasecmp(k, "rw_cb_vt"))     o->rw_cb_vt = val;
        else if (!strcasecmp(k, "timeflags"))    o->timeflags = val;
        else if (!strcasecmp(k, "mvfg_bridge"))  o->mvfg_bridge = val;
        else hit = 0;

        if (hit) { applied++; o->from_ini = 1; }
    }
    return applied;
}

static int load_ini_file(const char *path, struct game_offsets *o) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char *buf = malloc(16384);
    if (!buf) { fclose(f); return 0; }
    size_t n = fread(buf, 1, 16383, f);
    fclose(f);
    buf[n] = 0;
    int r = game_sig_parse_ini(buf, o);
    free(buf);
    return r;
}

static int safe_id_token(const char *s) {
    if (!s || !s[0] || !strcmp(s, "unknown")) return 0;
    for (; *s; s++) {
        if (!isalnum((unsigned char)*s) && *s != '.' && *s != '-' && *s != '_') return 0;
    }
    return 1;
}

int game_sig_load_ini_for(const char *data_dir, const char *title_id, const char *game_ver,
                          struct game_offsets *o, char *loaded_path, size_t path_cap) {
    if (!data_dir || !o) return 0;
    if (loaded_path && path_cap) loaded_path[0] = 0;
    char candidates[3][320];
    int nc = 0;
    if (safe_id_token(title_id) && safe_id_token(game_ver))
        snprintf(candidates[nc++], sizeof candidates[0], "%s/offsets_%s_%s.ini", data_dir, title_id, game_ver);
    if (safe_id_token(title_id))
        snprintf(candidates[nc++], sizeof candidates[0], "%s/offsets_%s.ini", data_dir, title_id);
    snprintf(candidates[nc++], sizeof candidates[0], "%s/offsets.ini", data_dir);
    for (int i = 0; i < nc; i++) {
        int r = load_ini_file(candidates[i], o);
        if (r > 0) {
            if (loaded_path && path_cap) snprintf(loaded_path, path_cap, "%s", candidates[i]);
            return r;
        }
    }
    return 0;
}

int game_sig_load_ini(const char *data_dir, struct game_offsets *o) {
    return game_sig_load_ini_for(data_dir, NULL, NULL, o, NULL, 0);
}

static size_t parse_pattern(const char *pat, uint8_t *bytes, uint8_t *mask, size_t cap) {
    size_t n = 0;
    for (const char *p = pat; *p && n < cap;) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        if (p[0] == '?') {
            bytes[n] = 0;
            mask[n] = 0;
            n++;
            p += (p[1] == '?') ? 2 : 1;
        } else if (isxdigit((unsigned char)p[0]) && isxdigit((unsigned char)p[1])) {
            char hx[3] = { p[0], p[1], 0 };
            bytes[n] = (uint8_t)strtoul(hx, NULL, 16);
            mask[n] = 0xFF;
            n++;
            p += 2;
        } else {
            return 0;
        }
    }
    return n;
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static int eval_hit(const uint8_t *buf, size_t buf_len, uint64_t buf_rva, size_t hit,
                    int kind, int disp_off, int next_off, int64_t extra, uint64_t *out_val) {
    uint64_t match_rva = buf_rva + hit;
    if (kind == SIG_MATCH) {
        *out_val = (uint64_t)((int64_t)match_rva + extra);
    } else if (kind == SIG_RIP) {
        if (hit + (size_t)disp_off + 4 > buf_len) return 0;
        int32_t rel = (int32_t)rd_le32(buf + hit + disp_off);
        *out_val = (uint64_t)((int64_t)(match_rva + (uint64_t)next_off) + (int64_t)rel + extra);
    } else if (kind == SIG_IMM32) {
        if (hit + (size_t)disp_off + 4 > buf_len) return 0;
        *out_val = (uint64_t)((int64_t)rd_le32(buf + hit + disp_off) + extra);
    } else if (kind == SIG_IMM8) {
        if (hit + (size_t)disp_off + 1 > buf_len) return 0;
        *out_val = (uint64_t)((int64_t)buf[hit + disp_off] + extra);
    } else {
        return 0;
    }
    return 1;
}

static int scan_compiled(const uint8_t *buf, size_t buf_len, uint64_t buf_rva,
                         const uint8_t *bytes, const uint8_t *mask, size_t plen, size_t anchor,
                         int kind, int disp_off, int next_off, int64_t extra,
                         uint64_t min_v, uint64_t max_v, uint64_t *out_val) {
    if (!plen || plen > buf_len || !out_val) return 0;
    uint8_t ab = bytes[anchor];
    const uint8_t *cur = buf + anchor;
    const uint8_t *last = buf + (buf_len - plen) + anchor;
    int matches = 0;
    uint64_t first_val = 0;

    while (cur <= last) {
        const uint8_t *f = memchr(cur, ab, (size_t)(last - cur) + 1);
        if (!f) break;
        const uint8_t *s = f - anchor;
        size_t j = 0;
        for (; j < plen; j++)
            if ((s[j] & mask[j]) != bytes[j]) break;
        if (j == plen) {
            size_t hit = (size_t)(s - buf);
            uint64_t v = 0;
            if (eval_hit(buf, buf_len, buf_rva, hit, kind, disp_off, next_off, extra, &v)) {
                if ((min_v && v < min_v) || (max_v && v > max_v)) {
                    cur = f + 1;
                    continue;
                }
                if (matches == 0) {
                    first_val = v;
                    matches = 1;
                } else if (v != first_val) {
                    return -1; /* conflicting targets */
                }
            }
        }
        cur = f + 1;
    }
    if (!matches) return 0;
    *out_val = first_val;
    return 1;
}

int game_sig_scan_buf(const uint8_t *buf, size_t buf_len, uint64_t buf_rva,
                      const char *pattern, int kind, int disp_off, int next_off, int64_t extra,
                      uint64_t *out_val) {
    uint8_t bytes[160], mask[160];
    size_t plen = parse_pattern(pattern, bytes, mask, sizeof bytes);
    if (!plen) return 0;
    size_t anchor = 0;
    while (anchor < plen && !mask[anchor]) anchor++;
    if (anchor == plen) return 0;
    return scan_compiled(buf, buf_len, buf_rva, bytes, mask, plen, anchor,
                         kind, disp_off, next_off, extra, 0, 0, out_val);
}

static int rel32_ok(uint64_t from_end, uint64_t to, uint32_t *out) {
    int64_t diff = (int64_t)to - (int64_t)from_end;
    if (diff < INT32_MIN || diff > INT32_MAX) return 0;
    *out = (uint32_t)(int32_t)diff;
    return 1;
}

int game_sig_build_txt_cave(uint64_t site_rva, uint64_t cave_rva, uint64_t slot_rva,
                            uint32_t station_hash, const uint8_t orig8[8],
                            uint8_t cave_out[42], uint8_t jmp_out[5]) {
    uint32_t r_back, r_slot, r_jmp;
    if (!rel32_ok(cave_rva + 21, site_rva + 8, &r_back)) return 0;
    if (!rel32_ok(cave_rva + 41, slot_rva, &r_slot)) return 0;
    if (!rel32_ok(site_rva + 5, cave_rva, &r_jmp)) return 0;

    size_t o = 0;
    cave_out[o++] = 0x81; cave_out[o++] = 0xFE;
    wr_le32(cave_out + o, station_hash); o += 4;
    cave_out[o++] = 0x74; cave_out[o++] = 0x0D;
    memcpy(cave_out + o, orig8, 8); o += 8;
    cave_out[o++] = 0xE9;
    wr_le32(cave_out + o, r_back); o += 4;
    cave_out[o++] = 0x48; cave_out[o++] = 0x83; cave_out[o++] = 0xEC; cave_out[o++] = 0x08;
    cave_out[o++] = 0xE8;
    wr_le32(cave_out + o, (uint32_t)(int32_t)(8 - 30)); o += 4;
    cave_out[o++] = 0x48; cave_out[o++] = 0x83; cave_out[o++] = 0xC4; cave_out[o++] = 0x08;
    cave_out[o++] = 0x48; cave_out[o++] = 0x89; cave_out[o++] = 0x05;
    wr_le32(cave_out + o, r_slot); o += 4;
    cave_out[o++] = 0xC3;

    jmp_out[0] = 0xE9;
    wr_le32(jmp_out + 1, r_jmp);
    return o == 42;
}

int game_sig_build_trk_cave(uint64_t site_rva, uint64_t cave_rva, uint64_t slot_rva,
                            const uint8_t orig7[7],
                            uint8_t cave_out[24], uint8_t jmp_out[5]) {
    uint32_t r_slot, r_back, r_jmp;
    if (!rel32_ok(cave_rva + 7, slot_rva, &r_slot)) return 0;
    if (!rel32_ok(cave_rva + 24, site_rva + 7, &r_back)) return 0;
    if (!rel32_ok(site_rva + 5, cave_rva, &r_jmp)) return 0;

    size_t o = 0;
    cave_out[o++] = 0x48; cave_out[o++] = 0x3B; cave_out[o++] = 0x3D;
    wr_le32(cave_out + o, r_slot); o += 4;
    cave_out[o++] = 0x75; cave_out[o++] = 0x03;
    cave_out[o++] = 0x31; cave_out[o++] = 0xC0; cave_out[o++] = 0xC3;
    memcpy(cave_out + o, orig7, 7); o += 7;
    cave_out[o++] = 0xE9;
    wr_le32(cave_out + o, r_back); o += 4;

    jmp_out[0] = 0xE9;
    wr_le32(jmp_out + 1, r_jmp);
    return o == 24;
}

#ifndef GAME_SIG_NO_PS5
struct sig_spec {
    const char *name;
    const char *pat;
    int kind, disp_off, next_off;
    int64_t extra;
    uint64_t min_v, max_v;
    int target;
};

enum {
    T_RADIO_OBJ, T_O_LIST, T_O_COUNT, T_O_WHEEL, T_O_CHANGED, T_O_VEH, T_O_CUR, T_ST_ASSET,
    T_RI_VT, T_WP_SID, T_MIXER, T_MIXER_POOL, T_ENGINE, T_ENGINE_TICK,
    T_TS_COUNT, T_TS_BITMAP, T_TS_POOL, T_TS_STRIDE, T_TXT_CLASS,
    T_PAD0, T_PAD_HELD, T_RO_CB, T_CB_VT, T_TRK_SITE,
    T_SIG_MAX
};

#define PAT_ST_LOOKUP "48 85 DB 0F 84 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 63 91 ?? ?? ?? ?? 48 85 D2 0F 8E ?? ?? ?? ?? 31 F6 48 8B 44 F1 ?? 48 85 C0 74 ?? 48 39 98 ?? ?? ?? ??"
#define PAT_TEXT_STORE "89 F8 25 FF FF 3F 00 3D FF FF 3F 00 0F 84 ?? ?? ?? ?? 3B 05 ?? ?? ?? ?? 0F 83 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 89 C2 83 E7 07 C1 EA 03 0F B6 0C 11 0F A3 F9 0F 83 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9 0F 84 ?? ?? ?? ?? 0F AF 05 ?? ?? ?? ?? 48 8B 04 01"
#define PAT_PAD_UPD "48 8D 3D ?? ?? ?? ?? 31 F6 E8 ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? 31 F6 E8 ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? 31 F6 E8 ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? 31 F6 E8 ?? ?? ?? ?? 48 8B 3D"
#define PAT_MIXER "48 8B 0D ?? ?? ?? ?? C1 E2 0A 48 8B 49 ?? C5 FC 2B 04 11"
#define PAT_ENG_EXACT "83 F8 FF 0F 84 B0 06 00 00 48 8B 0D ?? ?? ?? ?? 8B 89 ?? ?? ?? ?? 29 C1 3B 0D 1E 60"
#define PAT_ENG_WILD  "83 F8 FF 0F 84 ?? ?? 00 00 48 8B 0D ?? ?? ?? ?? 8B 89 ?? ?? ?? ?? 29 C1 3B 0D ?? ?? ?? ??"

/* Cross-version x86_64 patterns for GTA VI (PPSA01547, PPSA29660, PPSA38500; 01.002.xxx / 01.003.xxx+). */
static const struct sig_spec SPECS[] = {
    /* Radio manager & fields (redundant patterns so a single shifted site never breaks resolution) */
    { "radio_mgr(veh)", "48 8B 05 ?? ?? ?? ?? 48 8B 80 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 8B B8 9C 00 00 00",
      SIG_RIP, 3, 7, 0, 0x9000000, 0x16000000, T_RADIO_OBJ },
    { "radio_mgr(lookup)", PAT_ST_LOOKUP, SIG_RIP, 12, 16, 0, 0x9000000, 0x16000000, T_RADIO_OBJ },
    { "radio_mgr(wheel)", "48 8B 05 ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 49 FF C5 8B 88 ?? ?? ?? ?? 49 39 CD 0F 83",
      SIG_RIP, 3, 7, 0, 0x9000000, 0x16000000, T_RADIO_OBJ },
    { "radio_mgr.vehicle", "48 8B 05 ?? ?? ?? ?? 48 8B 80 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 8B B8 9C 00 00 00",
      SIG_IMM32, 10, 0, 0, 0x400, 0x4000, T_O_VEH },
    { "radio_mgr.tuned(1)",
      "48 85 C0 0F 95 C1 48 39 F0 0F 95 C0 20 C8 3C 01 75 ?? 48 8B 83 ?? ?? ?? ?? 48 85 C0 74 ?? 83 3D ?? ?? ?? ?? 00 7E ??",
      SIG_IMM32, 21, 0, 0, 0x400, 0x4000, T_O_CUR },
    { "radio_mgr.tuned(2)",
      "48 89 DF 31 F6 E8 ?? ?? ?? ?? 48 89 83 ?? ?? ?? ?? 48 63 05 ?? ?? ?? ?? 48 85 C0 7E ?? 48 8B 35",
      SIG_IMM32, 13, 0, 0, 0x400, 0x4000, T_O_CUR },
    { "radio_mgr.count", PAT_ST_LOOKUP, SIG_IMM32, 19, 0, 0, 0x100, 0x2000, T_O_COUNT },
    { "radio_mgr.list",  PAT_ST_LOOKUP, SIG_IMM8,  38, 0, 0, 0x10,  0x200,  T_O_LIST },
    { "station.asset",   PAT_ST_LOOKUP, SIG_IMM32, 47, 0, 0, 0x100, 0x1000, T_ST_ASSET },
    { "radio_mgr.wheel", "48 8B 05 ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 49 FF C5 8B 88 ?? ?? ?? ?? 49 39 CD 0F 83",
      SIG_IMM32, 18, 0, 0, 0x400, 0x2000, T_O_WHEEL },
    { "radio_mgr.list_dirty(exact)", "41 80 BF ?? ?? ?? ?? 01 75 2A 49 63 B7 40 08 00 00",
      SIG_IMM32, 3, 0, 0, 0x400, 0x2000, T_O_CHANGED },
    { "radio_mgr.list_dirty(wild)",  "41 80 BF ?? ?? ?? ?? 01 75 ?? 49 63 B7 ?? ?? 00 00",
      SIG_IMM32, 3, 0, 0, 0x400, 0x2000, T_O_CHANGED },

    /* Native audio wave-player vtable, mixer buffer pool, and audio engine tick */
    { "wave_player_vtable", "48 8D 35 ?? ?? ?? ?? 48 C7 47 10 02 00 00 00",
      SIG_RIP, 3, 7, 0, 0x8F00000, 0x14000000, T_RI_VT },
    { "wave_player.sound_id", "0F B7 4F ?? 48 81 F9 CC 00 00 00 0F 86",
      SIG_IMM8, 3, 0, 0, 0x10, 0x100, T_WP_SID },
    { "mixer",      PAT_MIXER, SIG_RIP,  3,  7, 0, 0x9000000, 0x16000000, T_MIXER },
    { "mixer.pool", PAT_MIXER, SIG_IMM8, 13, 0, 0, 0x8,       0x100,      T_MIXER_POOL },
    { "audio_engine(exact)",      PAT_ENG_EXACT, SIG_RIP,   12, 16, 0, 0x9000000, 0x16000000, T_ENGINE },
    { "audio_engine.tick(exact)", PAT_ENG_EXACT, SIG_IMM32, 18, 0,  0, 0x400,     0x8000,     T_ENGINE_TICK },
    { "audio_engine(wild)",       PAT_ENG_WILD,  SIG_RIP,   12, 16, 0, 0x9000000, 0x16000000, T_ENGINE },
    { "audio_engine.tick(wild)",  PAT_ENG_WILD,  SIG_IMM32, 18, 0,  0, 0x400,     0x8000,     T_ENGINE_TICK },

    /* Data-only text store (Swiss hash table) + text_object_vtable */
    { "text_store.count",  PAT_TEXT_STORE, SIG_RIP, 0x14, 0x18, 0, 0x9000000, 0x16000000, T_TS_COUNT },
    { "text_store.bitmap", PAT_TEXT_STORE, SIG_RIP, 0x21, 0x25, 0, 0x9000000, 0x16000000, T_TS_BITMAP },
    { "text_store.pool",   PAT_TEXT_STORE, SIG_RIP, 0x3D, 0x41, 0, 0x9000000, 0x16000000, T_TS_POOL },
    { "text_store.stride", PAT_TEXT_STORE, SIG_RIP, 0x4D, 0x51, 0, 0x9000000, 0x16000000, T_TS_STRIDE },
    { "text_object_vtable",
      "48 85 F6 74 ?? 48 8D 05 ?? ?? ?? ?? 48 89 06 48 83 66 08 00 C3 "
      "CC CC CC CC CC CC CC CC CC CC CC 48 8B 05 ?? ?? ?? ?? C3 "
      "CC CC CC CC CC CC CC CC 48 8B 3E 48 85 FF 0F 85",
      SIG_RIP, 8, 12, 0, 0x8F00000, 0x14000000, T_TXT_CLASS },

    /* Native controller & radio wheel callback detection */
    { "pad0", PAT_PAD_UPD, SIG_RIP, 3, 7, 0, 0x9000000, 0x16000000, T_PAD0 },
    { "pad.held", "8B 43 ?? C5 F8 57 C0 89 43 ?? 48 B8 00 02 00 02 00 02 00 02 C7 43 ?? 00 00 00 00",
      SIG_IMM8, 2, 0, 0, 0x10, 0x100, T_PAD_HELD },
    { "radio_mgr.callbacks", "48 81 C7 ?? ?? ?? ?? 48 8D B0 FF FF 1F 00 48 39 C2 48 89 55 E0 0F 93 C0",
      SIG_IMM32, 3, 0, 0x10, 0x400, 0x4000, T_RO_CB },
    { "callback_vtable", "48 89 C3 48 8D 05 ?? ?? ?? ?? 48 89 03 C5 F8 11 43 08",
      SIG_RIP, 6, 10, 0, 0x8F00000, 0x14000000, T_CB_VT },

    /* Station current track (optional) */
    { "station_current_track(1)",
      "55 48 89 E5 41 56 53 48 83 3D ?? ?? ?? ?? 00 49 89 FE 0F 85 ?? ?? ?? ?? 49 8D 9E ?? ?? ?? ?? 48 89 DF E8 ?? ?? ?? ?? "
      "41 8B 46 ?? 48 85 C0 74 ?? 49 8B 4E ?? 4C 8B 74 C1 F8 41 8B 96 ?? ?? ?? ?? 83 E2 1F 83 FA 01 75 ?? 41 8B 56 ?? "
      "83 FA 05 74 ?? 83 FA 04 74 ?? 83 C2 FE 83 FA 03 76 ?? 48 FF C8 75 ?? 45 31 F6",
      SIG_MATCH, 0, 0, 0, 0x1000, 0x9800000, T_TRK_SITE },
    { "station_current_track(2)",
      "4C 8B B0 C0 01 00 00 4D 85 F6 0F 84 ?? ?? ?? ?? 4C 89 F7 E8 ?? ?? ?? ?? 48 85 C0 0F 85 ?? ?? ?? ?? 4C 89 F7 E8 ?? ?? ?? ?? "
      "48 85 C0 74 ?? 8B 90 F8 00 00 00",
      SIG_RIP, 37, 41, 0, 0x1000, 0x9800000, T_TRK_SITE },
};

struct compiled_spec {
    uint8_t bytes[160], mask[160];
    size_t plen, anchor;
};

int game_sig_scan_process(int (*rd_fn)(uint64_t addr, void *out, size_t len),
                          struct game_offsets *o, log_fn log) {
    enum { CHUNK = 256 * 1024, SUB = 16 * 1024, OVERLAP = 256, SCAN_MAX = 0x9800000 };
    uint8_t *buf = malloc(CHUNK + OVERLAP);
    size_t nspecs = sizeof SPECS / sizeof *SPECS;
    struct compiled_spec *cs = calloc(nspecs, sizeof *cs);
    int *spec_hits = calloc(nspecs, sizeof *spec_hits);
    uint64_t *spec_val = calloc(nspecs, sizeof *spec_val);
    if (!buf || !cs || !spec_hits || !spec_val || !rd_fn || !o) {
        free(buf); free(cs); free(spec_hits); free(spec_val); return 0;
    }

    for (size_t i = 0; i < nspecs; i++) {
        cs[i].plen = parse_pattern(SPECS[i].pat, cs[i].bytes, cs[i].mask, sizeof cs[i].bytes);
        while (cs[i].anchor < cs[i].plen && !cs[i].mask[cs[i].anchor]) cs[i].anchor++;
    }

    uint64_t bytes_read = 0;
    int bad_streak = 0;

    if (log) log("sig: scanning GTA VI .text from base 0x%llx (up to %u MB)",
                 (unsigned long long)o->base, SCAN_MAX >> 20);
    for (uint64_t rva = 0; rva < SCAN_MAX; rva += CHUNK) {
        uint64_t chunk_rva = rva;
        size_t want = (rva + CHUNK + OVERLAP <= SCAN_MAX) ? (CHUNK + OVERLAP) : (size_t)(SCAN_MAX - rva);
        size_t got_len = 0;
        if (rd_fn(o->base + chunk_rva, buf, want)) {
            got_len = want;
        } else {
            /* Partial page boundary (e.g. .text start/end): fall back to 16 KiB pages */
            for (size_t off = 0; off < want; off += SUB) {
                size_t slen = (off + SUB <= want) ? SUB : (want - off);
                if (!rd_fn(o->base + rva + off, buf + got_len, slen)) {
                    if (got_len) break;
                    continue;
                }
                if (!got_len) chunk_rva = rva + off;
                got_len += slen;
            }
        }
        if (!got_len) {
            if (++bad_streak >= 12 && bytes_read >= (16ULL << 20)) break;
            continue;
        }
        bad_streak = 0;
        bytes_read += got_len > CHUNK ? CHUNK : got_len;
        for (size_t i = 0; i < nspecs; i++) {
            if (spec_hits[i] < 0 || !cs[i].plen) continue;
            uint64_t v = 0;
            int rc = scan_compiled(buf, got_len, chunk_rva, cs[i].bytes, cs[i].mask, cs[i].plen, cs[i].anchor,
                                   SPECS[i].kind, SPECS[i].disp_off, SPECS[i].next_off, SPECS[i].extra,
                                   SPECS[i].min_v, SPECS[i].max_v, &v);
            if (rc < 0) {
                spec_hits[i] = -1; /* conflicting match in this chunk */
            } else if (rc == 1) {
                if (spec_hits[i] == 0) { spec_val[i] = v; spec_hits[i] = 1; }
                else if (spec_val[i] != v) { spec_hits[i] = -1; } /* conflicting match across chunks */
                else { spec_hits[i]++; }
            }
        }
    }

    /* Resolve each target in priority order (exact specs precede wildcard fallbacks). */
    int found[T_SIG_MAX] = { 0 };
    uint64_t vals[T_SIG_MAX] = { 0 };
    for (size_t i = 0; i < nspecs; i++) {
        int t = SPECS[i].target;
        if (found[t] || spec_hits[i] <= 0) continue;
        found[t] = 1;
        vals[t] = spec_val[i];
        if (log) log("sig: %s = 0x%llx (%d hit%s)", SPECS[i].name,
                     (unsigned long long)vals[t], spec_hits[i], spec_hits[i] == 1 ? "" : "s");
    }

    free(buf);
    free(cs);
    free(spec_hits);
    free(spec_val);

    int n = 0;
    if (found[T_RADIO_OBJ])   { o->radio_obj    = vals[T_RADIO_OBJ]; n++; }
    if (found[T_O_LIST])      { o->o_list       = (uint32_t)vals[T_O_LIST]; n++; }
    if (found[T_O_COUNT])     { o->o_count      = (uint32_t)vals[T_O_COUNT]; n++; }
    if (found[T_O_WHEEL])     { o->o_wheel      = (uint32_t)vals[T_O_WHEEL]; n++; }
    if (found[T_O_CHANGED])   { o->o_changed    = (uint32_t)vals[T_O_CHANGED]; n++; }
    if (found[T_O_VEH])       { o->o_veh        = (uint32_t)vals[T_O_VEH]; n++; }
    if (found[T_O_CUR])       { o->o_cur        = (uint32_t)vals[T_O_CUR]; n++; }
    if (found[T_ST_ASSET])    { o->st_asset     = (uint32_t)vals[T_ST_ASSET]; n++; }
    if (found[T_RI_VT])       { o->ri_vt        = vals[T_RI_VT]; n++; }
    if (found[T_WP_SID])      { o->wp_sound_id  = (uint32_t)vals[T_WP_SID]; n++; }
    if (found[T_MIXER])       { o->mixer_rva    = vals[T_MIXER]; n++; }
    if (found[T_MIXER_POOL])  { o->mixer_pool   = (uint32_t)vals[T_MIXER_POOL]; n++; }
    if (found[T_ENGINE])      { o->engine_rva   = vals[T_ENGINE]; n++; }
    if (found[T_ENGINE_TICK]) { o->engine_tick  = (uint32_t)vals[T_ENGINE_TICK]; n++; }
    if (found[T_TS_COUNT])    { o->ts_count     = vals[T_TS_COUNT]; n++; }
    if (found[T_TS_BITMAP])   { o->ts_bitmap    = vals[T_TS_BITMAP]; n++; }
    if (found[T_TS_POOL])     { o->ts_pool      = vals[T_TS_POOL]; n++; }
    if (found[T_TS_STRIDE])   { o->ts_stride    = vals[T_TS_STRIDE]; n++; }
    if (found[T_TXT_CLASS])   { o->txt_class    = o->base + vals[T_TXT_CLASS]; n++; }
    if (found[T_PAD0])        { o->pad0_rva     = vals[T_PAD0]; n++; }
    if (found[T_PAD_HELD])    { o->pad_held     = (uint32_t)vals[T_PAD_HELD]; n++; }
    if (found[T_RO_CB])       { o->ro_callbacks = (uint32_t)vals[T_RO_CB]; n++; }
    if (found[T_CB_VT])       { o->rw_cb_vt     = vals[T_CB_VT]; n++; }
    if (found[T_TRK_SITE])    { o->trk_site     = vals[T_TRK_SITE]; n++; }

    o->has_mixer_sigs = (found[T_RI_VT] && found[T_MIXER] && found[T_ENGINE]);
    o->has_text_store = (found[T_TS_COUNT] && found[T_TS_BITMAP] && found[T_TS_POOL] && found[T_TS_STRIDE] && found[T_TXT_CLASS]);
    o->has_pad_sigs   = (found[T_PAD0] && found[T_PAD_HELD]);
    o->scanned = n;
    if (log) log("sig: read %llu MB, resolved %d/%d symbols (mixer=%d text_store=%d pad=%d)",
                 (unsigned long long)(bytes_read >> 20), n, T_SIG_MAX,
                 o->has_mixer_sigs, o->has_text_store, o->has_pad_sigs);
    return n;
}
#endif
