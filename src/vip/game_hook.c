// GTA VI game integration (all regions: PPSA01547, PPSA29660, PPSA38500; FW 14.42+ ASLR; GTA VI 1.002/1.003+):
//   1. Resolves eboot.bin's real ASLR load base via kernel_dynlib_mapbase_addr (essential on PS5 FW 14.xx).
//   2. Loads optional offsets_<TITLEID>_<VER>.ini / offsets_<TITLEID>.ini / offsets.ini and runs live AOB
//      signature scanning over .text via DMAP physical copyout to resolve all game RVAs automatically.
//   3. Allocates a clean 256 KiB RWX block inside the game via a 5 ms one-shot remote mmap bootstrap
//      (zero .text code caves, zero collision with ViceFX / FGNG / VI-Patch) and installs the freestanding
//      stereo mixer on wave_player_vtable[0].
//   4. Unlocks the hidden station (0xFD094486) on the radio wheel and updates its live station/track text
//      via data-only Swiss hash-table lookup in GTA VI's text_store (zero .text patches).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "../player/klock.h"
#include "native_mixer.h"
#include "game_hook.h"
#include "game_sig.h"
#include "label.h"

#define HIDDEN_HASH 0xFD094486u
#define ICON_DONOR  0x914C61B6u     /* hidden donor station whose wheel icon key ours borrows */
#define FX_REF      0x0020283Cu     /* hidden station mono-sum effect ref to clear */
#define TXT_NAME    "Thrillbilly Mud Club Radio"

static log_fn L;
static char g_data_dir[160];
static char g_title_id[16];
static char g_game_ver[32];
static struct game_offsets g_off;
static int g_off_ready;
static pid_t g_pid = -1;
static int g_state;                 /* 0 not tried, 1 installed, -1 refused for this game */
static uint64_t g_station;
static uint16_t g_sound_id = 0xFFFFu;
static double g_stable_since;
static uint64_t g_stable_obj;

/* Native remote-mmap mixer block state */
static uint64_t g_block;            /* VA of our 256 KiB RWX block in game space */
static uint64_t g_orig_genf;        /* original wave_player_vtable[0] */
static uint32_t g_wpos;             /* frames written to ring */
static float    g_gain = 0.5f / 32768.0f;
static uint32_t g_last_ticks;
static double   g_ticks_at;
static double   g_now;

/* Safe readers/writers: try mdbg first, then DMAP physical fallback (bypasses XOM .text & RELRO). */
static int rd(uint64_t a, void *o, size_t n) {
    return g_pid > 0 && (kx_mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0 ||
                         kx_proc_copyout(g_pid, (intptr_t)a, o, n) == 0);
}
static int wr(uint64_t a, const void *i, size_t n) {
    if (g_pid <= 0) return 0;
    if (kx_mdbg_copyin(g_pid, i, (intptr_t)a, n) == 0) return 1;
    const uint8_t *s = (const uint8_t *)i;
    while (n) {
        size_t k = 0x1000u - (size_t)(a & 0xFFFu);
        if (k > n) k = n;
        if (kx_proc_copyin(g_pid, s, (intptr_t)a, k) != 0) return 0;
        s += k; a += k; n -= k;
    }
    return 1;
}
static int wr_prot(uint64_t a, const void *i, size_t n) {
    uint64_t start = a & ~0x3FFFULL, end = (a + n + 0x3FFFULL) & ~0x3FFFULL;
    int cur = kx_get_vmem_protection(g_pid, (intptr_t)start, end - start);
    if (cur < 0 || !(cur & PROT_WRITE)) {
        int rc = kx_set_vmem_protection(g_pid, (intptr_t)start, end - start,
                                        (cur > 0 ? cur : PROT_READ | PROT_EXEC) | PROT_WRITE);
        if (rc) rc = kx_mprotect(g_pid, (intptr_t)start, end - start,
                                 (cur > 0 ? cur : PROT_READ | PROT_EXEC) | PROT_WRITE);
        if (rc) {
            /* Fall back to direct DMAP physical write via kx_proc_copyin (bypasses RELRO) */
            return kx_proc_copyin(g_pid, i, (intptr_t)a, n) == 0;
        }
    }
    return wr(a, i, n);
}

void game_init(log_fn log, const char *data_dir) {
    L = log;
    snprintf(g_data_dir, sizeof g_data_dir, "%s", data_dir ? data_dir : "");
    game_sig_defaults(&g_off);
}

