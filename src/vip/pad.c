// Native controller shortcuts inside GTA VI (all regions & versions: 01.002.xxx / 01.003.xxx+ via live AOB signatures).
// Read-only: never hooks or blocks game input, works alongside ViceFX / FGNG with zero conflict.
//   Radio wheel open on our station:  R2 = next track, L2 = previous track, R3 = next source, square / circle = vol - / +
//   Anywhere while our radio plays:   R3 (or L3) + D-pad right / left = next / prev track, + D-pad down = pause / resume
#include <stdint.h>
#include <string.h>
#include "../player/klock.h"
#include "game_hook.h"
#include "game_sig.h"

#define STICK 0x600u                /* L3 (0x200) or R3 (0x400) */

static pid_t g_pid = -1;
static uint32_t g_last;

static int rd(uint64_t a, void *o, size_t n) {
    return g_pid > 0 && (kx_mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0 ||
                         kx_proc_copyout(g_pid, (intptr_t)a, o, n) == 0);
}

/* Radio wheel script registers a callback entry (vt == rw_cb_vt, kind == 1) on radio_obj while the wheel is open. */
static int radio_wheel_open(uint64_t ro, const struct game_offsets *o) {
    struct { uint32_t cap, count; uint64_t arr; } l = { 0 };
    struct { uint64_t vt; int32_t kind; uint32_t thread, fn, id; } e;
    uint64_t ent[16];
    uint32_t cb_off = o->ro_callbacks ? o->ro_callbacks : 0xD88u;
    if (!rd(ro + cb_off, &l, sizeof l) || !l.count || l.count > 16 || l.count > l.cap || !l.arr) return 0;
    if (!rd(l.arr, ent, (size_t)l.count * 8u)) return 0;
    uint64_t want_vt = o->rw_cb_vt ? (o->base + o->rw_cb_vt) : 0;
    for (uint32_t i = 0; i < l.count; i++) {
        if (!ent[i] || !rd(ent[i], &e, sizeof e)) continue;
        if ((!want_vt || e.vt == want_vt) && e.kind == 1 && e.id) return 1;
    }
    return 0;
}

static int wheel_on_ours(uint64_t station, const struct game_offsets *o) {
    uint64_t ro = 0, cur = 0;
    if (!station || !o->base || !o->radio_obj) return 0;
    if (!rd(o->base + o->radio_obj, &ro, 8) || !ro || !radio_wheel_open(ro, o)) return 0;
    return rd(ro + o->o_cur, &cur, 8) && cur == station;
}

int pad_poll(pid_t pid, uint64_t station, int heard, long long now_ms) {
    static long long wheel_seen, lock_until, up_since;
    static uint32_t trig;
    static int trig_n, trig_done, trig_in;
    uint32_t h = 0;
    int ev = PAD_NONE;
    if (pid != g_pid) { g_pid = pid; g_last = 0; }
    const struct game_offsets *o = game_active_offsets();
    if (!heard || !o || !o->base || !o->pad0_rva) { g_last = 0; return ev; }
    if (!rd(o->base + o->pad0_rva + (o->pad_held ? o->pad_held : 0x30u), &h, 4)) { g_last = 0; return ev; }

    int open = wheel_on_ours(station, o);
    if (open) wheel_seen = now_ms;
    int in_wheel = wheel_seen && now_ms - wheel_seen <= 300;
    if (in_wheel) {
        if ((h & 0x400) && !(g_last & 0x400)) ev = PAD_FOLDER;   /* R3 */
        if ((h & 0x80) && !(g_last & 0x80))   ev = PAD_VOL_DOWN; /* square */
        if ((h & 0x20) && !(g_last & 0x20))   ev = PAD_VOL_UP;   /* circle */
    } else {
        int st = (h & STICK) != 0, was = (g_last & STICK) != 0;
        if (st && (h & 0x2000) && !(was && (g_last & 0x2000))) ev = PAD_NEXT;
        if (st && (h & 0x8000) && !(was && (g_last & 0x8000))) ev = PAD_PREV;
        if (st && (h & 0x4000) && !(was && (g_last & 0x4000))) ev = PAD_PAUSE;
    }

    uint32_t t = h & 3, which = 0;
    int fire = 0;
    if (t == 1 || t == 2) {
        if (t == trig) trig_n++; else { trig = t; trig_n = 1; trig_in = in_wheel; }
        up_since = 0;
        if (trig_n == 2 && !trig_done) { fire = 1; which = t; }
    } else {
        if (!t && trig && trig_n == 1 && !trig_done) { fire = 1; which = trig; }
        if (!t) { if (!up_since) up_since = now_ms; if (now_ms - up_since >= 150) trig_done = 0; } else up_since = 0;
        trig = 0;
        trig_n = 0;
    }
    if (fire && now_ms >= lock_until && trig_in) {
        ev = (which == 2) ? PAD_NEXT : PAD_PREV;
        lock_until = now_ms + 400;
        trig_done = 1;
    }
    g_last = h;
    return ev;
}
