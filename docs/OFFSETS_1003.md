# GTA VI `1.003+` Offset Resolution & `offsets.ini` Guide (All Regions)

GTA VI game patches (`01.003.000`, `01.003.001`, and newer) and regional releases (**`PPSA01547`** US/EU/Global, **`PPSA29660`** JP, **`PPSA38500`** AU/NZ) can shift code and data RVAs relative to `0x400000`. **PS5 Vice Radio FM** does **not** lock to a single Title ID — it attaches to the running `eboot.bin` process and adapts safely without crashing or corrupting memory.

---

## How Automatic Resolution Works

When Vice Radio FM attaches to GTA VI (`eboot.bin`), `player.c` reads the console's running Title ID & game version via `sceKernelGetAppInfo()`, and `game_hook.c` + `game_sig.c` execute three steps:

1. **Check Per-Title-ID / Per-Version INI Profiles** under `/data/gta6-vice-radio-fm/` in order:
   - `offsets_<TITLEID>_<VER>.ini` (e.g. `offsets_PPSA01547_01.003.001.ini`)
   - `offsets_<TITLEID>.ini` (e.g. `offsets_PPSA01547.ini`)
   - `offsets.ini` (generic fallback)
2. **Validate Baseline Vtable & Live AOB Scan**:
   - The player reads the expected audio wave-player vtable pointer and text-object vtable pointer.
   - If the live game binary differs from baseline (such as on GTA VI `01.003.xxx`), Vice Radio FM automatically runs a live **x86_64 AOB signature scan** across the executable image in 256 KiB chunks via `kx_mdbg_copyout`, resolving:
     - `radio_obj` (global radio manager pointer)
     - `o_list`, `o_count`, `o_wheel`, `o_changed`, `o_veh`, `o_cur` (radio manager struct offsets)
     - `st_asset` (station asset descriptor offset)
     - `trk_site` (`station_current_track`)
     - `txt_class` (station text object vtable)
   - Dynamic cave assemblers (`game_sig_build_txt_cave` and `game_sig_build_trk_cave`) assemble relocated x86_64 hook stubs on the fly for the resolved RVAs.
3. **Strict Pre-Patch Safety Verification**:
   - Before writing a single byte to game memory, the hook checks that the audio vtable slot points to the expected `GenerateFrame` function, that prologue bytes match, and that target code cave bytes are zeroed padding (`0x00`).
   - If a future GTA VI update changes function prologues or audio hook RVAs beyond automatic scan, Vice Radio FM logs the exact mismatch to `player.log` and stands down cleanly rather than crashing the game.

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