void game_set_title(const char *title_id, const char *game_ver) {
    snprintf(g_title_id, sizeof g_title_id, "%s", title_id ? title_id : "");
    snprintf(g_game_ver, sizeof g_game_ver, "%s", game_ver ? game_ver : "");
}

const struct game_offsets *game_active_offsets(void) { return &g_off; }

/* Resolves eboot.bin's actual runtime ASLR load base on PS5 FW 14.xx+. */
static uint64_t resolve_eboot_base(pid_t pid) {
    uint32_t h = 0;
    intptr_t mb = 0;
    if (kx_dynlib_handle(pid, "eboot.bin", &h) == 0) mb = kx_dynlib_mapbase_addr(pid, h);
    if (!mb) mb = kx_dynlib_mapbase_addr(pid, 0);
    if (mb > 0x10000) return (uint64_t)mb;
    return 0x400000ULL;
}

static uint64_t find_libkernel_sym(const char *name, const char *nid) {
    static const char *const libs[] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx" };
    for (int i = 0; i < 3; i++) {
        uint32_t h = 0;
        if (kx_dynlib_handle(g_pid, libs[i], &h) == 0) {
            intptr_t p = kx_dynlib_dlsym(g_pid, h, name);
            if (!p && nid) p = kx_dynlib_resolve(g_pid, h, nid);
            if (p) return (uint64_t)p;
        }
    }
    return 0;
}

/* Resolves ASLR base, optional offsets*.ini profile, and live AOB signatures for this game PID. */
static void resolve_offsets(void) {
    game_sig_defaults(&g_off);
    uint64_t real_base = resolve_eboot_base(g_pid);
    g_off.base = real_base;
    g_off.txt_class = real_base + 0xA3B7D20ULL;
    L("game: eboot.bin runtime base 0x%llx (title %s ver %s)",
      (unsigned long long)real_base, g_title_id[0] ? g_title_id : "unknown",
      g_game_ver[0] ? g_game_ver : "unknown");

    char loaded[320] = "";
    int n_ini = g_data_dir[0] ? game_sig_load_ini_for(g_data_dir, g_title_id, g_game_ver, &g_off, loaded, sizeof loaded) : 0;
    if (n_ini) {
        if (g_off.base == 0x400000ULL && real_base != 0x400000ULL) g_off.base = real_base;
        g_off.has_mixer_sigs = (g_off.ri_vt && g_off.mixer_rva && g_off.engine_rva);
        g_off.has_text_store = (g_off.ts_count && g_off.ts_bitmap && g_off.ts_pool && g_off.ts_stride && g_off.txt_class);
        g_off.has_pad_sigs   = (g_off.pad0_rva && g_off.pad_held);
        L("game: loaded %d custom offset(s) from %s", n_ini, loaded);
    }

    uint64_t slot = 0, genf = g_off.base + g_off.ri_genf;
    int vt_match = rd(g_off.base + g_off.ri_vt, &slot, 8) && slot == genf;
    if (vt_match) {
        g_off.has_mixer_sigs = 1;
        g_off.has_text_store = 1;
        g_off.has_pad_sigs = 1;
        L("game: baseline vtable matched (0x%llx) — using direct layout", (unsigned long long)slot);
    } else if (!n_ini) {
        L("game: running live 1.003+ AOB signature scan from base 0x%llx (slot 0x%llx vs 0x%llx)",
          (unsigned long long)g_off.base, (unsigned long long)slot, (unsigned long long)genf);
        game_sig_scan_process(rd, &g_off, L);
    }
    g_off_ready = 1;
}

/* Checks if candidate 256 KiB address `b` holds an earlier Vice Radio FM mixer block. */
static int block_is_ours(uint64_t b) {
    uint64_t tag[2] = { 0, 0 };
    return rd(b + VRFM_TAG_OFF, tag, sizeof tag) && tag[0] == VRFM_TAG_MAGIC && tag[1] == b;
}

