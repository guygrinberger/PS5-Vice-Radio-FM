// The game side of Vice Radio FM (GTA VI — all regions: PPSA01547, PPSA29660, PPSA38500; v1.003+ with live AOB scan & offsets.ini):
//   1. Resolves game RVAs via <data>/offsets.ini and live x86_64 AOB signature scanning (game_sig.c).
//   2. Places the wave player hook (ri_cave.h) into unused code padding and points slot 0 of the wave player's
//      vtable at it: every other station runs untouched, while ours replaces the mixer buffers with 48 kHz PCM.
//   3. Unlocks the hidden station (hash 0xFD094486) on the radio wheel and updates its live text & cover art.
// Nothing here touches disk files of the game; every change lives only in the running process and vanishes on restart.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "../player/klock.h"
#include "ri_cave.h"
#include "txt_cave.h"
#include "icon_cave.h"
#include "game_hook.h"
#include "game_sig.h"
#include "label.h"

#define RI_MAGIC 0x44415249u
#define HIDDEN_HASH 0xFD094486u
#define ICON_DONOR 0x914C61B6u      /* a station that is not on the wheel; ours borrows its icon */
#define FX_REF 0x0020283Cu          /* the hidden station's effect, which sums left input to mono */
#define TXT_NAME "Thrillbilly Mud Club Radio"

static log_fn L;
static char g_data_dir[160];
static char g_title_id[16];
static char g_game_ver[32];
static struct game_offsets g_off;
static int g_off_ready;
static pid_t g_pid = -1;
static int g_state;                 /* 0 not tried, 1 installed, -1 refused for this game */
static uint64_t g_station;
static double g_stable_since;
static uint64_t g_stable_obj;

static int rd(uint64_t a, void *o, size_t n) { return kx_mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0; }
static int rd_any(uint64_t a, void *o, size_t n) {
    return kx_mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0 || kx_proc_copyout(g_pid, (intptr_t)a, o, n) == 0;
}
/* Debugger copy first; on firmware 14.42+ where mdbg refuses writes into the game, fall back to kernel proc copy. */
static int wr(uint64_t a, const void *i, size_t n) {
    return kx_mdbg_copyin(g_pid, i, (intptr_t)a, n) == 0 || kx_proc_copyin(g_pid, i, (intptr_t)a, n) == 0;
}
static int wr_prot(uint64_t a, const void *i, size_t n) {
    uint64_t start = a & ~0x3FFFULL, end = (a + n + 0x3FFFULL) & ~0x3FFFULL;
    int cur = kx_get_vmem_protection(g_pid, (intptr_t)start, end - start);
    if (cur < 0 || !(cur & PROT_WRITE)) {
        int rc = kx_mprotect(g_pid, (intptr_t)start, end - start, (cur > 0 ? cur : PROT_READ | PROT_EXEC) | PROT_WRITE);
        if (rc) { L("game: page %llx not writable (now %x, rc %d)", (unsigned long long)start, cur, rc); return 0; }
    }
    return wr(a, i, n);
}

void game_set_title(const char *title_id, const char *game_ver) {
    snprintf(g_title_id, sizeof g_title_id, "%s", title_id ? title_id : "");
    snprintf(g_game_ver, sizeof g_game_ver, "%s", game_ver ? game_ver : "");
}

const struct game_offsets *game_active_offsets(void) { return &g_off; }

/* Loads defaults + per-Title-ID / generic offsets.ini; if the baseline wave vtable does not match the running game build
   (e.g. PPSA01547 / PPSA29660 / PPSA38500 on 01.003.xxx+), triggers live AOB signature scanning once for this game PID. */
static void resolve_offsets(void) {
    game_sig_defaults(&g_off);
    char loaded[320] = "";
    int n_ini = g_data_dir[0] ? game_sig_load_ini_for(g_data_dir, g_title_id, g_game_ver, &g_off, loaded, sizeof loaded) : 0;
    if (n_ini) L("game: loaded %d custom offset(s) from %s (title %s ver %s)", n_ini, loaded,
                 g_title_id[0] ? g_title_id : "unknown", g_game_ver[0] ? g_game_ver : "unknown");

    uint64_t slot = 0, genf = g_off.base + g_off.ri_genf, cave = g_off.base + g_off.ri_cave;
    int vt_match = rd(g_off.base + g_off.ri_vt, &slot, 8) && (slot == genf || slot == cave);
    if (!vt_match && !n_ini) {
        L("game: baseline vtable mismatch on %s %s (read %llx vs %llx) — running live 1.003+ AOB signature scan",
          g_title_id[0] ? g_title_id : "GTA VI", g_game_ver[0] ? g_game_ver : "",
          (unsigned long long)slot, (unsigned long long)genf);
        game_sig_scan_process(rd_any, &g_off, L);
    }
    g_off_ready = 1;
}

