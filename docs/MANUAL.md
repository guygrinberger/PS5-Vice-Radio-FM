# PS5 Vice Radio FM — User Manual

Complete setup and feature guide for **PS5 Vice Radio FM** (`v1.0.0`) on jailbroken PlayStation 5 (`14.42+`) running **GTA VI (`1.003+`)**.

---

## 1. Prerequisites Checklist

1. **PS5 Firmware 14.42 or higher** with an active ELF loader on port `9021`.
2. **GTA VI version `01.003.000` or higher** — all regional Title IDs supported (`PPSA01547` US/EU/Global, `PPSA29660` JP, `PPSA38500` AU/NZ).
3. **`ps5-mvfg` (V0.10+ / `ps5-fgng`)** loaded so the in-game overlay menu and now-playing cards render on screen.
4. **Internet connection with nanoDNS** configured in PS5 Network Settings.
   - Because nanoDNS blocks Sony domains and may restrict standard DNS queries, Vice Radio FM automatically configures `libcurl` with **DNS-over-HTTPS (`https://1.1.1.1/dns-query`)** so Spotify, YouTube Music, Radio-Browser, and radio streams connect reliably without touching Sony servers.

---

## 2. Opening the Web Configuration Page

1. Launch `gta6-vice-radio-fm.elf` on your PS5.
2. On any phone, tablet, or browser on the same Wi-Fi/LAN, visit:
   ```
   http://<YOUR-PS5-IP>:9180
   ```
   *(Tip: While inside GTA VI, open the overlay with `L1 + R1 + Right` and press **Touchpad** to display a scannable QR code with your exact PS5 IP.)*
3. All data, playlists, artwork caches, settings, and logs live on the PS5 under:
   ```
   /data/gta6-vice-radio-fm/
   ```

---

## 3. Setting Up Spotify

### Option A — Instant Use (No Account Needed)
In the **Spotify** tab of the Web UI:
- Pick any of the **36 Moods, Genres & Eras** (e.g., *Night Drive*, *Hip-Hop & Rap*, *Synthwave*, *80s Vice Classics*) and click to load it straight into your PS5 Spotify folder.
- Or use the **Smart Vibe Tuner** (choose Energy, Tempo/BPM, Decade, and Explicit filter) and click **Generate Vibe Station**.
- Or paste any public `https://open.spotify.com/playlist/...`, album, or track URL and click **Load URL**.