/* Finds a free 256-byte zeroed gap in a writable RW .bss page of the game image for the 5 ms bootstrap. */
static uint64_t find_boot_gap(void) {
    uint8_t buf[256];
    /* 1. On 01.002 baseline only, try known safe .bss tail offsets first if writable and completely zeroed */
    if (!g_off.scanned) {
        static const uint64_t hints[] = { 0xE7C5D00ULL, 0xE7C5E00ULL, 0xE7C5F00ULL };
        for (size_t i = 0; i < sizeof hints / sizeof *hints; i++) {
            uint64_t a = g_off.base + hints[i];
            int p = kx_get_vmem_protection(g_pid, (intptr_t)a, 256);
            if (p < 0 || (p & (PROT_READ | PROT_WRITE)) != (PROT_READ | PROT_WRITE)) continue;
            if (!rd(a, buf, sizeof buf)) continue;
            int z = 1;
            for (size_t k = 0; k < sizeof buf; k++) if (buf[k]) { z = 0; break; }
            if (z) return a;
        }
    }
    /* 2. Dynamically locate the actual RW .bss tail for GTA VI 01.003.xxx+ by walking forward from the highest
          known RW global until the segment ends, then taking the last clean zeroed 256-byte slot. */
    uint64_t top = g_off.engine_rva;
    if (g_off.radio_obj > top) top = g_off.radio_obj;
    if (g_off.ts_bitmap > top) top = g_off.ts_bitmap;
    if (g_off.pad0_rva > top)  top = g_off.pad0_rva;
    if (!top) return 0;

    uint64_t cur = (g_off.base + top + 0x1000ULL) & ~0xFFFULL;
    uint64_t last_rw_page = 0;
    for (uint64_t step = 0; step < 512; step++) { /* up to +2 MiB past highest known global */
        int p = kx_get_vmem_protection(g_pid, (intptr_t)(cur + step * 0x1000ULL), 0x1000);
        if (p < 0 || (p & (PROT_READ | PROT_WRITE)) != (PROT_READ | PROT_WRITE)) {
            if (last_rw_page) break;
            continue;
        }
        last_rw_page = cur + step * 0x1000ULL;
    }
    if (!last_rw_page) return 0;
    /* Scan backwards across the last 8 RW pages for a completely zeroed 256-byte aligned window */
    for (int pg = 0; pg < 8; pg++) {
        uint64_t page = last_rw_page - (uint64_t)pg * 0x1000ULL;
        if (kx_get_vmem_protection(g_pid, (intptr_t)page, 0x1000) < (PROT_READ | PROT_WRITE)) continue;
        for (int off = 0xE00; off >= 0x100; off -= 0x100) {
            uint64_t cand = page + (uint64_t)off;
            uint64_t rel = cand - g_off.base;
            if (rel >= 0xE7C5800ULL && rel < 0xE7C6800ULL) continue; /* leave ps5-mvfg bridge / legacy tail alone */
            if (!rd(cand, buf, sizeof buf)) continue;
            int z = 1;
            for (size_t k = 0; k < sizeof buf; k++) if (buf[k]) { z = 0; break; }
            if (z) return cand;
        }
    }
    return 0;
}

