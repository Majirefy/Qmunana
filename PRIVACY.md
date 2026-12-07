# Privacy

**[English](PRIVACY.md) · [简体中文](PRIVACY.zh-CN.md)**

Qmunana is an unofficial QQ Music client. It is not affiliated with Tencent.

- Login cookies (`data/qq-cookies.txt`), the login response, the resume file and cached
  covers/lyrics are stored locally in the app's `data/` and `cache/` folders.
- The app has no telemetry, analytics or crash-upload service.
- Network requests go to QQ Music endpoints and its CDN to search/fetch metadata, obtain
  playback URLs, download lyrics/covers and sign in.
- Audio is streamed; Qmunana does not bundle or redistribute music files.
- Removing `data/qq-cookies.txt` (or using **退出登录**) removes the local QQ session.
- The Store update keeps `data/` and `cache/` by design; use the Store's data reset or
  delete those folders to remove all local state.
