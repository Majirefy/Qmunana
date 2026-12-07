# Qmunana roadmap

**[English](ROADMAP.md) · [简体中文](ROADMAP.zh-CN.md)**

## v0.1.0 / v0.1.1 — Milestone 1 (done)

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

## v0.2 — Library and cache

- [ ] Playlist pagination and full liked history (beyond the current 600-song resume scan)
- [ ] LRU limit for top-screen cover/lyric textures
- [ ] Bound total app cache and show a cache size/reset control
- [ ] Source-specific empty/error/offline states

## v0.3 — Queue and playback

- [ ] Delete from queue, drag to reorder, play-next priority
- [ ] Persist the full queue, not just the current track
- [ ] Audio quality selection (320K / 128K / AAC)
- [ ] Seek preview on the progress bar
- [ ] Optional crossfade duration setting

## v0.4 — Lyrics and polish

- [ ] Lyric offset adjustment (±0.5 s) persisted per song
- [ ] Translation/romanization toggle where available
- [ ] Long-press context actions
- [ ] Sleep timer countdown in the status area

## Later

- [ ] Download/offline cache for playable tracks
- [ ] Red-heart write support (requires the signed write channel)
- [ ] Bluetooth/OSD edge cases
- [ ] More languages and font fallback tests
- [ ] Automated device smoke test in CI (KMSDRM + audio)