/* Allocates (or reuses) our dedicated 256 KiB RWX block via one-shot remote mmap through wave_player_vtable[0]. */
static uint64_t map_mixer_block(uint64_t vt_va, uint64_t orig_genf) {
    static const uint64_t cands[] = {
        0x71000000ULL, 0x71040000ULL, 0x71080000ULL, 0x710C0000ULL,
        0x72000000ULL, 0x73000000ULL, 0x74000000ULL,
        0x0EC80000ULL, 0x0ECC0000ULL, 0x0ED00000ULL
    };
    uint64_t free_cand = 0;
    for (size_t i = 0; i < sizeof cands / sizeof *cands; i++) {
        uint64_t b = cands[i];
        int pb = kx_get_vmem_protection(g_pid, (intptr_t)b, VRFM_BLK_SIZE);
        if (pb < 0) {
            if (!free_cand) free_cand = b;
            continue;
        }
        if (block_is_ours(b)) {
            if (pb != 7) kx_set_vmem_protection(g_pid, (intptr_t)b, VRFM_BLK_SIZE, 7);
            L("game: reusing existing Vice Radio mixer block at 0x%llx", (unsigned long long)b);
            return b;
        }
    }
    if (!free_cand) { L("game: no free candidate address for mixer block"); return 0; }

    uint64_t fn_mmap = find_libkernel_sym("mmap", "BPE9s9vQQXo");
    uint64_t fn_err  = find_libkernel_sym("__error", "9BcDQgMQ74U");
    if (!fn_mmap) { L("game: libkernel mmap symbol not found"); return 0; }

    uint64_t gap = find_boot_gap();
    if (!gap) { L("game: no free 256-byte .bss bootstrap gap found"); return 0; }

    int p0 = kx_get_vmem_protection(g_pid, (intptr_t)gap, 256);
    if (p0 < 0) p0 = PROT_READ | PROT_WRITE;
    if (kx_set_vmem_protection(g_pid, (intptr_t)gap, 256, 7) != 0) {
        L("game: failed to set bootstrap gap 0x%llx RWX (was %d)", (unsigned long long)gap, p0);
        return 0;
    }

    uint8_t boot[256];
    memcpy(boot, VRFM_BOOT, sizeof boot);
    uint64_t blk_sz = VRFM_BLK_SIZE;
    memcpy(boot + VRFM_BOOT_OLD,   &orig_genf, 8);
    memcpy(boot + VRFM_BOOT_MMAP,  &fn_mmap,   8);
    memcpy(boot + VRFM_BOOT_ERROR, &fn_err,    8);
    memcpy(boot + VRFM_BOOT_BLK,   &free_cand, 8);
    memcpy(boot + VRFM_BOOT_SIZE,  &blk_sz,    8);

    if (!wr(gap, boot, sizeof boot)) {
        kx_set_vmem_protection(g_pid, (intptr_t)gap, 256, p0);
        L("game: bootstrap write failed at 0x%llx", (unsigned long long)gap);
        return 0;
    }

    L("game: running one-shot remote mmap(0x%llx, 256 KiB) via gap 0x%llx",
      (unsigned long long)free_cand, (unsigned long long)gap);
    if (!wr_prot(vt_va, &gap, 8)) {
        uint8_t zero[256] = { 0 };
        wr(gap, zero, sizeof zero);
        kx_set_vmem_protection(g_pid, (intptr_t)gap, 256, p0);
        L("game: wave_player_vtable[0] bootstrap swap failed");
        return 0;
    }

    uint32_t flag = 0, err = 0;
    uint64_t res = 0;
    for (int i = 0; i < 200; i++) { /* up to 2 seconds; usually completes in ~5 ms */
        usleep(10000);
        if (rd(gap + VRFM_BOOT_FLAG, &flag, 4) && flag == 2) break;
    }
    rd(gap + VRFM_BOOT_ERR, &err, 4);
    rd(gap + VRFM_BOOT_RESULT, &res, 8);

    /* Always restore vtable slot, zero gap, and restore original page protection */
    wr_prot(vt_va, &orig_genf, 8);
    usleep(20000); /* let any in-flight call exit the 2-instruction chain jump */
    {
        uint8_t zero[256] = { 0 };
        wr(gap, zero, sizeof zero);
        kx_set_vmem_protection(g_pid, (intptr_t)gap, 256, p0);
    }

    if (flag != 2 || res != free_cand) {
        L("game: remote mmap failed (flag=%u res=0x%llx want=0x%llx err=%u)",
          flag, (unsigned long long)res, (unsigned long long)free_cand, err);
        return 0;
    }
    if (kx_set_vmem_protection(g_pid, (intptr_t)res, VRFM_BLK_SIZE, 7) != 0) {
        L("game: failed to set mapped block 0x%llx RWX", (unsigned long long)res);
        return 0;
    }
    L("game: mapped dedicated 256 KiB RWX mixer block at 0x%llx", (unsigned long long)res);
    return res;
}

