---
name: qmunana-dev
description: 在 BananaOS / Anbernic RG DS Plus 上开发、调试、打包或发布 Qmunana 时使用；覆盖双屏 SDL/KMSDRM、下屏背光与合盖、libmpv/ALSA、QQ 扫码登录、分页线程、双屏 UI 和 Store 发布。
---

# Qmunana 开发手册

Qmunana 是 RG DS Plus / BananaOS 上的 QQ 音乐客户端，双 1024×768 屏。先读
`AGENTS.md`、`docs/architecture.md`、`docs/bananaos.md` 和 `README.md`；本 skill 是
快速路径，重点是最容易重复踩的坑。

## 三条硬约束

1. **设备是唯一真相。** 宿主机 `make` 通过不代表设备能跑；双屏 SDL/KMSDRM、libmpv
   ALSA、触摸、合盖都必须在掌机上验。
2. **像素敏感。** 用户会按 1px 检查边距、圆角、基线、间距；改 UI 必须出截图。
3. **API 非官方。** QQ 接口会变、会限流、会因账号/地区不同而不同；所有失败都要能降级。

## 双屏与启动

- 两个独立 SDL 窗口：**display 0 = 上屏 DSI-2**，**display 1 = 下屏 DSI-1**，位于
  `(1024,0)`。
- `store/launch.sh` 设 `SDL_KMSDRM_FIRST=DSI-2`；没有它枚举顺序可能反过来。
- 上屏 60fps；下屏只在 `cur/playing/mode/tab` 变化或每 250ms（4Hz）重绘。不要把下屏拉到
  60fps，功耗和 CPU 都不划算。
- 必须从菜单 / Port 启动；`banana-ui` 持有 DRM master，SSH 直接跑拿不到显示。
- 新增/修改 Ports 入口后菜单可能不刷新。重启 `banana-ui`，或：
  `printf '%s\n' /data/roms/ports/Qmunana.sh > /run/banana/launch`。
- 退出时 `ERROR: Could not restore CRTC` 是 SDL/KMS 噪音，菜单通常 300ms 左右回来，
  不要当崩溃根因。
- `TTF_Init()` 必须先于下屏窗口/渲染器创建；`main.cpp` 在 `top.init()` 之后才
  `make_unique<BottomScreen>()`。否则下屏字体全空。

## 下屏背光与合盖

**下屏黑、上屏正常**时先查背光，不要先查渲染：

- BananaOS 启动 Port 时会把下屏写成 `bl_power=4`，idle timer 之后也可能再关。
- 路径从 `/run/banana/backlight-bottom` 读，通常是
  `/sys/class/backlight/backlight1`。
- `ensureBottomBacklight()` 写 `bl_power=0`，记住/恢复亮度；运行期间每 1s assert 一次
  （合盖时不要 assert）。
- 开盖恢复**不要 destroy/create 下屏窗口**：SDL KMSDRM 之后会拒绝第二个 renderer。
  保留窗口，强制重绘一帧，再打开背光。

LidGuard（`src/lid_guard.cpp`）：

- BananaOS `bananad` 合盖会 suspend，配置在 `/data/banana/bananad.conf` 的
  `lid_sleep = yes`。播放时临时改成 `no`，让合盖只关屏、不断音频。
- 改之前把原行/文件状态写进 `$QQ_STATE_DIR/lid-restore`，再持久化写 `data.conf`。
- 停止播放、退出、开盖恢复时按 note 还原；不能覆盖用户自己写的配置。
- 崩溃/断电会留下 note：下次启动 `recover()` 或 `--lid-restore-only` 必须还原。
- 退出路径必须处理 note，**绝不能把 `lid_sleep` 永久留在 `no`**。
- 合盖时暂停上屏渲染、主循环 10Hz、每 10s 打 `[lid] closed: still playing`，开盖强制
  重绘。
- `--force-lid-closed`、`--lid-cycle` 可在宿主机验证渲染暂停；真正的合盖/开盖只能实机。
- `--lid-selftest` 用临时目录测配置改写/恢复的纯逻辑。

