# Qmunana

**[English](README.md) · [简体中文](README.zh-CN.md)**

**让 QQ 音乐同时出现在 RG DS Plus 的两块屏幕上。**

Qmunana 是一个非官方、原生双屏的 QQ 音乐客户端，面向 **BananaOS 0.6.0** / Anbernic RG DS Plus。
上屏显示专辑封面、KTV 歌词和当前来源；下屏是触摸优先的播放器，左侧为图标 TabBar。

![上屏](docs/screenshots/top.png)
![下屏](docs/screenshots/bottom.png)

## 发布

当前版本：[Qmunana 1.1.2](https://github.com/Majirefy/Qmunana/releases/tag/v1.1.2)  
发布资产：[Qmunana-1.1.2-aarch64.zip](https://github.com/Majirefy/Qmunana/releases/download/v1.1.2/Qmunana-1.1.2-aarch64.zip)

## 状态 — 1.1.2

- 启动恢复上次列表/歌曲/位置但保持暂停，并停在“正在播放”Tab
- QQ 音乐扫码登录（ptlogin QR → QQConnect → music key）与会话刷新
- 热歌榜、每日推荐、我喜欢的音乐、用户歌单
- 我喜欢/收藏歌单后台加载完整歌库（30 首/页），无 600 首上限
- 队列拖动排序、下一首播放、删除；封面/歌词 LRU 缓存
- 歌词翻译与 ±10 秒歌词偏移
- 专辑封面、歌词、KTV 高亮、结尾歌词固定位置，切歌/切来源 360ms 溶解交叉
- 下屏左侧图标 TabBar：正在播放 / 每日推荐 / 我的红心 / 收藏歌单 / 热歌榜 / 设置
- 触摸：进度条拖动、播放控制、播放模式、11 行队列滑动、歌单选择、长按队列操作
- 断点续播：记住上次来源、歌曲、播放位置
- 睡眠定时（关闭 / 15 / 30 / 60 / 90 / 120 分钟，单选）
- 亮度、系统音量滑条
- QQ 头像 + 昵称、退出登录二次确认、App 内扫码切换账号
- 合盖/开盖恢复、下屏背光保持、aw88166 功放看护
- 双屏 KMSDRM + OpenGL ES 2 + libmpv 纯音频播放
- BananaOS Store 打包：catalog、图标、截图、校验脚本

## 操作

| 输入 | 动作 |
|---|---|
| `START` / `X` | 播放 / 暂停 |
| `L1` / `R1` | 上一首 / 下一首 |
| `L2` / `R2` | 后退 10 秒 / 前进 10 秒 |
| `Y` | 切换播放模式 |
| `SELECT` | 打开队列浮层 |
| `B` | 退出（播放页） |
| 触摸 | Tab、进度拖动、播放控制、队列滑动、歌单点选 |
| 长按队列行 | 松手打开操作菜单；拖动调整顺序 |
| `VOL±` | 系统音量（系统 OSD） |

## 安装

### BananaOS Store

Catalog 合并后，可在 Store 中安装 **Qmunana**。Store 安装到
`/storage/.config/rocknixds/qmunana`，升级时保留 `data/` 与 `cache/`。

### Ports 回退安装

从 GitHub Releases 下载 `Qmunana-{version}-aarch64.zip`，解压到 `/data/roms/ports/`，
刷新 Ports 菜单。压缩包内同时包含 `Qmunana/` 目录和 `Qmunana.sh`。

## 登录

Qmunana 以 `--qq` 启动；没有有效会话时，上屏显示二维码，用手机 QQ 扫码。
Cookie 保存在 `data/qq-cookies.txt`，启动时自动刷新；上次来源与位置保存在
`data/resume.txt`。

## 构建

需要 C++17、SDL2、SDL2_ttf、libmpv 头文件、Zig 0.17.1（aarch64 交叉编译），以及
设备 SDL2/freetype 开发库 `build/devlibs`（在设备上执行一次 `make libs`）。

```sh
make                         # 主机构建
make store-bin               # aarch64 Store 二进制
./store/package.sh           # 生成发布 zip
./store/validate.sh dist/Qmunana-1.1.2-aarch64.zip
```

Store 二进制通过 `$ORIGIN/../lib/...` 相对路径加载 libmpv、libass 和 stubs；
`store/launch.sh` 会设置 `QMUNANA_DATA`、`QQ_STATE_DIR` 与 `LD_LIBRARY_PATH`。

### 在掌机上运行

```sh
make libs                    # 首次复制设备开发库
make device
make deploy                  # /data/qqtest + /data/roms/ports/Qmunana.sh
make run-device
```

## 架构

```text
src/main.cpp          SDL2 初始化、双窗口、输入、QQ 队列、续播、睡眠定时
src/top_screen.cpp    封面、模糊背景、KTV 歌词、来源标题、OSD、溶解过渡
src/bottom_screen.cpp TabBar、播放控制、队列、设置、歌单
src/qq_api.cpp        榜单、每日推荐、红心分页、歌单、vkey、歌词、封面、资料
src/qq_login.cpp      扫码登录工作线程
src/mpv_player.cpp    纯音频 libmpv（vo=null, ao=alsa）
src/touch_watch.cpp   Goodix evdev 触摸读取
src/lid_guard.cpp     合盖睡眠保持/恢复
src/ampwatch.cpp      /dev/kmsg aw88166 失败 → ao-reload
```

两块屏幕是两个独立的 SDL KMSDRM 窗口：display 0 为上屏 DSI-2，display 1 为下屏
DSI-1。下屏平时 4Hz 刷新（状态变化立即刷新），上屏保持 60fps。

## 隐私

Qmunana 是非官方客户端，与腾讯/QQ 音乐无隶属关系。不内置音乐；音频通过 libmpv
在线播放。登录 Cookie、封面/歌词缓存和续播文件都保存在 App 的 `data/`、`cache/`。
没有遥测。详见 [PRIVACY.zh-CN.md](PRIVACY.zh-CN.md)。

## 已知限制

- QQ 音乐接口非官方，可能变更或限流；
- 我喜欢和歌单按 30 首/页在后台加载完整歌库。第一页立即可用，但 3000 首以上的大库
  可能需要几十秒才能全部追加完。
- 续播定位在后台翻页搜索，找到前保持暂停。
- 热歌榜只加载前 12 首，暂未接榜单分页。
- 封面/模糊背景/歌词纹理 LRU 上限为 6 首；尚未提供 App 总缓存上限和清理入口。
- 队列顺序和编辑只在本次运行中有效；重启只恢复来源、当前歌曲和位置，不恢复完整队列。
- 歌词偏移是本次运行的全局值，不按歌曲保存；翻译仅在 QQ 返回 `trans` 时显示，暂无
  罗马音开关。
- 音质走账号可用的 320K 路径，暂无音质选择或离线下载。
- Store catalog 需要一次性合并。

## 致谢

平台基础来自 [Bilinana](https://github.com/Majirefy/Bilinana)。使用 SDL2、SDL2_ttf、
libmpv/FFmpeg、libass、stb_image、文泉驿微米黑、Source Han Sans KR。
详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

## 许可

MIT，见 [LICENSE](LICENSE)。

## 链接

- [ROADMAP.zh-CN.md](ROADMAP.zh-CN.md)
- [CHANGELOG.zh-CN.md](CHANGELOG.zh-CN.md)
- [Store 打包](store/README.md)
- [BananaOS 说明](docs/bananaos.md)