/* Installs our freestanding zero-collision native mixer on wave_player_vtable[0]. */
static int install_native_mixer(void) {
    if (!g_off.has_mixer_sigs) {
        L("game: missing mixer AOB signatures (ri_vt=0x%llx mixer=0x%llx engine=0x%llx): radio hook off",
          (unsigned long long)g_off.ri_vt, (unsigned long long)g_off.mixer_rva, (unsigned long long)g_off.engine_rva);
        return 0;
    }
    uint64_t vt_va = g_off.base + g_off.ri_vt;
    uint64_t slot = 0;
    if (!rd(vt_va, &slot, 8) || !slot) {
        L("game: wave_player_vtable[0] at 0x%llx unreadable (read 0x%llx)", (unsigned long long)vt_va, (unsigned long long)slot);
        return 0;
    }

    /* Check if slot already points to our own reused mixer block from an earlier payload run */
    uint64_t blk = 0;
    uint64_t orig = slot;
    if (block_is_ours(slot)) {
        blk = slot;
        struct vrfm_mixer_st prev;
        if (!rd(blk + VRFM_ST_OFF, &prev, sizeof prev) || !prev.old) {
            L("game: reused mixer block missing original GenerateFrame");
            return 0;
        }
        orig = prev.old;
        g_wpos = prev.rpos;
        L("game: re-attaching to live mixer block 0x%llx (orig GenerateFrame 0x%llx)",
          (unsigned long long)blk, (unsigned long long)orig);
    } else {
        if (slot < g_off.base || slot >= g_off.base + 0xB000000ULL) {
            L("game: wave_player_vtable[0] = 0x%llx outside eboot code range [0x%llx..+176M]: radio hook off",
              (unsigned long long)slot, (unsigned long long)g_off.base);
            return 0;
        }
        blk = map_mixer_block(vt_va, orig);
        if (!blk) return 0;

        /* Write freestanding mixer code + initialized state + reuse tag */
        struct vrfm_mixer_st st;
        memset(&st, 0, sizeof st);
        st.old      = orig;
        st.mixer    = g_off.base + g_off.mixer_rva;
        st.engine   = g_off.base + g_off.engine_rva;
        st.pool_off = g_off.mixer_pool ? g_off.mixer_pool : 0x28u;
        st.tick_off = g_off.engine_tick ? g_off.engine_tick : 0x1548u;
        st.target   = 0xFFFFu;
        st.gain     = g_gain;
        st.enabled  = 0;
        st.quiet    = 1;

        uint64_t tag[2] = { VRFM_TAG_MAGIC, blk };
        if (!wr(blk, VRFM_MIXER, sizeof VRFM_MIXER) ||
            !wr(blk + VRFM_ST_OFF, &st, sizeof st) ||
            !wr(blk + VRFM_TAG_OFF, tag, sizeof tag)) {
            L("game: failed to write mixer image into 0x%llx", (unsigned long long)blk);
            return 0;
        }
        if (!wr_prot(vt_va, &blk, 8)) {
            L("game: wave_player_vtable[0] write failed");
            return 0;
        }
        g_wpos = 0;
    }

    g_block = blk;
    g_orig_genf = orig;
    L("game: native mixer active at 0x%llx (vt=0x%llx orig=0x%llx mixer=0x%llx engine=0x%llx)",
      (unsigned long long)blk, (unsigned long long)g_off.ri_vt, (unsigned long long)orig,
      (unsigned long long)g_off.mixer_rva, (unsigned long long)g_off.engine_rva);
    return 1;
}