## 构建与部署

```sh
make                 # 宿主机
make libs            # 从设备拷 SDL2/freetype 开发库到 build/devlibs（只需一次）
make device          # Zig aarch64 开发二进制
make deploy          # /data/qqtest + /data/roms/ports/Qmunana.sh
make run-device      # 通过 /run/banana/launch 启动
make store-bin       # Store 二进制（$ORIGIN rpath）
./store/package.sh
./store/validate.sh dist/Qmunana-1.2.0-aarch64.zip
```

- Zig 0.17.1，target `aarch64-linux-gnu.2.41`。
- `build/mpvdev/libmpv.so` 是指向 `store/runtime/mpv/lib/libmpv.so.2` 的符号链接，后者
  不提交；没有 `store/runtime` 时按 `store/README.md` 从 Bilinana 的 Store runtime 复制。
- Store 二进制用 `$ORIGIN/../lib/{mpv,ass,stubs}` 的 rpath，不能带
  `/data/bili-test/...` 开发机路径。
- 覆盖运行中的二进制会 `Text file busy`：先停应用，或传 `newbin` 再 `mv`。
- 停应用用 `killall qmunana-aarch64` / `pkill -x qmunana-aarch64`，**不要 `pkill -f`**，
  模式会匹配 SSH 命令行本身。
- 设备没有 sftp-server 时用 `tar -C ... -cf - ... | ssh 'tar -xf -'` 或 `scp -O`。
- `make deploy` 写开发 Ports 入口，Store 包用 `store/launch.sh`，两者不要混。

## 音频与功放

- 设备只有 ALSA，没有 PulseAudio/Wayland；输出是独占 `hw:1`（经 `banana_eq` 到
  aw88166）。**不能同时开两个播放器做交叉淡入淡出**，第二个会 `Device or resource
  busy`。
- libmpv：`vo=null`、`ao=alsa`、`audio-stream-silence=yes`；只做音频，不要建视频 output。
- 音量走 `/usr/libexec/banana/volume get/set`，不要 `amixer Master`。
- `AmpWatch` 读 `/dev/kmsg`，匹配 `aw88166 ... device start failed ... retry = 4` 后发
  `ao-reload`。这是硬件/驱动偶发失败，不是 mpv 的 bug，不要因此重建播放器。
- `end-file reason=2` 是 `loadfile` 替换当前文件产生的 STOP，**不是播完**；只有
  `MPV_END_FILE_REASON_EOF` 才能标记结束/自动下一首。早期把 STOP 当 EOF 会导致切歌误暂停。

## QQ 登录与接口

扫码链路：

```text
ptqrshow (拿 qrsig)
  -> ptqrlogin 轮询（ptqrtoken = hash33(qrsig)）
  -> code 66 未扫码 / 67 已扫码待确认 / 65 过期 / 0 成功
  -> check_sig (uin + ptsigx)
  -> graph.qq.com/oauth2.0/authorize (client_id = pt_3rd_aid)
  -> QQConnectLogin.LoginServer/QQLogin (code)
  -> 写 cookie jar / 会话
```

- **code 67 不是过期**，是“认证中”；把它当过期会让用户刚扫码就看到失败。
- **二维码文件必须每次用新路径**。TopScreen 按路径缓存纹理；反复覆盖 `qq-qr.png` 会让
  界面一直显示上一张码。现在用 `qq-qr-<milliseconds>.png`。
- `check_sig` 后要拿 `p_skey`；没有就是链路没走完，不要假装登录成功。
- 登录/刷新成功后同时更新内存 `musickey` 和 cookie jar，否则下次 vkey 还是旧 key。
- 启动时已有会话先 `refreshSession()`；vkey 失败再刷新一次并重试。
- **不要把 cookie、musickey、qrsig、二维码内容打进日志或提交。**
- vkey：`M800`（320K）/`M500`（128K）/`C400`（AAC）。匿名账号取高音质返回 `104003`，
  是权限问题，不是接口坏了。