/* Code, state block and vtable slot. Returns 1 when the hook is in (or was already). */
static int install(void) {
    static unsigned char cur[RI_CAVE_LEN];
    uint64_t base = g_off.base;
    uint64_t slot = 0, cave = base + g_off.ri_cave, genf = base + g_off.ri_genf;
    if (!rd(base + g_off.ri_vt, &slot, 8) || (slot != genf && slot != cave)) {
        L("game: wave player slot at 0x%llx reads 0x%llx, expected 0x%llx: update offsets.ini for this GTA VI build, radio hook off",
          (unsigned long long)g_off.ri_vt, (unsigned long long)slot, (unsigned long long)genf);
        return 0;
    }
    uint32_t have = 0;
    rd(base + g_off.ri_st + 0x2C, &have, 4);
    if (have != RI_MAGIC) {
        static unsigned char tail[0xC40];
        uint64_t tail_rva = g_off.ri_st >= 0xA40 ? g_off.ri_st - 0xA40 : 0xE7C63C0ULL;
        if (!rd(base + tail_rva, tail, sizeof tail)) { L("game: the data tail is unreadable, radio off"); return 0; }
        for (unsigned i = 0; i < sizeof tail; i++) {
            if (i >= 0x140 && i < 0x240) continue;    /* menu block: menu checks it independently */
            if (!tail[i]) continue;
            L("game: the data the radio needs is in use at %llx, by another mod or version: radio off",
              (unsigned long long)(tail_rva + i));
            return 0;
        }
    }
    if (!rd(cave, cur, RI_CAVE_LEN)) { L("game: code padding unreadable"); return 0; }
    if (memcmp(cur, RI_CAVE, RI_CAVE_LEN)) {
        for (int i = 0; i < RI_CAVE_LEN; i++)
            if (cur[i]) { L("game: code padding at %llx is in use by something else, radio off", (unsigned long long)g_off.ri_cave); return 0; }
        if (!wr_prot(cave, RI_CAVE, RI_CAVE_LEN) || !rd(cave, cur, RI_CAVE_LEN) || memcmp(cur, RI_CAVE, RI_CAVE_LEN)) {
            L("game: code write failed");
            return 0;
        }
    }
    uint32_t handle = 0, ver = 0;
    intptr_t m = 0;
    static const char *const libs[] = { "libSceLibcInternal.sprx", "libc.prx", "libSceLibcInternal.prx" };
    for (int i = 0; i < 3 && !m; i++)
        if (!kx_dynlib_handle(g_pid, libs[i], &handle) && handle) m = kx_dynlib_dlsym(g_pid, handle, "malloc");
    if (!m) { L("game: malloc not found"); return 0; }
    uint64_t mallocfn = (uint64_t)m;
    rd(base + g_off.ri_st + 0x2C, &ver, 4);
    if (ver != RI_MAGIC) {
        static const unsigned char zero[0x80];
        uint32_t none = 0xFFFF;
        float gain = 1.0f / 32768.0f;
        if (!wr(base + g_off.ri_st, zero, sizeof zero) || !wr(base + g_off.ri_st + 0x18, &none, 4) ||
            !wr(base + g_off.ri_st + 0x20, &gain, 4)) { L("game: state write failed"); return 0; }
    }
    uint32_t magic = RI_MAGIC;
    if (!wr(base + g_off.ri_st, &mallocfn, 8) || !wr(base + g_off.ri_st + 0x2C, &magic, 4)) { L("game: state write failed"); return 0; }
    if (slot != cave && (!wr_prot(base + g_off.ri_vt, &cave, 8) || !rd(base + g_off.ri_vt, &slot, 8) || slot != cave)) { L("game: vtable write failed"); return 0; }
    L("game: radio hook in (code %llx, malloc %llx, ini=%d, scanned=%d)", (unsigned long long)cave, (unsigned long long)mallocfn, g_off.from_ini, g_off.scanned);
    return 1;
}

/* Puts the hidden station on the wheel. Returns the station, 0 when it is not there (yet). */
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
    if (!st) { L("game: hidden station not in the list"); return 0; }
    uint32_t fl = 0, ord = 0, fx = 0, nofx = 0xFFFFFFFFu;
    unsigned char one = 1;
    rd(as + 1, &fl, 4);
    rd(as + 0xC, &ord, 4);
    uint32_t nfl = fl & ~0x30u, nord = maxo + 1000;
    if (nfl != fl) wr(as + 1, &nfl, 4);
    if (ord <= maxo) wr(as + 0xC, &nord, 4);
    wr(obj + g_off.o_changed, &one, 1);
    if (rd(as + 0x2C, &fx, 4) && fx == FX_REF) wr(as + 0x2C, &nofx, 4);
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
    L("game: hidden station %llx on the wheel (flags %x -> %x, order %u -> %u, icon %s)", (unsigned long long)st, fl, nfl, ord,
      ord <= maxo ? nord : ord, mine >= 0 && donor ? "borrowed" : "none");
    return st;
}

