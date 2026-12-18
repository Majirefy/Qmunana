# Qmunana

**[English](README.md) · [简体中文](README.zh-CN.md)**

**让 QQ 音乐同时出现在 RG DS Plus / RG DS 的两块屏幕上。**

Qmunana 是一个非官方、原生双屏的 QQ 音乐客户端，面向 **BananaOS 0.6.0** / Anbernic RG DS Plus 与 RG DS（640×480 面板按逻辑 1024×768 等比缩放）。
上屏显示专辑封面、KTV 歌词和当前来源；下屏是触摸优先的播放器，左侧为图标 TabBar。

![上屏](docs/screenshots/top.png)
![下屏](docs/screenshots/bottom.png)

## 发布

当前版本：[Qmunana 1.2.0](https://github.com/Majirefy/Qmunana/releases/tag/v1.2.0)
发布资产：[Qmunana-1.2.0-aarch64.zip](https://github.com/Majirefy/Qmunana/releases/download/v1.2.0/Qmunana-1.2.0-aarch64.zip)

开发笔记与移植踩坑（给后续贡献者/Agent）：[AGENTS.md](AGENTS.md)

## 状态 — 1.2.0

- 今日推荐、我的收藏、歌单、热歌榜独立页面，统一正在播放页边距
- 所有资料库页面/卡片/全部播放均使用后台 `PageLoader`，切 Tab 立即响应
- 页面缓存 5 分钟，切回自动静默刷新，并提供手动「刷新」按钮
- 我喜欢/收藏歌单后台加载完整歌库（30 首/页），无 600 首上限
- 队列拖动排序、下一首播放、删除、按歌名/歌手排序、去重；编辑立即保存
- 歌词翻译从 musicu 歌词接口按需获取，播放页提供翻译开关
- 专辑封面、KTV 歌词、±10 秒单曲歌词偏移、上屏 360ms 溶解过渡
- 下屏左侧图标 TabBar：正在播放 / 今日推荐 / 我的收藏 / 歌单 / 热歌榜 / 设置
- 热歌榜卡片使用榜单第一首真实封面，并统一到 76–976 内容宽度
- 离线下载（单任务/可排队）、离线标识、清缓存与清离线入口
- 音质选择 320K / 128K / AAC；睡眠定时在状态区显示倒计时
- 右上角电池图标 + 百分比；设置页「关于」显示版本和作者信息
- 登录二维码每次使用独立路径，修复扫到旧码不生效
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
| `B` | 关闭「关于」；其他情况退出 |
| 触摸 | Tab、进度拖动、播放控制、队列滑动、歌单点选 |
| 长按队列行 | 松手打开操作菜单；拖动调整顺序 |
| 队列菜单 | 下一首 / 上移 / 下移 / 下载 / 删除 / 按歌名或歌手排序 / 去重 |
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
./store/validate.sh dist/Qmunana-1.2.0-aarch64.zip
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
- 热歌榜加载前 100 首，暂未接榜单分页。
- 设备 ALSA 为独占输出（`hw:1` + banana_eq），第二路播放器会 `Device or resource busy`，
  因此暂不支持真正重叠的交叉淡化。
- 翻译只在 QQ 提供翻译时显示；很多外文歌本身没有翻译，暂无罗马音。
- 1.2.0 不包含红心写入、搜索和评论。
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