- 搜索限流 `2001`，不要高频重试；无损 QMC/mflac 不在范围内。
- 封面 `T002R500x500M000{albummid}.jpg`；歌词 `fcg_query_lyric_new.fcg`；翻译从
  `musicu` 歌词接口 `trans=1` 取，可能是 base64。很多外文歌本来就没有翻译，“点了没
  变化”先确认接口是否返回。
- 接口全未公开，字段缺失按可选处理，不要因为一个字段空就崩。

## 分页、线程与缓存

- 我喜欢/歌单 30 首/页，后台 `SourcePager` 持续加载到空页；API 边界有时返回 26 首，
  不能因为“少于 30”就停；只有空页才算 exhausted。
- 曾经有 600 首上限，已移除；实测 3758 首能完整加载。
- 第一页立即显示，其余后台追加；不要启动时同步扫全库。
- 深恢复（resume）在后台翻页找目标歌曲，找到前保持暂停，不要先播第一首。
- **prefetch 必须按值捕获/拷贝 `QqTrack`**。早期线程捕获 `tracks[1]` 引用，队列增长后
  vector 重新分配，线程读悬空引用，切 Tab/歌单直接崩。
- 后台线程持有 `this` 时，退出前 stop + join；`PageLoader`/`SourcePager` 都有 `stop`
  原子标志。
- 不要把 UI 状态（SDL_Texture、当前页指针）传给后台线程；后台只产出数据，主线程消费。
- 页面数据缓存 5 分钟（`kCacheRefreshMs`）；切回旧页先用缓存再静默刷新；提供手动
  「刷新」按钮。
- 封面/歌词纹理 LRU 上限 6 首，**当前歌曲永不淘汰**；淘汰循环跳过当前 key。
- 队列编辑（拖动、下一首、删除、排序、去重）立即写 `data/queue.tsv`；退出/30s 也存。
- 恢复信息写 `data/resume.txt`（来源、歌单、mid、位置）；启动恢复后停在“正在播放”页
  且保持暂停。
- 离线下载单任务 + 待下载队列；下载进度必须在主循环里轮询，不能塞进 `stopPager()` 的
  lambda——早期进度卡在 2% 就是轮询代码根本不执行。

## 双屏 UI

- 不要用“两个矩形 + 四个圆”拼圆角：叠加处 alpha 加倍，出现接缝/深色边。用
  `roundedMask()`：SDF + 4×4 超采样，按 `(w,h,rad,thickness)` 缓存白色 RGBA 纹理，
  绘制时 tint。
- 封面圆角在加载时做 alpha clip，不要每帧临时裁。
- 进度条、队列高亮、按钮、确认框统一胶囊半径（`h/2` 或明确 radius）。
- 任何 `SDL_DestroyTexture` 之后必须把指针置空；`notify()` 曾销毁 `brand_`/`trans_`
  却不置空，下一次绘制用已释放纹理，表现为暂停时一个绿色方块。
- 切歌/换源/切页时，先确认新纹理已创建，再释放旧纹理；不要在绘制中途释放正在用的纹理。
- TabBar：只有“正在播放”（tab 0）显示播放控制；资料库页不要出现进度条/播放键。
- “热歌榜”是 tab 5；曾误写成 `tab = 0`，点热歌榜跳回正在播放。
- 点击歌单/榜单卡片只加载、不自动播放；“全部播放”才清空队列并播。
- 进度条右缘、状态栏右缘、内容左右边距（76/976）按设计稿对齐；用户会逐像素看。
- 进度旋钮中心按半径 clamp，否则拖到两端越界。
- 长按队列行：拖动排序，松手弹操作菜单；两者要区分，避免拖动结束误触菜单。
- 上屏 360ms 溶解：旧帧渲染到 `SDL_TEXTUREACCESS_TARGET`，新帧正常画，再按 alpha
  盖旧帧；计时从新帧第一帧开始，避免封面/歌词加载慢把过渡吃掉。
- 电池图标 + 百分比、下载进度不能重叠；改右上角布局时一起看。
- 下屏 TabBar 命中区曾从 56px 加宽到 76px（连续 80px 纵向槽）；改布局保留足够 hit
  area，不要只按视觉尺寸算。
