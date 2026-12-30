# GTA VI `1.003+` Offset Resolution & `offsets.ini` Guide (All Regions)

GTA VI game patches (`01.003.000`, `01.003.001`, and newer), regional releases (**`PPSA01547`** US/EU/Global, **`PPSA29660`** JP, **`PPSA38500`** AU/NZ), and **PS5 firmware `14.42` ASLR** shift both the `eboot.bin` load base and code/data RVAs. **PS5 Vice Radio FM v1.1.0+** does **not** lock to `0x400000` or a single Title ID — it resolves the live ASLR `eboot.bin` base and adapts safely without crashing or colliding with **ViceFX** / **`ps5-mvfg`**.

---

## How Automatic Resolution Works (`v1.1.0+`)

When Vice Radio FM attaches to GTA VI (`eboot.bin`), `player.c` reads the console's running Title ID & game version via `sceKernelGetAppInfo()`, and `game_hook.c` + `game_sig.c` execute four steps:

1. **Resolve Live ASLR `eboot.bin` Base**:
   - Calls `kernel_dynlib_handle(pid, "eboot.bin", &h)` → `kernel_dynlib_mapbase_addr(pid, h)` (with `handle=0` fallback) so firmware `14.10` / `14.42+` randomized load bases (e.g. `0x0f108000`, `0x53510000`) are discovered automatically on every game launch.
2. **Check Optional Per-Title-ID / Per-Version INI Profiles** under `/data/gta6-vice-radio-fm/` in order:
   - `offsets_<TITLEID>_<VER>.ini` (e.g. `offsets_PPSA01547_01.003.001.ini`)
   - `offsets_<TITLEID>.ini` (e.g. `offsets_PPSA01547.ini`)
   - `offsets.ini` (generic fallback)
3. **Live 24-Symbol x86_64 AOB Scan** (bypasses `.text` XOM via kernel DMAP page-table read):
   - Scans GTA VI's executable image from the resolved ASLR base in 256 KiB chunks, resolving:
     - `radio_mgr`, `o_list`, `o_count`, `o_wheel`, `o_changed`, `o_veh`, `o_cur`, `st_asset`
     - `wave_player_vtable` (`ri_vt`), `wp_sound_id`, `mixer`, `mixer_pool`, `audio_engine`, `engine_tick`
     - `ts_count`, `ts_bitmap`, `ts_pool`, `ts_stride`, `txt_class` (`text_store` Swiss table)
     - `pad0`, `pad_held`, `ro_callbacks`, `rw_cb_vt` (native DualSense controls & Radio Wheel callbacks)
     - `trk_site` (`station_current_track`)
4. **Zero-Collision Remote-`mmap` Mixer & Data-Only Wheel Text**:
   - Maps a private 256 KiB RWX block outside GTA VI's image (`0x71000000+`) using a tiny remote `mmap` bootstrap, places the freestanding 48 kHz stereo mixer + 16,384-frame PCM ring buffer (64 KiB) there, and hooks only the single `wave_player` vtable `GenerateFrame` slot.
   - Station and song text on the Radio Wheel is updated purely in GTA VI's `text_store` data table — **zero `.text` code caves** and clean coexistence with **ViceFX** / **`ps5-mvfg`**.

> **Note on `L1 + R1 + Right` Overlay with ViceFX / `ps5-fgng`:**
> The `L1 + R1 + Right` in-game overlay requires a `ps5-mvfg` build containing the `fmradio.inc` shared bridge (`magic 0x4742444d46365347`). ViceFX and stock `ps5-fgng` do not include `fmradio.inc`, so the overlay thread stands down cleanly (`menu stays closed`). Everything else — car radio audio, Radio Wheel station/track text, PS5 song toast notifications with album art, native DualSense controls (`R3 + D-Pad` & Radio Wheel `L2`/`R2`/`R3`/`□`/`○`), and the full phone Web UI (`http://<PS5-IP>:9180`) — works natively on `01.003.001` alongside ViceFX.

---

## Creating a Custom Offset Profile (`offsets_<TITLEID>.ini` or `offsets.ini`)

If a regional build (such as a retail `PPSA01547` disc/PSN copy with `.text` XOM on FW 14.42+) or a newly released `1.003.x` / `1.004.x` patch moves RVAs that cannot be auto-scanned (such as `ri_vt`, `ri_genf`, `ri_st`, `ri_cave`, or `mvfg_bridge`), drop a profile into `/data/gta6-vice-radio-fm/` via FTP (for example `/data/gta6-vice-radio-fm/offsets_PPSA01547_01.003.001.ini` or `/data/gta6-vice-radio-fm/offsets.ini`) and restart the payload.

All addresses are RVAs (relative to `base`, default `0x400000`) written in hexadecimal (`0x...`), except `txt_class` which is an absolute address (`base + RVA`). Lines starting with `#` or `;` are comments.

```ini
# Example /data/gta6-vice-radio-fm/offsets.ini for GTA VI 01.003.xxx
# Only specify keys that changed — omitted keys fall back to live AOB scan / defaults.

base        = 0x400000
radio_obj   = 0xDCEC6C0
o_list      = 0x40
o_count     = 0x860
o_wheel     = 0x964
o_changed   = 0x96C
o_veh       = 0xE68
o_cur       = 0xF68
o_on        = 0x1008
o_room      = 0x52C0
st_asset    = 0x368

# Audio wave-player ring hook (GenerateFrame vtable + cave + state block)
ri_vt       = 0xA641478
ri_genf     = 0x62E9AA0
ri_st       = 0xE7C6400
ri_cave     = 0x8F6BA00

# Radio wheel station text & track blanking hooks
txt_class   = 0xA76A0C8
txt_a       = 0xE7C6C00
txt_b       = 0xE7C6D80
txt_site    = 0x1F6B340
txt_cave    = 0x8F6BC00
txt_slot    = 0xE7C6F00
trk_site    = 0x1B482B0
trk_cave    = 0x8F6BC40
trk_slot    = 0xE7C6F08

# Timeflags & ps5-mvfg overlay bridge
timeflags   = 0xADB71AC
mvfg_bridge = 0xE7C5800
```

Check `player.log` (via the Web UI **Logs** tab) after launching GTA VI to see lines like:
```text
hook: loaded N override(s) from /data/gta6-vice-radio-fm/offsets.ini
sig: resolved K symbols via live AOB scan (radio_obj=0x..., o_wheel=0x..., ...)
```