/* Unlocks the hidden Thrillbilly station on the radio wheel and binds its sound_id to our native mixer. */
static uint64_t unlock(uint64_t obj) {
    static uint64_t list[256];
    uint32_t count = 0, wheel = 0, maxo = 0;
    uint64_t st = 0, as = 0;
    rd(obj + g_off.o_count, &count, 4);
    rd(obj + g_off.o_wheel, &wheel, 4);
    if (!count || count > 256 || !rd(obj + g_off.o_list, list, 8ull * count)) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t a = 0;
        uint32_t h = 0, o = 0;
        if (!list[i] || !rd(list[i] + g_off.st_asset, &a, 8) || !a || !rd(a + 8, &h, 4)) continue;
        if (i < wheel && h != HIDDEN_HASH && rd(a + 0xC, &o, 4) && o > maxo && o < 1000000) maxo = o;
        if (h == HIDDEN_HASH) { st = list[i]; as = a; }
    }
    if (!st) { L("game: hidden station 0x%x not in the list (%u entries)", HIDDEN_HASH, count); return 0; }

    uint16_t sid = 0xFFFFu;
    rd(st + 0x8, &sid, 2);
    g_sound_id = sid;

    uint32_t fl = 0, ord = 0, fx = 0, nofx = 0xFFFFFFFFu;
    unsigned char one = 1;
    rd(as + 1, &fl, 4);
    rd(as + 0xC, &ord, 4);
    uint32_t nfl = fl & ~0x30u, nord = maxo + 1000;
    if (nfl != fl) wr(as + 1, &nfl, 4);
    if (ord <= maxo) wr(as + 0xC, &nord, 4);
    wr(obj + g_off.o_changed, &one, 1);
    if (rd(as + 0x2C, &fx, 4) && fx == FX_REF) wr(as + 0x2C, &nofx, 4);

    /* Borrow icon key from hidden donor station so our station has a wheel tile */
    uint64_t tab = 0, donor = 0;
    uint16_t cnt = 0;
    int mine = -1;
    rd(obj + 0x8, &tab, 8);
    rd(obj + 0x10, &cnt, 2);
    for (int i = 0; tab && i < cnt && i < 64; i++) {
        uint32_t h = 0;
        if (!rd(tab + (uint64_t)i * 0x18, &h, 4)) continue;
        if (h == HIDDEN_HASH) mine = i;
        else if (h == ICON_DONOR) rd(tab + (uint64_t)i * 0x18 + 8, &donor, 8);
    }
    if (mine >= 0 && donor) wr(tab + (uint64_t)mine * 0x18 + 8, &donor, 8);

    /* Bind sound_id & enable native mixer */
    if (g_block && sid != 0xFFFFu) {
        uint32_t target = sid, en = 1;
        wr(g_block + VRFM_ST_OFF + offsetof(struct vrfm_mixer_st, target), &target, 4);
        wr(g_block + VRFM_ST_OFF + offsetof(struct vrfm_mixer_st, gain), &g_gain, 4);
        wr(g_block + VRFM_ST_OFF + offsetof(struct vrfm_mixer_st, enabled), &en, 4);
    }

    L("game: Vice Radio station 0x%llx unlocked on wheel (sound_id=%u, flags %x->%x, order %u->%u, icon=%s)",
      (unsigned long long)st, (unsigned)sid, fl, nfl, ord, ord <= maxo ? nord : ord,
      mine >= 0 && donor ? "borrowed" : "none");
    return st;
}

/* ---- Data-only Swiss hash-table text_store lookup (zero .text patches) ---- */
static uint64_t g_txt;
static uint32_t g_ts_next, g_ts_count, g_ts_stride;
static uint64_t g_ts_pool;
static uint8_t *g_ts_bits;
static size_t   g_ts_bits_sz;
static int      g_ts_state; /* 0 = idle, 1 = scanning, 2 = done */

static void ts_reset(void) {
    free(g_ts_bits);
    g_ts_bits = NULL;
    g_ts_bits_sz = 0;
    g_ts_next = g_ts_count = g_ts_stride = 0;
    g_ts_pool = 0;
    g_ts_state = 0;
}

static int text_ok(uint64_t o, uint64_t *str) {
    uint64_t cls = 0;
    char cur[sizeof TXT_NAME] = "";
    if (!o || !rd(o, &cls, 8) || cls != g_off.txt_class || !rd(o + 8, str, 8) || !*str) return 0;
    if (g_block && (*str == g_block + VRFM_TXT_A_OFF || *str == g_block + VRFM_TXT_B_OFF)) return 1;
    return rd(*str, cur, sizeof TXT_NAME - 1) && !memcmp(cur, TXT_NAME, sizeof TXT_NAME - 1);
}

