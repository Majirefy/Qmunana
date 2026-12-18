# Qmunana

**[English](README.md) · [简体中文](README.zh-CN.md)**

**QQ Music, on both screens of the RG DS Plus / RG DS.**

Qmunana is an unofficial, native dual-screen QQ Music client for **BananaOS 0.6.0** on the
Anbernic RG DS Plus and RG DS (the 1024×768 logical layout is scaled onto the RG DS
640×480 panels). The top panel shows the album cover, KTV-style lyrics and the current
source; the bottom panel is a touch-first player with a left icon tab bar.

![Top screen](docs/screenshots/top.png)
![Bottom screen](docs/screenshots/bottom.png)

## Release

Current release: [Qmunana 1.2.0](https://github.com/Majirefy/Qmunana/releases/tag/v1.2.0)

Release asset: [Qmunana-1.2.0-aarch64.zip](https://github.com/Majirefy/Qmunana/releases/download/v1.2.0/Qmunana-1.2.0-aarch64.zip)

Developer notes and porting pitfalls for future contributors/agents: [AGENTS.md](AGENTS.md)

## Status — 1.2.0

- Separate Daily, Liked, Playlists and Hot Chart pages with the Now Playing margins
- Async `PageLoader` for every library page/card/Play All action; tab switching is immediate
- Page cache with a five-minute quiet background refresh plus a manual Refresh button
- Full liked/playlist libraries load in the background (30/page), with no 600-song cap
- Queue drag reorder, play-next, delete, title/artist sort, duplicate removal; edits persist immediately
- Lyric translation fetched from the musicu lyric endpoint when QQ supplies it; visible toggle in the player
- Album cover, KTV lyrics, ±10 s per-song lyric offset, 360 ms top-screen dissolve
- Left icon tab bar: Now Playing / Daily / Liked / Playlists / Hot Chart / Settings
- Hot chart cards use real first-track covers and align to the full 76–976 content width
- Offline download (one at a time, queueable), offline marker, clear-cache and clear-offline actions
- Audio quality selector 320K / 128K / AAC; sleep timer with countdown in the status area
- Battery icon + percentage replaced the header brand; About panel with version/credits
- Login QR uses a unique path per attempt, fixing stale QR codes
- QQ profile avatar + nickname, logout confirmation, in-app QR account switching
- Lid close/open handling, bottom-panel backlight keeper, aw88166 amplifier watchdog
- Dual-screen KMSDRM + OpenGL ES 2 + libmpv audio-only playback
- BananaOS Store package with catalog entry, icons, screenshots and validation

## Controls

| Input | Action |
|---|---|
| `START` / `X` | Play / pause |
| `L1` / `R1` | Previous / next |
| `L2` / `R2` | Seek −10 s / +10 s |
| `Y` | Cycle play mode |
| `SELECT` | Open queue overlay |
| `B` | Close About; otherwise quit |
| Touch | Tabs, progress drag, transport, queue scroll, playlist select |
| Long-press queue row | Release = actions; drag = reorder |
| Long-press queue actions | Play next / move / download / delete / sort / dedupe |
| `VOL±` | System volume (system OSD) |

## Install

### BananaOS Store

Once the catalog entry is merged upstream, install **Qmunana** from the Store. The Store
installs to `/storage/.config/rocknixds/qmunana` and keeps `data/` and `cache/` on update.

### Ports fallback

Download `Qmunana-{version}-aarch64.zip` from GitHub Releases and unpack it under
`/data/roms/ports/`, then refresh the Ports menu. The app folder and `Qmunana.sh` are both
included.

## Login

Qmunana starts with `--qq`; without a saved session it shows a QR code on the top screen.
Scan with the mobile QQ app. Cookies are kept in `data/qq-cookies.txt` and refreshed on
startup. The last source and position are kept in `data/resume.txt`.

## Build

Requirements: C++17, SDL2, SDL2_ttf, libmpv headers, Zig 0.17.1 for the aarch64 cross
build, and the device SDL2/freetype dev libs under `build/devlibs` (`make libs` on the
device once).

```sh
make                         # host build
make store-bin               # aarch64 Store binary
./store/package.sh           # reproduce the release zip
./store/validate.sh dist/Qmunana-1.2.0-aarch64.zip
```

The Store binary links `libmpv`, `libass` and the stubs relative to its own directory
(`$ORIGIN/../lib/...`); `store/launch.sh` sets `QMUNANA_DATA`, `QQ_STATE_DIR` and
`LD_LIBRARY_PATH`.

### Run on the device

```sh
make libs                    # copy the device dev libs once
make device
make deploy                  # /data/qqtest + /data/roms/ports/Qmunana.sh
make run-device
```

## Architecture

```text
src/main.cpp          SDL2 init, dual windows, input, QQ queue, resume, sleep timer
src/top_screen.cpp    cover, blur, KTV lyrics, source header, OSD, dissolve transition
src/bottom_screen.cpp tab bar, player controls, queue, settings, playlists
src/qq_api.cpp        toplist, daily, liked pages, playlists, vkey, lyric, cover, profile
src/qq_login.cpp      QR ptlogin worker
src/mpv_player.cpp    audio-only libmpv (vo=null, ao=alsa)
src/touch_watch.cpp   Goodix evdev touch reader
src/lid_guard.cpp     lid sleep hold/recover
src/ampwatch.cpp      /dev/kmsg aw88166 failure → ao-reload
```

Both panels are separate SDL KMSDRM windows: display 0 is the top DSI-2 panel and display 1
the bottom DSI-1 panel. The bottom UI is rendered at 4 Hz (or on change); the top stays at
60 fps. See [docs/architecture.md](docs/architecture.md) for details.

## Privacy

Qmunana is unofficial and is not affiliated with Tencent or QQ Music. It never bundles
music; playback streams audio through libmpv. Login cookies, cover/lyric caches and the
resume file stay in the app's `data/` and `cache/` folders. There is no telemetry. See
[PRIVACY.md](PRIVACY.md).

## Known limitations

- QQ Music APIs are unofficial and can change or rate-limit.
- Liked songs and playlists page 30 songs at a time in the background. The first page appears
  immediately, but a very large library (3000+ songs) can take tens of seconds to finish appending.
- Deep resume searches pages in the background and stays paused until the saved track is found.
- Hot charts load the first 100 tracks; chart pagination is not implemented.
- True overlapping crossfade is not available: the device ALSA output is exclusive (`hw:1`
  through banana_eq), so a second simultaneous player gets `Device or resource busy`.
- Translation only appears when QQ supplies a translation; many foreign songs have none.
  Romanization is not shown.
- Red-heart write, search and comments are not included in 1.2.0.
- The Store catalog entry needs a one-time merge into the BananaOS upstream catalog.

## Credits

Built on the platform work proven by [Bilinana](https://github.com/Majirefy/Bilinana).
Uses SDL2, SDL2_ttf, libmpv/FFmpeg, libass, stb_image, WenQuanYi Micro Hei and Source Han
Sans KR. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License

MIT — see [LICENSE](LICENSE).

## Links

- [ROADMAP.md](ROADMAP.md)
- [CHANGELOG.md](CHANGELOG.md)
- [Store packaging](store/README.md)
- [BananaOS notes](docs/bananaos.md)
