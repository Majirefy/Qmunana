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
- [ ] Total app cache size/reset control
- [ ] Audio quality selection (320K / 128K / AAC)
- [ ] Seek preview and optional crossfade
- [ ] Sleep timer countdown in the status area

## Later

- [ ] Download/offline cache for playable tracks
- [ ] Red-heart write support (requires the signed write channel)
- [ ] Bluetooth/OSD edge cases
- [ ] More languages and font fallback tests
- [ ] Automated device smoke test in CI (KMSDRM + audio)