void game_init(log_fn log, const char *data_dir) {
    L = log;
    snprintf(g_data_dir, sizeof g_data_dir, "%s", data_dir ? data_dir : "");
    game_sig_defaults(&g_off);
}

static int text_ok(uint64_t o, uint64_t *str) {
    uint64_t cls = 0;
    char cur[sizeof TXT_NAME] = "";
    if (!rd(o, &cls, 8) || cls != g_off.txt_class || !rd(o + 8, str, 8) || !*str) return 0;
    if (*str == g_off.base + g_off.txt_a || *str == g_off.base + g_off.txt_b) return 1;
    return rd(*str, cur, sizeof TXT_NAME - 1) && !memcmp(cur, TXT_NAME, sizeof TXT_NAME - 1);
}

static uint64_t g_txt;
static int g_cap;
static void capture_step(void) {
    unsigned char site[8], cur[42], cave_code[42], jmp_code[5];
    uint64_t obj = 0, str = 0, base = g_off.base;
    if (g_cap < 0 || g_cap == 2) return;
    if (!game_sig_build_txt_cave(g_off.txt_site, g_off.txt_cave, g_off.txt_slot, HIDDEN_HASH, TXT_SITE_ORIG, cave_code, jmp_code)) {
        g_cap = -1; return;
    }
    if (!rd(base + g_off.txt_site, site, 8) || !rd(base + g_off.txt_slot, &obj, 8)) return;
    int ours = !memcmp(site, jmp_code, 5), orig = !memcmp(site, TXT_SITE_ORIG, 8);
    if (obj) {
        if (ours && !wr_prot(base + g_off.txt_site, TXT_SITE_ORIG, 5)) L("game: text lookup could not be put back");
        g_cap = 2;
        if (text_ok(obj, &str)) { g_txt = obj; L("game: text object at %llx", (unsigned long long)obj); return; }
        uint64_t q[2] = { 0, 0 };
        char t[41] = "";
        rd(obj, q, 16);
        if (q[1]) rd(q[1], t, 40);
        for (char *c = t; *c; c++) if ((unsigned char)*c < 0x20 || (unsigned char)*c > 0x7E) *c = '.';
        L("game: the lookup gave %llx: class %llx, string %llx \"%s\": unexpected, no text in the wheel",
          (unsigned long long)obj, (unsigned long long)q[0], (unsigned long long)q[1], t);
        return;
    }
    if (ours) { if (g_cap != 1) { g_cap = 1; L("game: waiting for the radio wheel to show the station"); } return; }
    if (site[0] == 0xE9) return;
    if (!orig) { g_cap = -1; L("game: text lookup prologue differs, no text in the wheel"); return; }
    if (!rd(base + g_off.txt_cave, cur, sizeof cur)) return;
    if (memcmp(cur, cave_code, sizeof cave_code)) {
        for (size_t i = 0; i < sizeof cur; i++)
            if (cur[i]) { g_cap = -1; L("game: code padding at %llx is in use, no text in the wheel", (unsigned long long)g_off.txt_cave); return; }
        if (!wr_prot(base + g_off.txt_cave, cave_code, sizeof cave_code) || !rd(base + g_off.txt_cave, cur, sizeof cur) ||
            memcmp(cur, cave_code, sizeof cave_code)) {
            g_cap = -1; L("game: code write for text lookup failed"); return;
        }
    }
    if (!wr_prot(base + g_off.txt_site, jmp_code, 5)) { g_cap = -1; L("game: jump write at text lookup failed"); return; }
    g_cap = 1;
    L("game: text lookup hooked, waiting for the radio wheel to show the station");
}

static int g_blank;
static void blank_step(void) {
    unsigned char site[7], cur[24], cave_code[24], jmp_code[5];
    uint64_t st = 0, base = g_off.base;
    if (rd(base + g_off.trk_slot, &st, 8) && st != g_station) wr(base + g_off.trk_slot, &g_station, 8);
    if (g_blank) return;
    g_blank = -1;
    if (!game_sig_build_trk_cave(g_off.trk_site, g_off.trk_cave, g_off.trk_slot, TRK_SITE_ORIG, cave_code, jmp_code)) return;
    if (!rd(base + g_off.trk_site, site, 7) || !rd(base + g_off.trk_cave, cur, sizeof cur)) return;
    if (!memcmp(site, jmp_code, 5)) { g_blank = 1; return; }
    if (memcmp(site, TRK_SITE_ORIG, 7)) { L("game: track lookup prologue differs, foreign track line stays"); return; }
    if (memcmp(cur, cave_code, sizeof cave_code)) {
        for (size_t i = 0; i < sizeof cur; i++)
            if (cur[i]) { L("game: code padding at %llx is in use, foreign track line stays", (unsigned long long)g_off.trk_cave); return; }
        if (!wr_prot(base + g_off.trk_cave, cave_code, sizeof cave_code) || !rd(base + g_off.trk_cave, cur, sizeof cur) ||
            memcmp(cur, cave_code, sizeof cave_code)) {
            L("game: code write for track lookup failed");
            return;
        }
    }
    if (!wr_prot(base + g_off.trk_site, jmp_code, 5)) { L("game: jump write at track lookup failed"); return; }
    g_blank = 1;
    L("game: the hidden station's own track line is off");
}

