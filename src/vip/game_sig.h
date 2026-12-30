// GTA VI (all regions: PPSA01547, PPSA29660, PPSA38500; v1.003+) runtime offset resolver, live AOB scanner, and cave relocator.
//
// Resolution order when attaching to a running GTA VI process:
//   1. Resolve real ASLR eboot.bin base via kernel_dynlib_mapbase_addr (essential on PS5 FW 14.xx+).
//   2. <data>/offsets_<TITLEID>_<VER>.ini -> <data>/offsets_<TITLEID>.ini -> <data>/offsets.ini
//   3. Live AOB byte-pattern scan of the game's executable image in memory (via DMAP physical copyout),
//      resolving radio_mgr, wave_player_vtable, mixer, audio_engine, text_store, pad0, callbacks, and
//      station_current_track automatically for GTA VI 01.002.xxx / 01.003.xxx+ and future patches.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "game_hook.h"

struct game_offsets {
    uint64_t base;              /* real runtime eboot.bin load base (ASLR-resolved on FW 14.xx) */
    uint64_t radio_obj;         /* RVA of global radio manager pointer */
    uint32_t o_list;            /* station pointer array inside radio_obj */
    uint32_t o_count;           /* total station count inside radio_obj */
    uint32_t o_wheel;           /* wheel station count inside radio_obj */
    uint32_t o_changed;         /* list-dirty byte inside radio_obj */
    uint32_t o_veh;             /* current vehicle pointer inside radio_obj */
    uint32_t o_cur;             /* tuned station pointer inside radio_obj */
    uint32_t o_on;              /* radio-active byte inside radio_obj */
    uint32_t o_room;            /* ambient room radio sound slots inside radio_obj */
    uint32_t st_asset;          /* station->asset pointer offset */
    uint32_t min_stations;      /* sanity lower bound for station count */
    uint32_t max_stations;      /* sanity upper bound for station count */
    /* Audio wave-player & native remote-mmap mixer */
    uint64_t ri_vt;             /* wave_player_vtable slot 0 RVA */
    uint64_t ri_genf;           /* original GenerateFrame RVA (read live from [base+ri_vt]) */
    uint64_t ri_st;             /* legacy state block RVA */
    uint64_t ri_cave;           /* legacy code cave RVA */
    uint64_t mixer_rva;         /* global audio mixer pointer RVA ([[mixer]+mixer_pool] = float pool) */
    uint32_t mixer_pool;        /* buffer pool pointer offset inside mixer (+0x28) */
    uint64_t engine_rva;        /* global audio engine pointer RVA ([[engine]+engine_tick] = tick) */
    uint32_t engine_tick;       /* mixer tick offset inside audio engine (+0x1548) */
    uint32_t wp_sound_id;       /* wave_player->sound_id offset (+0x34) */
    /* Radio wheel live label (data-only text_store Swiss table, zero .text patches) */
    uint64_t txt_obj;           /* optional cached heap address of station text object */
    uint64_t txt_class;         /* text_object_vtable absolute address (base + RVA) */
    uint64_t txt_a;             /* legacy double-buffer A RVA */
    uint64_t txt_b;             /* legacy double-buffer B RVA */
    uint64_t txt_site;          /* legacy text lookup RVA */
    uint64_t txt_cave;          /* legacy text capture cave RVA */
    uint64_t txt_slot;          /* legacy text capture slot RVA */
    uint64_t ts_count;          /* text_store.count RVA */
    uint64_t ts_bitmap;         /* text_store.bitmap RVA */
    uint64_t ts_pool;           /* text_store.pool RVA */
    uint64_t ts_stride;         /* text_store.stride RVA */
    /* Track line & controller */
    uint64_t trk_site;          /* station_current_track function RVA */
    uint64_t trk_cave;          /* legacy track blanking cave RVA */
    uint64_t trk_slot;          /* legacy track slot RVA */
    uint64_t pad0_rva;          /* CPad[0] global RVA */
    uint32_t pad_held;          /* CPad::held offset (+0x30) */
    uint32_t ro_callbacks;      /* radio_obj callback list offset (+0xD88) */
    uint64_t rw_cb_vt;          /* callback entry vtable RVA */
    uint64_t timeflags;         /* time/pause/wheel flags RVA */
    uint64_t mvfg_bridge;       /* ps5-mvfg shared bridge RVA */
    /* Resolution flags */
    int from_ini;               /* 1 if any override came from offsets*.ini */
    int scanned;                /* number of symbols resolved via live AOB scan */
    int has_mixer_sigs;         /* 1 when ri_vt + mixer_rva + engine_rva are resolved */
    int has_text_store;         /* 1 when text_store (count/bitmap/pool/stride) + txt_class are resolved */
    int has_pad_sigs;           /* 1 when pad0_rva + pad_held are resolved */
};

