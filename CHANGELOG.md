# Changelog

**[English](CHANGELOG.md) · [简体中文](CHANGELOG.zh-CN.md)**

## 1.2.1 — 2026-12-18

### RG DS support

- Added RG DS (dual 640×480 panels) support: window sizes now come from the
  real SDL/KMS display mode, while the UI keeps its fixed 1024×768 logical
  layout and is scaled with `SDL_RenderSetLogicalSize` (5/8 output on RG DS,
  unchanged 1024×768 on RG DS Plus).
- Startup logs print the real panel size and logical size
  (`panel=WxH logical=1024x768`); touch input keeps mapping the digitizer's raw
  ABS range into logical 1024×768, so hit boxes are unchanged.
- Store entry `devices` now includes `rgds`.

## 1.2.0 — 2026-12-09

### Library pages

- Added independent Daily, Liked, Playlists and Hot Charts pages with the same margins and bottom edges as Now Playing;
- Daily calendar header, Liked header actions and playlist/hot card grids;
- Like/playlist/hot data loads on a background PageLoader, so TabBar switching is immediate;
- Cached page data is reused; re-entering a page after five minutes triggers a quiet background refresh;
- Manual Refresh button on all four library pages;
- Card taps load playlist/chart tracks in the background instead of blocking the UI;
- Play All is background-loaded and switches to Now Playing when ready.

### Queue / playback

- Queue edits are persisted immediately, including drag reorder and menu actions;
- Added sort by song title / artist and duplicate removal;
- Previous/Next turns fully green only while the button is held and clears on release before the track switch;
- Login QR now uses a unique path per attempt, fixing stale QR codes.

### Lyrics / status

- Translation is fetched from the `musicu` lyric endpoint with `trans=1` and base64-decoded when needed;
- Translation toggle in the player controls persists across restarts;
- Offline files can be cleared from Settings;
- Added a battery icon with percentage in the bottom header.

### UI

- Rounded album covers are alpha-clipped at load time;
- Playlist page reuses the exact Now Playing queue panel geometry and row style;
- Hot chart cards align to the full 76–976 width and use real first-track covers;
- Header status text and battery are vertically centered with fixed spacing.

## 1.1.2 — 2026-12-08

### Full library

- Removed the 600-song liked preload cap;
- Liked songs and playlists now load every page in the background (30/page); the first page is immediate;
- Pages are appended to the active queue automatically; 3758 liked songs were loaded end-to-end in testing;
- Deep resume searches pages in the background and pauses at the saved track;
- Prefetch now copies the track, avoiding dangling references when the queue grows in the background;
- Failed pages are retried.

## 1.1.1 — 2026-12-08

### UI

- Playlist current row now uses the same capsule highlight as the Select queue; index/title/duration are vertically centered;
- Long-press drag outline, queue action popup and logout confirmation use anti-aliased rounded corners;
- Rounded masks use 4×4 supersampled SDF and are cached, removing corner jaggies.

## 1.1.0 — 2026-12-08

### Added/fixed

- Startup restores the last list/song/position but stays paused on the Now Playing tab;
- Queue long-press drag reorder, plus a release menu for play-next/up/down/delete;
- Bounded cover/lyric LRU cache; the current track is never evicted;
- Lyric translation (QQ `trans`) and ±10 s lyric offset via three capsules;
- Wider TabBar hit areas and page titles that follow the selected tab;
- Fixed the fifth (hot chart) icon jumping back to Now Playing;
- Progress knob edges align with the UI at min/max;
- Lyric offset controls restyled as three same-size capsules.

## 1.0.0 — 2026-12-08

First stable 1.0 release.

### Added/fixed

- Hot chart TabBar entry (bar-chart icon);
- Paging for liked songs and playlists (30/page, bottom loading hint);
- Queue list increased from 10 to 11 rows;
- End-of-song lyrics stay at a stable vertical position;
- Fixed prefetch dangling reference crash when switching tabs/playlists;
- Fixed logo texture destroyed by pause toast;
- New icon, top-screen logo and bilingual docs;
- Sleep timer, brightness/volume, account switch and logout confirmation.

## 0.1.1 — 2026-12-07

### Changed

- New Qmunana app icon (pixel-art coin + green note), transparent background and no
  external sparkles; Update Store tile/icon assets.

## 0.1.0 — 2026-12-07

First public release, packaged for BananaOS Store.

### Added

- Dual-screen QQ Music player for RG DS Plus / BananaOS 0.6.0.
- Top screen: album cover, blurred backdrop, KTV lyrics, source header, 360 ms dissolve
  transition between tracks/sources.
- Bottom screen: left icon tab bar, queue, progress drag, transport, play modes, playlist
  page, settings page.
- QQ QR login, session refresh, profile avatar/nickname and account switching.
- Hot chart, daily recommendations, liked songs (paged), user playlists.
- Resume last source/song/position.
- Sleep timer (off/15/30/60/90/120 min), brightness and system volume.
- LidGuard, bottom-panel backlight keeper and aw88166 AmpWatch (`ao-reload`).
- BananaOS Store package: launch script, catalog entry, 32/256 px icons, 320×240
  screenshots, package/validate tooling.

### Known issues

- Playlist tracks and resume scans are capped at the currently fetched pages.
- Cache LRU, queue editing, lyric offset/translation and audio-quality selection are not
  implemented yet.
