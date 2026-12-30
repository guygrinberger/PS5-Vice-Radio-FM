# PS5 Vice Radio FM — Custom Radio for GTA VI

[![Latest Release](https://img.shields.io/github/v/release/guygrinberger/PS5-Vice-Radio-FM?style=for-the-badge&color=ff3b9a)](https://github.com/guygrinberger/PS5-Vice-Radio-FM/releases/latest)
[![Host Tests](https://img.shields.io/github/actions/workflow/status/guygrinberger/PS5-Vice-Radio-FM/ci.yml?label=tests&style=for-the-badge)](https://github.com/guygrinberger/PS5-Vice-Radio-FM/actions/workflows/ci.yml)
[![Live Web UI Demo](https://img.shields.io/badge/Live%20Web%20UI-Demo-2de2e6?style=for-the-badge)](https://guygrinberger.github.io/PS5-Vice-Radio-FM/)
[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0--or--later-ffd166?style=for-the-badge)](LICENSE)

A **custom radio station for Grand Theft Auto VI on PlayStation 5**, streaming **Spotify**, **YouTube Music**, **World Web Radio (200+ countries)**, SoundCloud, Jellyfin, DLNA, SMB, USB, and local MP3s straight into GTA VI's in-game car radio wheel — controlled from an in-game **`ps5-mvfg`** overlay menu and a full mobile/desktop web dashboard hosted directly on your PS5 (`http://<PS5-IP>:9180`).

> Inspired by and built upon [PS5-Free-Radio-FM](https://github.com/corgan2222/PS5-Free-Radio-FM) (GPL-3.0-or-later), expanded for **PS5 firmware 14.42+** and **GTA VI 1.003+** with native Spotify, YouTube Music, Worldwide Country Radio Browser, AAC/AAC+/M4A decoders, and a real-time 48 kHz Equalizer DSP.

---

## Requirements

| Requirement | Minimum / Notes |
| --- | --- |
| **PlayStation 5** | Jailbroken PS5 with an ELF loader listening on port `9021`, **minimum firmware `14.42`** (built against `ps5-payload-dev/sdk` with 14.42 kernel support & live ASLR base detection) |
| **Game** | **Grand Theft Auto VI** (**all regional Title IDs**: `PPSA01547` US/EU/Global, `PPSA29660` JP, `PPSA38500` AU/NZ), **minimum game version `1.003`** (`01.003.000+` via live 24-symbol AOB scan + zero-collision remote-`mmap` native mixer) |
| **Overlay & Menu** | Optional **[`ps5-mvfg`](https://github.com/Swordpdf/ps5-mvfg)** with the `fmradio.inc` shared bridge for the in-game `L1 + R1 + Right` overlay. **ViceFX / standard `ps5-fgng` coexistence:** Vice Radio FM v1.1.0 runs cleanly alongside ViceFX with zero memory conflicts — car radio audio, live Radio Wheel station/song text, PS5 toast notifications with album art, native DualSense controls (`R3 + D-Pad` & Radio Wheel `L2`/`R2`/`R3`/`□`/`○`), and the full phone Web UI (`http://<PS5-IP>:9180`) all work without `fmradio.inc`. |
| **Network** | Active internet connection with **[nanoDNS](https://github.com/drakmor/nanoDNS)** (PSN blocked while Spotify, YouTube Music, and World Radio work seamlessly via built-in Cloudflare DNS-over-HTTPS `1.1.1.1`) |

---

## In-Game Overlay & Menu Preview (`ps5-mvfg`)

Open the neon Vice City overlay at any time in GTA VI with **L1 + R1 + D-Pad Right** — browse Spotify, YouTube Music, World Radio stations, your Favorites, adjust the live Equalizer, or press **Touchpad** to scan the QR code to your phone.

<table>
  <tr>
    <td align="center"><img src="docs/img/spotify.png" width="230" alt="Spotify Tab"/><br/><sub><b>Spotify Tab</b> · Saved Playlists & Vibes</sub></td>
    <td align="center"><img src="docs/img/ytmusic.png" width="230" alt="YouTube Music Tab"/><br/><sub><b>YouTube Music Tab</b> · Moods & Liked Music</sub></td>
    <td align="center"><img src="docs/img/world-radio.png" width="230" alt="World Radio Country Browser"/><br/><sub><b>World Radio</b> · Browse Stations by Country</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/img/settings.png" width="230" alt="Settings & Live Equalizer"/><br/><sub><b>Settings &amp; DSP Equalizer</b> · 6 Live Presets</sub></td>
    <td align="center"><img src="docs/img/phone.png" width="230" alt="Touchpad QR Code"/><br/><sub><b>Touchpad QR Code</b> · Open Web UI on Phone</sub></td>
    <td align="center">
      <img src="docs/img/card-large-spotify.png" width="230" alt="Now Playing Large Card (Spotify)"/><br/>
      <img src="docs/img/card-large-ytmusic.png" width="230" alt="Now Playing Large Card (YT Music)"/><br/>
      <img src="docs/img/card-small-spotify.png" width="230" alt="Now Playing Small Card"/><br/>
      <sub><b>Now-Playing Overlay Cards</b> · Large &amp; Small</sub>
    </td>
  </tr>
</table>

---

## What's Inside

### 1. Spotify Integration (Web UI + In-Game Tab)
- **OAuth 2.0 PKCE Sign-In** directly in the PS5 Web UI (no client secret needed).
- **Your Library**: Saved Playlists, Liked Songs, Top Tracks (Short / Medium / Long Term), Recently Played.
- **36 Music Types, Moods & Eras**:
  - *12 Driving Moods & Eras*: Night Drive (Vice City), High Energy / Chase, Chill & Cruise, Sunset Beach, Rainy Neon Night, Highway Road Trip, Party & Club, Workout & Beast Mode, Deep Focus, 80s Vice Classics, 90s Golden Era, 2000s Club & R&B.
  - *24 Music Genres*: Hip-Hop & Rap, Pop, Rock, Classic Rock, Electronic / EDM, House, Techno, Drum & Bass, Lo-Fi & Chillhop, Jazz, Classical, R&B & Soul, Metal, Indie & Alternative, Latin & Reggaeton, Afrobeats, Synthwave / Retrowave, Funk & Disco, Punk, K-Pop, Country, Blues, Reggae & Dub, Soundtrack & Gaming.
- **Smart Vibe Tuner**: Dial in **Energy** (Chill → Intense), **Tempo / BPM** (Slow → High Speed), **Decade** (Any / 70s / 80s / 90s / 2000s / 2010s / 2020s), and **Explicit Filter** to build custom GTA VI driving stations on the fly.
- **Public URL Import & Search**: Paste any `open.spotify.com/playlist/...`, album, or track URL even without logging in.
- **Two Playback Modes**:
  - **Standalone PS5 Mode (default)**: Zero PC required — resolves each Spotify track to a full-length AAC stream via the built-in YouTube Music engine while preserving Spotify metadata & HD artwork.
  - **Optional LAN Spotify Bridge**: Point to a local `librespot` HTTP PCM/MP3 bridge on your network for direct Spotify Premium audio.

### 2. YouTube Music Integration (Web UI + In-Game Tab)
- **Account-Free Mode**: Instant search, 28 Moods/Genres/Eras/Podcasts, 16 Country Charts, and Public Playlists work immediately with zero login.
- **Optional Google TV Device Code Sign-In**: Link your account with an 8-character code on `google.com/device` (no cookies or passwords pasted) to access **private Saved Playlists** and **Liked Music (`LM`)**.
- **Native Progressive M4A/MP4 AAC & HLS AAC Decoder**: Built-in MP4 box parser (`esds`/`stsz`/`stco`/`stsc`/`stts`) with HTTP Range streaming, exact 10-second seeking (`L2`/`R2`), and FAAD2 decoding.
- **Endless Auto-Mix Radio**: Automatically queues related YouTube Music tracks when a playlist finishes so the music never stops.
- **Quality Selector**: Saver (48k AAC), Standard (128k AAC), or High (Best AAC).

### 3. Worldwide Web Radio — Country-First Explorer
- **Browse 200+ Countries**: Filter by continent (**All, Europe, North America, Latin America, Middle East, Asia, Africa, Oceania**) or search any country by name/ISO code (United States, Israel, United Kingdom, Germany, France, Japan, Brazil, Spain, Italy, and 190+ more).
- **Inside Every Country**: Browse stations sorted by **Most Popular**, **Top Voted**, **Highest Bitrate**, or **Recently Verified**, filter by **20 genre tags** (`pop`, `rock`, `electronic`, `hip hop`, `news`, `jazz`, `chillout`, `80s`, `90s`, `techno`, `house`, etc.), codec (**All / MP3 / AAC & AAC+**), or keyword search.
- **Native MP3 + Live ADTS AAC / AAC+ Decoder**: Unlike MP3-only radio mods, Vice Radio FM natively decodes both MP3 and Icecast/Shoutcast `audio/aac` / `audio/aacp` streams!
- **In-Browser Instant Preview**: Audition any station on your phone/PC speaker before sending it to the PS5 or saving it permanently to your GTA VI radio wheel.
- **Globe Hopper**: One click teleports your car radio to a live top-rated station from a random country on Earth.
- **In-Game 48-Country Quick Selector**: Cycle through 48 countries right inside GTA VI's `Browse` tab without even touching your phone.
- **GTA Classics Pack**: One-click import of classic GTA stations from `gtaradio.net` (Vice City, San Andreas, GTA IV, GTA V).

### 4. Audio DSP & Quality-of-Life Upgrades
- **Real-Time 48 kHz Biquad Equalizer (6 Presets)**: `Flat`, `Bass Boost`, `Vice Night` (warm sub-bass + crisp neon highs), `Vocal / Podcast`, `Treble Crisp`, and `Vintage Car` (bandpass retro AM/FM car speaker feel) — switchable live from both the Web UI and the in-game Settings panel!
- **Soft Saturation Limiter**: Prevents harsh digital clipping when Bass Boost or Vice Night is active.
- **Configurable Crossfade / Fade-In**: Smooth `0s / 2s / 4s / 6s` track fade-in envelope.
- **Instant Vice Vibe Decks**: One-click mood presets (*Vice Night Drive*, *High-Speed Chase*, *Beach Sunset*, *Global Globe Hopper*, *80s Neon FM*) right at the top of the Web UI.
- **Up Next Queue (32 tracks) & Play History (50 tracks)** with one-click replay.
- **Sleep Timer**: Auto-pause after `15 / 30 / 60` minutes.
- **Live Codec Telemetry Badge**: Shows exact active stream format (`MP3 192k`, `M4A AAC 128k`, `ADTS AAC+`, `HLS AAC`, `Spotify → AAC`).
- **All Original `PS5-Free-Radio-FM` Features Preserved**:
  - In-game car radio wheel integration (own station name, custom cover icon, vehicle vs. on-foot direct audio volume, continue or pause when exiting vehicle, room radios).
  - Universal **Favorites** (`★` tab) across Spotify, YouTube Music, SoundCloud, World Stations, and Local/Network Music.
  - **Local PS5 / USB / SMB / WebDAV-HTTP / Jellyfin / DLNA / M3U Playlists / SoundCloud**.
  - **9-language Web UI** (including **Hebrew** and **Arabic RTL**) + **13-language in-game overlay menu** + live log viewer with automatic OAuth token/credential masking.

---

## Quick Start & Installation

### 1. Download
Download **`gta6-vice-radio-fm.elf`** from the [Latest Release](https://github.com/guygrinberger/PS5-Vice-Radio-FM/releases/latest) (single-file release bundling the player, `ps5-mvfg` menu thread, and embedded Web UI).

Make sure you also have **[`ps5-mvfg`](https://github.com/Swordpdf/ps5-mvfg)** (V0.10+ / `ps5-fgng` with FM-radio bridge) installed for the in-game overlay, and **[nanoDNS](https://github.com/drakmor/nanoDNS)** configured in your PS5 network settings.

### 2. Send to your PS5 (14.42+)

**Option A — Payload Manager (recommended)**
Copy `gta6-vice-radio-fm.elf` to your Payload Manager payloads folder (e.g. `/data/payloads/` or USB) alongside `ps5-mvfg.elf`, and enable auto-load or launch it before/after starting GTA VI.

**Option B — Manual via `nc` / `socat` to ELF loader (port 9021)**
```bash
nc -w 2 <PS5-IP> 9021 < gta6-vice-radio-fm.elf
```

### 3. Open the Web Dashboard
On your phone, tablet, or computer on the same Wi-Fi/LAN as your PS5, open:
```text
http://<PS5-IP>:9180
```
*(Or press **Touchpad** while the in-game menu is open to scan the QR code!)*

From the Web UI you can:
1. Sign in to **Spotify** (or load a mood/genre/public URL immediately).
2. Browse **YouTube Music** moods/genres/charts/search (or link your account via TV code for private playlists).
3. Pick any **country** in **World Radio** and browse/preview/play/save its live stations.
4. Tune your **Equalizer**, **Crossfade**, **Volume**, and **Vibe Decks**.

---

## Controller Controls

### In-Game Overlay Menu (`ps5-mvfg`)
| Shortcut | Action |
| --- | --- |
| **L1 + R1 + D-Pad Right** | Open / close Vice Radio FM overlay menu |
| **L1 / R1** | Switch tabs (`★ Favorites`, `Spotify`, `YT`, `Stations`, `Browse`, `Music`) |
| **D-Pad Up / Down** | Move selection |
| **D-Pad Left / Right** | Previous / next page |
| **Cross (`✕`)** | Play / pause selected item (in Browse: add station; in Settings: toggle/cycle) |
| **Square (`□`)** | Switch source/playlist (Spotify/YT), audition station (Browse), change view (Music), or remove station (Stations) |
| **Triangle (`△`)** | Add / remove item from Favorites (`★`) |
| **L2 / R2** | Seek backward / forward 10 seconds (hold to repeat) |
| **L3 / R3** | Volume down / up (hold to repeat) |
| **OPTIONS** | Open / close Settings (Volumes, On-Foot, Shuffle, **Equalizer**, Large View, Card Size, Language) |
| **Touchpad** | Show Web UI URL & QR code |
| **Circle (`○`)** | Back / close menu |

### Radio Wheel & Driving Shortcuts (Menu Closed)
| Shortcut | Action |
| --- | --- |
| **Radio Wheel Open (`L1` / Left) + `R2` / `L2`** | Next / previous track |
| **Radio Wheel Open + `R3`** | Next source (Spotify → YouTube Music → SoundCloud → Saved Stations → Music) |
| **Radio Wheel Open + `□` / `○`** | Volume down / up |
| **Anywhere (Driving or On Foot): `R3` (or `L3`) + `→` / `←`** | Next / previous track |
| **Anywhere: `R3` (or `L3`) + `↓`** | Pause / resume |

---

## Architecture

```mermaid
flowchart LR
    Phone["Phone / Browser\nhttp://&lt;PS5-IP&gt;:9180"] <--> Web["Embedded Web Server\n(src/player/web.c)"]
    Web <--> Player["Vice Radio Player Thread\n(src/vip/player.c)"]
    Menu["In-Game Overlay Thread\n(src/menu/menu.c)"] <-->|"UDP 127.0.0.1:9181"| Player
    Menu -->|"MVFG Shared Bridge"| MVFG["ps5-mvfg Overlay\n(4K Tile Compositor)"]

    subgraph Sources["Streaming & Media Engines (libcurl + DoH 1.1.1.1)"]
        SP["Spotify PKCE + Vibe Tuner\n(spotify.c)"]
        YTM["YouTube Music InnerTube\n(ytmusic.c)"]
        WR["World Radio 200+ Countries\n(directory.c)"]
        NET["SoundCloud / Jellyfin / DLNA / SMB / USB"]
    end

    Sources --> Stream["Audio Streamer\n(MP3 · M4A AAC · HLS AAC · ADTS AAC+)"]
    Stream --> DSP["48 kHz Resampler +\n6-Preset Biquad EQ & Limiter\n(resampler.c · dsp.c)"]
    DSP -->|"Live AOB / offsets.ini Ring Hook"| Game["GTA VI 1.003+ Car Radio\n(game_hook.c · game_sig.c)"]
    DSP -->|"Direct On-Foot Output"| Foot["PS5 SceAudioOut\n(foot_audio.c)"]
```

---

## GTA VI 1.003+ Offset Resolution & PS5 14.42 ASLR (All Regions)

Vice Radio FM is **Title-ID agnostic** and **ASLR-aware** — it attaches directly to GTA VI's `eboot.bin` across all regions (`PPSA01547` US/EU/Global, `PPSA29660` JP, `PPSA38500` AU/NZ) and handles both PS5 FW `14.42` randomized `eboot.bin` load bases and shifted `01.003.xxx+` RVAs (`src/vip/game_sig.c` & `src/vip/game_hook.c`):
1. **Live ASLR Base Detection (`eboot.bin`)**: Queries `kernel_dynlib_handle("eboot.bin")` + `kernel_dynlib_mapbase_addr()` instead of hardcoding `0x400000`, so GTA VI hooks work reliably on PS5 firmware `14.10` / `14.42+`.
2. **24-Symbol Live x86_64 AOB Scanner + Optional `offsets_<TITLEID>_<VER>.ini`**: Automatically resolves `radio_mgr`, `wave_player`, `mixer`, `audio_engine`, `text_store`, `pad0`, and callback vtables in memory (and honors optional `/data/gta6-vice-radio-fm/offsets_<TITLEID>_<VER>.ini` → `offsets_<TITLEID>.ini` → `offsets.ini` overrides — see [docs/OFFSETS_1003.md](docs/OFFSETS_1003.md)).
3. **Zero-Collision Remote-`mmap` Native Mixer & Data-Only Wheel Text**: Allocates a private 256 KiB RWX block outside GTA VI's image (`0x71000000+`) for the freestanding 48 kHz stereo mixer and ring buffer, and updates Radio Wheel station/track strings purely via GTA VI's `text_store` Swiss hash table — zero `.text` code caves and clean coexistence with **ViceFX** and **`ps5-mvfg`**.

---

## Building from Source

### Host Tests (Linux / macOS — no PS5 SDK required)
```bash
make test
```
Runs 26 ASan/UBSan C unit test suites (`dsp`, `adts_aac`, `mp4_aac`, `game_sig`, `spotify`, `ytmusic`, `directory`, `web`, `audio_stream`, `resampler`, `lang`, `netfs`, etc.), JS/i18n verification, 13-language menu layout checks, and the kernel lock checker (`tools/check_klock.py`).

### PS5 Payload Build (`14.42+`)
```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
bash .github/scripts/setup-sdk.sh
make -j"$(nproc)"
```
Produces:
- `gta6-vice-radio-fm.elf` — single-file release (player + menu + embedded web UI)
- `gta6-vice-radio-fm-player.elf` & `gta6-vice-radio-fm-menu.elf` — split development payloads

---

## Documentation
- **[User Manual](docs/MANUAL.md)** — Detailed setup for Spotify PKCE, YouTube Music TV Device Code, World Radio, nanoDNS, EQ, SMB/Jellyfin/DLNA, and troubleshooting.
- **[GTA VI 1.003+ Offsets Guide](docs/OFFSETS_1003.md)** — How live AOB scanning works and how to create custom `offsets.ini` profiles.
- **[Release Process](docs/RELEASE.md)** — How releases, checksums, and `ps5-mvfg` pairing are managed.

---

## Credits & License

Licensed under the **GNU General Public License v3.0 or later ([GPL-3.0-or-later](LICENSE))**.

Built with gratitude on top of the PS5 homebrew community's open-source work:
- **[corgan2222/PS5-Free-Radio-FM](https://github.com/corgan2222/PS5-Free-Radio-FM)** (GPL-3.0-or-later) — Core PS5 player architecture, `ps5-mvfg` menu renderer, web server, SoundCloud/Jellyfin/DLNA/SMB support, and GTA VI radio hook foundation.
- **[ZackBeal/radio305-ps5](https://github.com/ZackBeal/radio305-ps5)** (GPL-3.0-or-later) — GTA VI live AOB radio signature patterns, freestanding remote-`mmap` stereo mixer, and `text_store` Swiss-table design.
- **[Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg)** — In-game 4K tile overlay bridge.
- **[ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk)** — Open-source PS5 Payload SDK (including 14.42 support).
- **[drakmor/nanoDNS](https://github.com/drakmor/nanoDNS)** — PSN-blocking DNS for jailbroken PS5s.
- **[radio-browser.info](https://www.radio-browser.info/)** & **[gtaradio.net](https://gtaradio.net/)** — Open worldwide radio & GTA Classics directories.
- **Bundled Libraries**: FAAD2 (GPL-2.0-or-later), libsmb2 (LGPL-2.1), minimp3 (CC0), stb_truetype & stb_image (MIT/Public Domain), Roboto Medium (Apache-2.0).