static void text_store_step(void) {
    if (!g_off.has_text_store || g_ts_state == 2) return;
    if (g_ts_state == 0) {
        uint64_t bmp = 0;
        if (!rd(g_off.base + g_off.ts_count, &g_ts_count, 4) ||
            !rd(g_off.base + g_off.ts_bitmap, &bmp, 8) ||
            !rd(g_off.base + g_off.ts_pool, &g_ts_pool, 8) ||
            !rd(g_off.base + g_off.ts_stride, &g_ts_stride, 4) ||
            !g_ts_count || g_ts_count > 65536 || !bmp || !g_ts_pool || !g_ts_stride || g_ts_stride > 0x1000) {
            return;
        }
        g_ts_bits_sz = (g_ts_count + 7) / 8;
        g_ts_bits = calloc(1, g_ts_bits_sz);
        if (!g_ts_bits || !rd(bmp, g_ts_bits, g_ts_bits_sz)) { ts_reset(); return; }
        g_ts_next = 0;
        g_ts_state = 1;
    }
    const uint8_t h7 = (uint8_t)(HIDDEN_HASH & 0x7Fu);
    for (int budget = 0; g_ts_next < g_ts_count && budget < 32; g_ts_next++) {
        uint32_t idx = g_ts_next;
        if (!(g_ts_bits[idx >> 3] & (1u << (idx & 7)))) continue;
        budget++;
        uint64_t store = 0, table = 0, groups = 0;
        uint32_t gcnt = 0;
        if (!rd(g_ts_pool + (uint64_t)idx * g_ts_stride, &store, 8) || !store ||
            !rd(store, &table, 8) || !table ||
            !rd(table, &gcnt, 4) || !gcnt || gcnt > 0x10000 || (gcnt & (gcnt - 1)) ||
            !rd(table + 8, &groups, 8) || !groups) continue;

        uint32_t grp_idx = (HIDDEN_HASH >> 7) & (gcnt - 1);
        for (uint32_t p = 0; p < gcnt && p < 16; p++, grp_idx = (grp_idx + 1) & (gcnt - 1)) {
            uint8_t grp[0x110];
            if (!rd(groups + (uint64_t)grp_idx * 0x110, grp, sizeof grp)) break;
            int empty = 0, hit = 0;
            for (int i = 0; i < 16; i++) {
                if (grp[i] & 0x80) empty = 1;
                uint32_t key = 0;
                memcpy(&key, grp + 0x10 + i * 16, 4);
                if (grp[i] != h7 || key != HIDDEN_HASH) continue;
                uint64_t obj = 0, sptr = 0;
                memcpy(&obj, grp + 0x10 + i * 16 + 8, 8);
                if (obj && text_ok(obj, &sptr)) {
                    g_txt = obj;
                    g_ts_state = 2;
                    L("game: found wheel text object 0x%llx in text_store[%u] (data-only, zero code hooks)",
                      (unsigned long long)obj, idx);
                    free(g_ts_bits); g_ts_bits = NULL;
                    return;
                }
                hit = 1;
            }
            if (hit || empty) break;
        }
    }
    if (g_ts_next >= g_ts_count) {
        g_ts_state = 2;
        free(g_ts_bits); g_ts_bits = NULL;
    }
}

void game_label(const char *label, int sources, int volume, int lang) {
    static char last[WHEEL_CAP];
    static pid_t for_pid;
    char t[WHEEL_CAP], now[WHEEL_CAP];
    uint64_t str = 0;
    if (g_pid <= 0 || !g_station || !g_block) return;
    if (for_pid != g_pid) { for_pid = g_pid; last[0] = 0; g_txt = 0; ts_reset(); }
    if (!text_ok(g_txt, &str)) { text_store_step(); return; }

    uint64_t a = g_block + VRFM_TXT_A_OFF, b = g_block + VRFM_TXT_B_OFF;
    int mine = (str == a || str == b);
    wheel_text(t, label, sources, volume, lang);
    size_t l = strlen(last) + 1;
    if (mine && last[0] && (!rd(str, now, l) || memcmp(now, last, l))) last[0] = 0;
    if (!strcmp(t, last)) return;
    uint64_t dst = (str == a) ? b : a;
    if (!wr(dst, t, strlen(t) + 1) || !wr(g_txt + 8, &dst, 8)) { L("game: wheel text write failed"); return; }
    if (mine) wr(str, t, strlen(t) + 1);
    memcpy(last, t, sizeof last);
    L("game: wheel text \"%s\"", t);
}

/* ---- Native Audio Ring API ---- */
int game_hook_active(void) { return g_state == 1 && g_block != 0 && g_station != 0; }
int game_mixer_playing(void) { return g_block && g_ticks_at > 0 && (g_now - g_ticks_at) < 1.2; }

long game_ring_fill(void) {
    if (!g_block || !g_station) return -1;
    struct vrfm_mixer_st st;
    if (!rd(g_block + VRFM_ST_OFF, &st, sizeof st) || !st.enabled) return -1;
    if (st.ticks != g_last_ticks) {
        g_last_ticks = st.ticks;
        g_ticks_at = g_now;
    }
    uint32_t q = g_wpos - st.rpos;
    if (q > VRFM_RING_FRAMES) {
        g_wpos = st.rpos;
        wr(g_block + VRFM_ST_OFF + offsetof(struct vrfm_mixer_st, wpos), &g_wpos, 4);
        q = 0;
    }
    return (long)q;
}

