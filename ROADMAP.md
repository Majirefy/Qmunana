# Qmunana roadmap

**[English](ROADMAP.md) · [简体中文](ROADMAP.zh-CN.md)**

## v1.1.0 (done)

- [x] Dual-screen KMSDRM/GLES player, top cover + KTV lyrics
- [x] Bottom touch tab bar (Now Playing / Daily / Liked / Playlists / Settings)
- [x] QQ QR login, session refresh, profile avatar/nickname
- [x] Toplist, daily recommendations, liked songs, user playlists
- [x] Liked pagination (30 per page)
- [x] Resume last source/song/position
- [x] Sleep timer, brightness, system volume
- [x] Lid open/close recovery, bottom backlight keeper, aw88166 watch
- [x] Store package, catalog entry, icons, screenshots, validation
- [x] New pixel-art Qmunana icon (v0.1.1)

## v1.1–1.1.2 — Library, queue and lyrics (done)

- [x] Playlist pagination (30 songs/page)
- [x] Queue delete, drag reorder, play-next, up/down
- [x] Bounded cover/lyric LRU cache (6 tracks)
- [x] Lyric translation and ±10 s offset (three capsules)
- [x] Startup restore paused on the Now Playing tab
- [x] Full liked and playlist libraries loaded in background (3000+ songs)
- [x] Total app cache size/reset control
- [x] Audio quality selection (320K / 128K / AAC)
- [x] Seek preview
- [x] Sleep timer countdown in the status area

## v1.2.0 — Library pages and polish (done)

- [x] Independent Daily / Liked / Playlists / Hot Chart pages with shared margins
- [x] Async PageLoader for tab pages, card loads and Play All
- [x] Page cache with 5-minute background refresh and a manual Refresh action
- [x] Playlist list geometry and row style identical to the Now Playing queue
- [x] Rounded alpha-clipped covers; real Hot Chart first-track covers
- [x] Queue persistence on edit, title/artist sort and duplicate removal
- [x] musicu translation fetch (`trans=1`, base64) and persistent translation toggle
- [x] Offline download queue, clear-cache and clear-offline settings actions
- [x] Battery icon + percentage and About panel with build version
- [x] Login QR uses a unique file path per attempt
- [x] Previous/Next held-state feedback
- [ ] True overlapping crossfade — blocked by exclusive ALSA (`hw:1`/banana_eq)

## Later

- [x] Download/offline cache for playable tracks
- [ ] Red-heart write support (requires the signed write channel)
- [ ] Search and comments (out of scope for 1.2.0)
- [ ] Bluetooth/OSD edge cases
- [ ] More languages and font fallback tests
- [ ] Automated device smoke test in CI (KMSDRM + audio)