- 合盖时不要继续 60fps 画上屏；暂停渲染、10Hz、每 10s 心跳。开盖不要重建窗口/渲染器，
  只恢复背光 + 强制重绘。

## 发布与 Store

- `VERSION` 是唯一版本源，Makefile 变成 `-DQMUNANA_VERSION`，`store/VERSION` 必须一致。
- 发版同步：`VERSION`、`store/VERSION`、`CHANGELOG.md` / `CHANGELOG.zh-CN.md`、
  `README.md` / `README.zh-CN.md`、`ROADMAP*.md`、`store/catalog-entry.json`。
- 正常语义化版本，不要写“milestone”。
- Store 包布局：`Qmunana/{bin,assets,lib/mpv,lib/ass,lib/stubs,data,cache}` + 根
  `Qmunana.sh`；`launch.sh` 设 `QMUNANA_DATA`、`QQ_STATE_DIR`、`LD_LIBRARY_PATH`、
  `SDL_KMSDRM_FIRST`。
- `store/runtime/` 是从 Bilinana Store runtime 暂存的发布输入，**不提交**。
- `store/validate.sh` 检查必需文件、VERSION 一致、catalog 图标存在。
- 资产命名 `Qmunana-X.Y.Z-aarch64.zip`，tag `vX.Y.Z`；catalog 的
  `release.github/tag_prefix/asset` 依赖这个模式。
- `store/catalog-entry.json` 的 `id` 是 `qmunana`，安装路径
  `/storage/.config/rocknixds/qmunana`，保留 `data/`、`cache/`。
- Catalog 合并进 BananaOS 上游是维护者动作；合并后新版本只需新 tag + 资产。
- 未被明确要求时，不要 push `main`、不要打 tag、不要发 Release。

## 调试

```sh
./testbed/connect.sh <IP> 'uname -a'
make deploy HOST=<IP>
```

设备 IP 是 DHCP（历史上 .50 → .6 → .19 → .29 → .62），先扫描，不要写死。

日志：

```text
/data/qqtest/run.log       开发版应用日志
$QMUNANA_DATA/...          登录/cookie/二维码/resume/歌词/封面缓存
$QMUNANA_DATA/queue.tsv    队列快照
$QMUNANA_DATA/resume.txt   恢复点
$QQ_STATE_DIR/lid-restore  LidGuard 恢复 note
```

关键行：

```text
[top] TTF_Init: ...
[bottom] backlight ... power=0 brightness=...
[mpv] audio-only initialized (vo=null, ao=alsa)
[mpv] end-file reason=2
[lid] sleep off while playing (changed)
[render] lid closed: rendering paused (panel off)
[lid] closed: still playing (10s)
[amp] aw88166 ... start failed -> ao-reload
```

宿主机无头渲染：

```sh
./build/qmunana --shot shots/top.png --at 10
./build/qmunana --bottom-shot shots/bottom.png
./build/qmunana --queue-demo
./build/qmunana --osd-demo volume:62
```

`--shot`/`--demo`/`--bottom-shot` 会设 `SDL_VIDEODRIVER=dummy`。设备 UI 回归仍建议实机
截图。

功耗参考：开屏约 3.46W、合盖约 2.08W（`docs/power-test-2026-12-07.md`、
`power-test-lid-2026-12-07.md`）。怀疑耗电时复测 `current_avg` / `voltage_avg`。

## 已知限制

- QQ 接口未公开，可能变更/限流。
- 3000+ 首大歌库后台加载需要几十秒（第一页已可见，后面追加）。
- 深恢复要后台翻页找目标，找到前保持暂停。
- 热歌榜只取前 100 首，没有榜单分页。
- 真正重叠的交叉淡入淡出不可用：ALSA 独占。
- 翻译只在 QQ 返回翻译时显示，很多外文歌没有；不做罗马音。
- 红心写入、搜索、评论不在 1.2.0 范围。
- Store catalog 仍需上游一次性合并。
- 1GB RAM：封面/歌词缓存上限 6 首，别无限加缓存。