void game_ring_write(const int16_t *frames, uint32_t n) {
    if (!g_block || !g_station || !n) return;
    while (n) {
        uint32_t at = g_wpos & (VRFM_RING_FRAMES - 1);
        uint32_t k = (VRFM_RING_FRAMES - at < n) ? (VRFM_RING_FRAMES - at) : n;
        if (!wr(g_block + VRFM_RING_OFF + (uint64_t)at * 4, frames, (size_t)k * 4)) {
            L("game: native mixer ring write failed");
            return;
        }
        g_wpos += k;
        frames += k * 2;
        n -= k;
    }
    wr(g_block + VRFM_ST_OFF + offsetof(struct vrfm_mixer_st, wpos), &g_wpos, 4);
}

void game_ring_gain(float gain) {
    g_gain = gain;
    if (g_block) wr(g_block + VRFM_ST_OFF + offsetof(struct vrfm_mixer_st, gain), &gain, 4);
}

void game_ring_flush(void) {
    if (!g_block) return;
    uint32_t rpos = 0;
    if (rd(g_block + VRFM_ST_OFF + offsetof(struct vrfm_mixer_st, rpos), &rpos, 4)) {
        g_wpos = rpos;
        wr(g_block + VRFM_ST_OFF + offsetof(struct vrfm_mixer_st, wpos), &g_wpos, 4);
    }
}

uint64_t game_station(void) { return g_station; }
uint32_t game_flags(void) {
    if (g_pid <= 0 || (g_off.scanned > 0 && !g_off.from_ini)) return 0;
    uint32_t f = 0;
    return rd(g_off.base + g_off.timeflags, &f, 4) ? f : 0;
}

int game_heard(int *on_foot) {
    uint64_t obj = 0, veh = 0, cur = 0;
    unsigned char on = 0;
    *on_foot = 0;
    if (g_pid <= 0 || !g_station || !rd(g_off.base + g_off.radio_obj, &obj, 8) || !obj) return -1;
    if (!rd(obj + g_off.o_veh, &veh, 8) || !rd(obj + g_off.o_cur, &cur, 8)) return -1;
    rd(obj + g_off.o_on, &on, 1);
    *on_foot = (veh == 0);
    /* Mixer tick activity confirms live playback even if radio_mgr.on shifted in 1.003+ */
    if (game_mixer_playing() && veh) return 1;
    return veh && cur == g_station && (on == 1 || cur == g_station);
}

int game_room(void) {
    uint64_t obj = 0, veh = 0, w[16], st = 0;
    int n = 0;
    if (g_pid <= 0 || !g_station || !rd(g_off.base + g_off.radio_obj, &obj, 8) || !obj) return -1;
    if (rd(obj + g_off.o_veh, &veh, 8) && veh != 0) return 0; /* in vehicle: room radios only matter on foot */
    if (g_off.scanned > 0) return game_mixer_playing() ? 1 : 0;
    if (!rd(obj + g_off.o_room, w, sizeof w)) return -1;
    for (int k = 0; k < 16; k += 2)
        if (w[k] && rd(w[k] + 0x78, &st, 8) && st == g_station) n++;
    return n;
}

void game_tick(pid_t pid, double now) {
    g_now = now;
    if (pid != g_pid) {
        g_pid = pid; g_state = 0; g_station = 0; g_block = 0; g_orig_genf = 0;
        g_sound_id = 0xFFFFu; g_stable_since = 0; g_stable_obj = 0; g_off_ready = 0;
        g_last_ticks = 0; g_ticks_at = 0; g_txt = 0; ts_reset();
    }
    if (g_pid <= 0 || g_state < 0) return;
    if (!g_off_ready) resolve_offsets();

    uint64_t obj = 0;
    uint32_t count = 0, wheel = 0;
    if (!rd(g_off.base + g_off.radio_obj, &obj, 8) || !obj ||
        !rd(obj + g_off.o_count, &count, 4) || !rd(obj + g_off.o_wheel, &wheel, 4)) {
        g_stable_since = 0;
        return;
    }
    if (!g_station) {
        if (count < g_off.min_stations || count > g_off.max_stations || wheel < 14 || wheel > 40 || obj != g_stable_obj) {
            g_stable_obj = obj;
            g_stable_since = now;
            return;
        }
        if (now - g_stable_since < 5.0) return;
        if (!g_state) { g_state = install_native_mixer() ? 1 : -1; if (g_state < 0) return; }
        g_station = unlock(obj);
    }
}