void game_label(const char *label, int sources, int volume, int lang) {
    static char last[WHEEL_CAP];
    static pid_t for_pid;
    char t[WHEEL_CAP], now[WHEEL_CAP];
    uint64_t str = 0, a = g_off.base + g_off.txt_a, b = g_off.base + g_off.txt_b;
    if (g_pid <= 0 || !g_station) return;
    if (for_pid != g_pid) { for_pid = g_pid; last[0] = 0; g_txt = g_off.txt_obj; g_cap = 0; g_blank = 0; }
    blank_step();
    if (!text_ok(g_txt, &str)) { capture_step(); return; }
    int mine = str == a || str == b;
    wheel_text(t, label, sources, volume, lang);
    size_t l = strlen(last) + 1;
    if (mine && last[0] && (!rd(str, now, l) || memcmp(now, last, l))) last[0] = 0;
    if (!strcmp(t, last)) return;
    uint64_t buf = str == a ? b : a;
    if (!wr(buf, t, strlen(t) + 1) || !wr(g_txt + 8, &buf, 8)) { L("game: wheel text write failed"); return; }
    if (mine) wr(str, t, strlen(t) + 1);
    memcpy(last, t, sizeof last);
    L("game: wheel text \"%s\"", t);
}

uint64_t game_station(void) { return g_station; }
uint32_t game_flags(void) { uint32_t f = 0; return g_pid > 0 && rd(g_off.base + g_off.timeflags, &f, 4) ? f : 0; }

int game_heard(int *on_foot) {
    uint64_t obj = 0, veh = 0, cur = 0;
    unsigned char on = 0;
    *on_foot = 0;
    if (g_pid <= 0 || !g_station || !rd(g_off.base + g_off.radio_obj, &obj, 8) || !obj) return -1;
    if (!rd(obj + g_off.o_veh, &veh, 8) || !rd(obj + g_off.o_cur, &cur, 8) || !rd(obj + g_off.o_on, &on, 1)) return -1;
    *on_foot = veh == 0;
    return veh && cur == g_station && on == 1;
}

int game_room(void) {
    uint64_t obj = 0, w[16], st = 0;
    int n = 0;
    if (g_pid <= 0 || !g_station || !rd(g_off.base + g_off.radio_obj, &obj, 8) || !obj || !rd(obj + g_off.o_room, w, sizeof w)) return -1;
    for (int k = 0; k < 16; k += 2)
        if (w[k] && rd(w[k] + 0x78, &st, 8) && st == g_station) n++;
    return n;
}

void game_tick(pid_t pid, double now) {
    if (pid != g_pid) {
        g_pid = pid; g_state = 0; g_station = 0; g_stable_since = 0; g_stable_obj = 0; g_off_ready = 0;
    }
    if (g_pid <= 0 || g_state < 0) return;
    if (!g_off_ready) resolve_offsets();

    uint64_t obj = 0;
    uint32_t count = 0, wheel = 0;
    if (!rd(g_off.base + g_off.radio_obj, &obj, 8) || !obj || !rd(obj + g_off.o_count, &count, 4) || !rd(obj + g_off.o_wheel, &wheel, 4)) {
        g_stable_since = 0;
        return;
    }
    if (!g_station) {
        if (count < g_off.min_stations || count > g_off.max_stations || wheel < 16 || wheel > 32 || obj != g_stable_obj) {
            g_stable_obj = obj;
            g_stable_since = now;
            return;
        }
        if (now - g_stable_since < 10.0) return;
        if (!g_state) { g_state = install() ? 1 : -1; if (g_state < 0) return; }
        g_station = unlock(obj);
        if (!g_station) { g_stable_since = now; return; }
    }
    uint16_t id = 0xFFFF;
    uint32_t target = 0;
    if (rd(g_station + 8, &id, 2) && rd(g_off.base + g_off.ri_st + 0x18, &target, 4) && target != id) {
        target = id;
        wr(g_off.base + g_off.ri_st + 0x18, &target, 4);
        L("game: target sound id %u", id);
    }
}