enum {
    SIG_MATCH = 0,          /* RVA of pattern match + extra */
    SIG_RIP   = 1,          /* RVA resolved from rel32 at disp_off, next instruction at next_off */
    SIG_IMM32 = 2,          /* uint32 immediate at disp_off */
    SIG_IMM8  = 3           /* uint8 immediate at disp_off */
};

/* Initializes `o` with the baseline GTA VI layout. */
void game_sig_defaults(struct game_offsets *o);

/* Applies overrides from an INI text buffer ("key = 0xHEX", # comments). Returns number of applied keys. */
int game_sig_parse_ini(const char *text, struct game_offsets *o);

/* Loads <data_dir>/offsets.ini if present. Returns number of applied keys (0 if missing). */
int game_sig_load_ini(const char *data_dir, struct game_offsets *o);

/* Region- & version-aware INI loader. Tries in order:
 *   1. <data_dir>/offsets_<title_id>_<game_ver>.ini (e.g. offsets_PPSA01547_01.003.001.ini)
 *   2. <data_dir>/offsets_<title_id>.ini            (e.g. offsets_PPSA01547.ini)
 *   3. <data_dir>/offsets.ini
 * Copies the matched path into `loaded_path` (if non-NULL) and returns applied key count (0 if none). */
int game_sig_load_ini_for(const char *data_dir, const char *title_id, const char *game_ver,
                          struct game_offsets *o, char *loaded_path, size_t path_cap);

/* Scans `buf` (loaded at `buf_rva`, size `buf_len`) for an IDA-style hex pattern ("48 8B 05 ?? ?? ?? ??").
 * On unique resolved value within this chunk, writes *out_val and returns 1.
 * Returns 0 if not found, -1 if conflicting matches exist in this chunk. */
int game_sig_scan_buf(const uint8_t *buf, size_t buf_len, uint64_t buf_rva,
                      const char *pattern, int kind, int disp_off, int next_off, int64_t extra,
                      uint64_t *out_val);

/* Dynamically assembles the 42-byte text-lookup capture cave and 5-byte entry jump for arbitrary RVAs. */
int game_sig_build_txt_cave(uint64_t site_rva, uint64_t cave_rva, uint64_t slot_rva,
                            uint32_t station_hash, const uint8_t orig8[8],
                            uint8_t cave_out[42], uint8_t jmp_out[5]);

/* Dynamically assembles the 24-byte track-blanking cave and 5-byte entry jump for arbitrary RVAs. */
int game_sig_build_trk_cave(uint64_t site_rva, uint64_t cave_rva, uint64_t slot_rva,
                            const uint8_t orig7[7],
                            uint8_t cave_out[24], uint8_t jmp_out[5]);

#ifndef GAME_SIG_NO_PS5
/* Runs live signature scanning over the running game process using `rd_fn` starting at `o->base`.
 * Updates `o` in place and returns number of resolved symbols. */
int game_sig_scan_process(int (*rd_fn)(uint64_t addr, void *out, size_t len),
                          struct game_offsets *o, log_fn log);
#endif