### Option B — Full Account Sign-In (Saved Playlists, Liked Songs, Top Tracks, Recently Played)
1. Go to the [Spotify Developer Dashboard](https://developer.spotify.com/dashboard) and create a free app.
2. Add this **Redirect URI** (Spotify requires `https://` or `http://127.0.0.1`, not LAN HTTP IPs):
   ```
   https://guygrinberger.github.io/PS5-Vice-Radio-FM/
   ```
   *(The HTTPS GitHub Pages relay forwards Spotify's sign-in code straight back to your PS5 on your local LAN automatically — or you can use `http://127.0.0.1:8888/callback` and paste the callback URL in the Web UI.)*
3. Copy your app's **Client ID** (no Client Secret is needed — Vice Radio FM uses secure **OAuth 2.0 PKCE** with pure-JS SHA-256 that works over plain LAN HTTP in Chrome, Firefox, and Safari).
4. Paste the Client ID in the **Spotify** tab → click **Connect Spotify (OAuth PKCE)**.
5. After approving on Spotify, you return to the PS5 Web UI automatically and all your **Saved Playlists**, **Liked Songs**, **Top Tracks**, and **Recently Played** appear with one-click loading.

### Playback Modes (Standalone vs. LAN Bridge)
- **Standalone PS5 Mode (Default)**: Leave the Bridge URL empty. Each Spotify track is automatically matched and streamed at full length in AAC via the built-in YouTube Music engine while displaying authentic Spotify track names and HD album artwork.
- **LAN Spotify Bridge (Optional)**: If you run a local `librespot` HTTP streamer on a PC/Raspberry Pi/NAS on your LAN, enter its base URL (e.g. `http://192.168.1.10:8088`) and Vice Radio FM will request `http://192.168.1.10:8088/track/<spotify_id>.mp3`.

---

## 4. Setting Up YouTube Music

### Account-Free Mode (Works Out of the Box)
Open the **YouTube Music** tab to immediately:
- Search any song, artist, album, or mix.
- Click any of the **28 Moods, Genres, Eras & Podcasts**.
- Browse **Top Charts** across 16 countries (Global, US, UK, Israel, Germany, France, Spain, Italy, Brazil, Japan, South Korea, Canada, Australia, etc.).
- Load any public `music.youtube.com/playlist?list=...` or `youtube.com` link.
- Toggle **Endless Auto-Mix** so Vice Radio FM continuously appends related tracks when a playlist reaches its end.

### Private Playlists & Liked Music (TV Device Code Sign-In)
1. Click **Sign in with Google TV Code** in the YouTube Music tab.
2. Open `https://www.google.com/device` on your phone/PC and enter the 8-character code displayed.
3. Within 5 seconds the PS5 links automatically — click **Load My Playlists** to access **Liked Music (`LM`)** and all your private/saved YouTube Music playlists.

---

## 5. Exploring World Web Radio by Country

1. Open the **World Radio** tab in the Web UI.
2. Choose a region chip (**All**, **Europe**, **North America**, **Latin America**, **Middle East**, **Asia**, **Africa**, **Oceania**) or type any country name / code in the search box.
3. Click any **Country Card** (over 200 countries listed with live station counts).
4. Inside the selected country:
   - Filter by **Genre Tag** (`pop`, `rock`, `electronic`, `hip hop`, `news`, `jazz`, `chillout`, `80s`, `90s`, `techno`, `house`, etc.).
   - Filter by **Codec** (`All`, `MP3`, or `AAC / AAC+`).
   - Sort by **Most Popular**, **Top Voted**, **Highest Bitrate**, or **Recently Working**.
   - Click **Preview** to listen right on your phone/PC speaker before committing.
   - Click **Play on PS5** to tune your car radio immediately without adding it to your saved list.
   - Click **+ Save** to add it permanently to your GTA VI **Stations** tab & radio wheel (with its station logo automatically downloaded).
5. Try **Globe Hopper** anytime for a surprise live station from a random country on Earth!

---

## 6. Real-Time Audio DSP (Equalizer & Crossfade)

Switch presets live while driving — from the **On Air** card in the Web UI or via **OPTIONS → Equalizer** inside GTA VI:

| Preset | Character |
| --- | --- |
| **Flat** | Pure unprocessed signal |
| **Bass Boost** | +6 dB 85 Hz low-shelf punch with soft limiter |
| **Vice Night** | Warm sub-bass + slight mid scoop + crisp 9 kHz synth sparkle |
| **Vocal / Podcast** | Sub-bass roll-off + clear 2.8 kHz speech presence |
| **Treble Crisp** | Airy high-shelf sparkle for dull streams |
| **Vintage Car** | Classic bandpass car dashboard speaker character |

**Crossfade** (`Off / 2s / 4s / 6s`) applies a smooth S-curve fade-in on track transitions (automatically bypassed for live radio streams).

---

## 7. Local, USB & Network Music

Under **Music & More**, you can combine:
- **PS5 internal drive**: `/data/gta6-vice-radio-fm/music/` (`.mp3` and `.m3u` playlists)
- **USB drives**: `/mnt/usb0/music` through `/mnt/usb7/music`
- **SMB shares**: `smb://user:pass@host/share/folder`
- **Web HTTP directory listings**: `http://nas/music/`
- **Jellyfin**: Quick Connect or API key
- **DLNA**: Auto-discovered local media servers
- **SoundCloud**: Public profile, likes, or playlist URLs

---

## 8. Troubleshooting & Logs

- Open the **Logs** tab in the Web UI to inspect `player.log` and `menu.log` live (the last 10 sessions are rotated in `/data/gta6-vice-radio-fm/logs/`).
- All OAuth access/refresh tokens, Bearer headers, SMB passwords, and Jellyfin API keys are automatically masked (`***`) before display or download.
- **No sound in vehicle on a brand-new GTA VI patch?** Check `player.log` for `sig:` lines and see [OFFSETS_1003.md](OFFSETS_1003.md).
- **No overlay menu appearing?** Verify `ps5-mvfg` V0.10+ is running and check `menu.log` for `mvfg bridge`.
- **Network / DNS errors?** Make sure your PS5 has working internet routing behind nanoDNS (DoH `1.1.1.1` requires HTTPS outbound on port `443`).
