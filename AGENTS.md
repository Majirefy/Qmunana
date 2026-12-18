# AGENTS.md — 给下一个接手 Qmunana 的 Agent

> 这不是用户文档，而是一份**工程踩坑记录**：Qmunana 从 0.1.0 到 1.2.0 的开发、实机适配、
> QQ 登录/接口调试和双屏 UI 打磨中，真正花过时间的问题、错误日志和修法。
>
> 基线：Anbernic RG DS Plus（双 1024×768 DSI 屏）/ RG DS（双 640×480 面板，逻辑 1024×768 经
> `SDL_RenderSetLogicalSize` 缩放）/ BananaOS 0.6.0 / kernel `7.2.7-banana`。
> 当前版本：`1.2.1`（`main`）。先读 [`README.md`](README.md)、
> [`docs/architecture.md`](docs/architecture.md)、[`docs/bananaos.md`](docs/bananaos.md)。

---

## 0. 先建立三个预期

1. **设备是唯一真相。** 宿主机 `make` 通过不代表设备能跑；双屏 SDL/KMSDRM、libmpv
   ALSA、触摸、合盖都必须在掌机上验。
2. **这个项目对像素很敏感。** 用户会按 1px 检查边距、圆角、基线、间距。改 UI 必须出截图，
   不要只凭代码判断“应该对齐了”。
3. **API 是非官方的。** QQ 接口会变、会限流、会因账号/地区不同而不同。所有失败都要能
   降级，不要把“我这边能取到”当成稳定契约。

---

## 1. 平台契约

### 1.1 双屏 SDL2 KMSDRM

- 两个独立窗口，**display 0 = 上屏 DSI-2**，**display 1 = 下屏 DSI-1**（位于 `(1024,0)`）。
- `store/launch.sh` 设置 `SDL_KMSDRM_FIRST=DSI-2`，保证 display 0 是上屏；没有这个环境
  变量时，显示器枚举顺序可能反过来。
- 上屏 60fps；下屏只在 `cur/playing/mode/tab` 变化或每 250ms（4Hz）重绘一次。不要为了
  “更流畅”把下屏也拉到 60fps，功耗和 CPU 都不划算。
- 应用必须从菜单/Port 启动：`banana-ui` 持有 DRM master，启动应用时才释放。SSH 里直接跑
  会拿不到显示。
- 新增/修改 Ports 入口后，菜单可能不刷新。重启 `banana-ui`，或写
  `/run/banana/launch`：

  ```sh
  printf '%s\n' /data/roms/ports/Qmunana.sh > /run/banana/launch
  ```

- 退出时 SDL 打印 `ERROR: Could not restore CRTC` 是常见噪音，菜单通常仍能在 300ms 左右
  回来；不要把它当成崩溃根因。

### 1.2 下屏背光

BananaOS 启动 Port 时会把下屏背光写成 `bl_power=4`（关闭），下屏 idle timer 之后也可能
再关。表现是“上屏正常、下屏全黑”，很容易误判成渲染坏了。

- 背光路径从 `/run/banana/backlight-bottom` 读，通常是
  `/sys/class/backlight/backlight1`；
- `ensureBottomBacklight()` 会写 `bl_power=0`，并记住/恢复亮度；
- 应用运行期间每 1s 重新 assert 一次（合盖时不要 assert）；
- 开盖恢复时**不要销毁再重建下屏窗口**：SDL KMSDRM 在 destroy/create 后会拒绝第二个
  renderer。正确做法是保留窗口，强制重绘一帧，并重新打开背光。

### 1.3 合盖 / LidGuard

BananaOS 的 `bananad` 在合盖时会 suspend，配置在 `/data/banana/bananad.conf` 的
`lid_sleep = yes`。Qmunana 在播放时把它临时改成 `no`，让合盖只关屏、不断音频。

关键实现（`src/lid_guard.cpp`）：

- 改之前把原行/文件状态写进 `$QQ_STATE_DIR/lid-restore`，再持久化写 `data.conf`；
- 停止播放、退出、开盖恢复时按 note 还原，不能把用户自己写的配置覆盖掉；
- 崩溃/断电会留下 note：下次启动 `recover()` 或 `--lid-restore-only` 必须能还原；
- 应用退出路径要保证 note 被处理，**绝不能把 `lid_sleep` 永久留在 `no`**；
- 合盖时暂停上屏渲染，主循环降到 10Hz；每 10s 打一条 `[lid] closed: still playing`，
  开盖强制重绘；
- `--force-lid-closed`、`--lid-cycle` 可在宿主机验证渲染暂停，但真正的合盖/开盖必须实机测；
- `--lid-selftest` 用临时目录跑配置改写/恢复的纯逻辑测试。

LidGuard 的 note 格式和恢复规则是纯函数，可以脱离设备测试；但“合盖后是否真的保持播放、
开盖是否真的恢复背光”只能实机验。

### 1.4 音频与功放

- 设备只有 ALSA，没有 PulseAudio/Wayland；音频输出是独占的 `hw:1`（经 `banana_eq` 到
  aw88166）。所以**不能同时开两个播放器做交叉淡入淡出**——第二个会
  `Device or resource busy`。
- libmpv 配置：`vo=null`、`ao=alsa`、`audio-stream-silence=yes`；只做音频，不要建视频
  output。
- 音量走 `/usr/libexec/banana/volume get/set`，不要 `amixer Master`。
- `AmpWatch` 读 `/dev/kmsg`，匹配 `aw88166 ... device start failed ... retry = 4` 后发
  `ao-reload`。这是硬件/驱动偶发失败，不是 mpv 的 bug；不要因此重建播放器。
- `end-file reason=2` 是 `loadfile` 替换当前文件产生的 STOP，**不是**播完；只有
  `MPV_END_FILE_REASON_EOF` 才能标记播放结束/自动下一首。早期把 STOP 当 EOF，会导致
  切歌时误暂停。

### 1.5 输入

- 手柄走 `retrogame_joypad`，键码：A=305、B=304、X=307、Y=308、L1=310、R1=311、
  L2=312、R2=313、SELECT=314、START=315、MODE=316。和 Linux 习惯的 A/B 相反，别改错。
- 下屏触摸是 Goodix evdev，坐标 0..1023 / 0..767。
- `VOL±` 由系统处理并显示系统 OSD，应用只轮询音量值更新界面。
- 下屏 TabBar 的命中区曾从 56px 加宽到 76px（连续 80px 纵向槽），因为图标本身太小，
  手指点不中。改布局时保留足够的 hit area，不要只按视觉尺寸算。

---

## 2. 构建与部署

### 2.1 命令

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

- 工具链：Zig 0.17.1，target `aarch64-linux-gnu.2.41`；
- `build/mpvdev/libmpv.so` 是指向 `store/runtime/mpv/lib/libmpv.so.2` 的符号链接，后者
  不提交；没有 `store/runtime` 时先按 `store/README.md` 从 Bilinana 的 Store runtime
  复制；
- Store 二进制用 `$ORIGIN/../lib/{mpv,ass,stubs}` 的 rpath，不能带
  `/data/bili-test/...` 这种开发机路径。

### 2.2 部署的坑

- 覆盖正在运行的二进制会 `Text file busy`：先停应用，或传到 `newbin` 再 `mv`；
- 停应用用 `killall qmunana-aarch64` / `pkill -x qmunana-aarch64`，**不要用
  `pkill -f`**：模式会匹配到 SSH 命令行本身，把当前 shell 杀掉；
- 设备没有 sftp-server 时，用 `tar -C ... -cf - ... | ssh 'tar -xf -'` 或
  `scp -O`；
- `make deploy` 写的是开发 Ports 入口，Store 包用 `store/launch.sh`，两者不要混。

### 2.3 初始化顺序

`TTF_Init()` 必须先于下屏窗口/渲染器创建。早期下屏字体全空，就是因为 bottom 初始化在
`top.init()` 之前。现在 `main.cpp` 在 `top.init()` 之后才 `make_unique<BottomScreen>()`。

---

## 3. QQ 登录与接口

### 3.1 扫码登录链路

```text
ptqrshow (拿 qrsig)
  -> ptqrlogin 轮询（ptqrtoken = hash33(qrsig)）
  -> code 66 未扫码 / 67 已扫码待确认 / 65 过期 / 0 成功
  -> check_sig (uin + ptsigx)
  -> graph.qq.com/oauth2.0/authorize (client_id = pt_3rd_aid)
  -> QQConnectLogin.LoginServer/QQLogin (code)
  -> 写 cookie jar / 会话
```

已踩过的坑：

- **code 67 不是过期**，是“认证中”；把它当过期会让用户刚扫码就看到失败；
- **二维码文件必须每次用新路径**。TopScreen 按路径缓存纹理；如果 worker 反复覆盖同一个
  `qq-qr.png`，界面会一直显示上一张码，扫了没反应。现在用
  `qq-qr-<milliseconds>.png`；
- `check_sig` 后要拿 `p_skey`，没有就是链路没走完，不要继续假装登录成功；
- 登录/刷新成功后要同时更新内存里的 `musickey` 和 cookie jar，否则下一次 vkey 还是旧 key；
- 启动时如果已有会话，先 `refreshSession()`；vkey 失败时再刷新一次并重试；
- **不要把 cookie、musickey、qrsig、二维码内容打进日志或提交**。

### 3.2 接口/音质

- vkey：`M800`（320K）/`M500`（128K）/`C400`（AAC）。匿名账号取高音质会返回
  `104003`，这是权限问题，不是接口坏了；
- 搜索接口会限流（`2001`），不要高频重试；
- 无损 QMC/mflac 不在范围内；
- 封面 `T002R500x500M000{albummid}.jpg`，歌词 `fcg_query_lyric_new.fcg`；
- 翻译从 `musicu` 歌词接口 `trans=1` 取，可能是 base64；很多外文歌本来就没有翻译，
  “点了没变化”先确认接口是否返回，不要先怀疑开关；
- 接口全部是未公开的，字段缺失要按可选处理，不要因为一个字段空就崩。

---

## 4. 数据、分页与线程

### 4.1 后台分页

- 我喜欢/歌单按 30 首/页，后台 `SourcePager` 持续加载到空页；API 在边界有时返回 26 首，
  不能因为“少于 30”就停止；只有空页才算 exhausted；
- 曾经有 600 首上限，已移除；实测 3758 首能完整加载；
- 第一页要立即显示，其余后台追加；不要启动时同步扫全库，会卡住 UI；
- 深恢复（resume）在后台翻页找目标歌曲，找到前保持暂停，不要先播第一首。

### 4.2 线程生命周期

- **prefetch 必须按值捕获/拷贝 `QqTrack`**。早期线程捕获了 `tracks[1]` 的引用，队列增长
  后 vector 重新分配，线程读到悬空引用，切 Tab/歌单直接崩；
- 任何后台线程持有 `this` 时，退出前要 stop + join；`PageLoader`/`SourcePager` 都有
  `stop` 原子标志；
- 不要把 UI 状态（SDL_Texture、当前页指针）传给后台线程；后台只产出数据，主线程消费。

### 4.3 缓存/持久化

- 页面数据缓存 5 分钟（`kCacheRefreshMs`），切回旧页先用缓存，再静默刷新；提供手动
  「刷新」按钮，因为用户在手机上改了收藏/歌单时需要立刻看到；
- 封面/歌词纹理 LRU 上限 6 首，**当前歌曲永不淘汰**；当前 key 在淘汰循环里要跳过；
- 队列编辑（拖动、下一首、删除、排序、去重）立即写 `data/queue.tsv`，退出/30s 也会存；
- 恢复信息写 `data/resume.txt`（来源、歌单、mid、位置），启动恢复后停在“正在播放”页且
  保持暂停；
- 离线下载单任务 + 待下载队列；下载进度必须在主循环里轮询，不能塞进
  `stopPager()` 的 lambda 里——早期进度卡在 2% 就是因为轮询代码根本不会执行。

---

## 5. 双屏 UI 的坑

### 5.1 圆角与抗锯齿

- 不要用“两个矩形 + 四个圆”拼圆角：叠加处 alpha 会加倍，出现接缝/深色边；
- 现在用 `roundedMask()`：SDF + 4×4 超采样，按 `(w,h,rad,thickness)` 缓存白色 RGBA
  纹理，绘制时 tint。这样圆角和描边都干净，也不会每帧重算；
- 封面圆角在加载时做 alpha clip，不要每帧临时裁；
- 进度条、队列高亮、按钮、确认框统一用胶囊半径（`h/2` 或明确 radius），不要混用。

### 5.2 纹理生命周期

- 任何 `SDL_DestroyTexture` 之后必须把指针置空；`notify()` 曾销毁 `brand_`/`trans_` 却
  不置空，下一次绘制用已释放纹理，表现为暂停时一个绿色方块；
- 切歌/换源/切页时，先确认新纹理已创建，再释放旧纹理；不要在绘制中途释放正在用的纹理。

### 5.3 布局/交互

- TabBar：只有“正在播放”（tab 0）显示播放控制；资料库页不要出现进度条/播放键；
- “热歌榜”是 tab 5；曾误写成 `tab = 0`，点热歌榜跳回正在播放；
- 点击歌单/榜单卡片只加载、不自动播放；“全部播放”才清空队列并播；
- 进度条右缘、状态栏右缘、内容左右边距（76/976）要按设计稿对齐；用户会逐像素看；
- 进度旋钮中心要按半径 clamp，否则拖到两端会越界；
- 长按队列行：拖动排序，松手弹操作菜单；两者要区分，避免拖动结束误触菜单；
- 上屏 360ms 溶解：旧帧渲染到 `SDL_TEXTUREACCESS_TARGET`，新帧正常画，再把旧帧按 alpha
  盖上去；计时从新帧第一帧开始，避免封面/歌词加载慢把过渡吃掉；
- 电池图标 + 百分比、下载进度不能重叠；改右上角布局时一起看。

### 5.4 合盖渲染暂停

- 合盖时不要继续 60fps 画上屏；暂停渲染、10Hz 循环、每 10s 心跳；
- 开盖时不要重建窗口/渲染器（见 §1.2），只恢复背光 + 强制重绘；
- 合盖期间音频继续，日志仍应有 `[lid] closed: still playing`。

---

## 6. 发布与 Store

### 6.1 版本

- `VERSION` 是唯一版本源；Makefile 把它变成 `-DQMUNANA_VERSION`；`store/VERSION` 必须
  一致；
- 发版同时更新：`VERSION`、`store/VERSION`、`CHANGELOG.md` / `CHANGELOG.zh-CN.md`、
  `README.md` / `README.zh-CN.md`、`ROADMAP*.md`、`store/catalog-entry.json`；
- 版本用正常语义化版本，不要写“milestone”。

### 6.2 打包

- Store 包布局：`Qmunana/{bin,assets,lib/mpv,lib/ass,lib/stubs,data,cache}` + 根
  `Qmunana.sh`；`launch.sh` 设置 `QMUNANA_DATA`、`QQ_STATE_DIR`、`LD_LIBRARY_PATH`、
  `SDL_KMSDRM_FIRST`；
- `store/runtime/` 是从 Bilinana 的 Store runtime 暂存的发布输入，**不提交**；
- 包校验用 `store/validate.sh`：检查必需文件、VERSION 一致、catalog 图标存在；
- 发布资产命名 `Qmunana-X.Y.Z-aarch64.zip`，tag `vX.Y.Z`；catalog 的
  `release.github/tag_prefix/asset` 依赖这个模式。

### 6.3 Catalog

- `store/catalog-entry.json` 的 `id` 是 `qmunana`，安装路径
  `/storage/.config/rocknixds/qmunana`，保留 `data/`、`cache/`；
- catalog 需要一次性合并进 BananaOS 上游 catalog；本仓库的 `store/catalog-entry.json`
  和 `store/apps/qmunana/*` 已准备好，合并是上游维护者的动作；
- 合并后，新版本只要新 tag + 资产即可出现在 Store，不需要再改 catalog（除非元数据变）；
- 未被明确要求时，不要 push 到 `main`、不要打 tag、不要发 Release；这个项目的历史约定是
  “用户说发布才发布”。

---

## 7. 设备调试工具箱

### 7.1 连接/部署

```sh
./testbed/connect.sh <IP> 'uname -a'
make deploy HOST=<IP>
```

设备 IP 是 DHCP，会变（历史上 .50 → .6 → .19 → .29 → .62）；先 ping/扫描，不要写死。
部署用 tar over ssh，见 Makefile 的 `deploy` target。

### 7.2 日志

```text
/data/qqtest/run.log     开发版应用日志
$QMUNANA_DATA/...        登录/cookie/二维码/resume/歌词/封面缓存
$QMUNANA_DATA/queue.tsv  队列快照
$QMUNANA_DATA/resume.txt 恢复点
$QQ_STATE_DIR/lid-restore LidGuard 的恢复 note
```

常见日志：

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

### 7.3 截图/无头

```sh
./build/qmunana --shot shots/top.png --at 10
./build/qmunana --bottom-shot shots/bottom.png
./build/qmunana --queue-demo
./build/qmunana --osd-demo volume:62
```

`--shot`/`--demo`/`--bottom-shot` 会设 `SDL_VIDEODRIVER=dummy`，宿主机可以渲染。设备上
的 UI 回归仍建议实机截图。

### 7.4 功耗/温度

工作区 `docs/power-test-2026-12-07.md` 和 `power-test-lid-2026-12-07.md` 有开屏/合盖的
实测：开屏约 3.46W、合盖约 2.08W。改渲染/轮询策略后怀疑耗电，复测 `current_avg` 和
`voltage_avg`，不要凭感觉。

---

## 8. 已知限制（不要再花时间“发现”）

- QQ 接口未公开，可能变更/限流；
- 3000+ 首的大歌库后台加载需要几十秒（第一页已可见，后面追加）；
- 深恢复要后台翻页找目标，找到前保持暂停；
- 热歌榜只取前 100 首，没有榜单分页；
- 真正重叠的交叉淡入淡出不可用：ALSA 独占；
- 翻译只在 QQ 返回翻译时显示，很多外文歌没有；不做罗马音；
- 红心写入、搜索、评论不在 1.2.0 范围；
- Store catalog 仍需上游一次性合并；
- 1GB RAM：封面/歌词缓存上限 6 首，别无限加缓存。

---

## 9. 提交前的检查清单

- [ ] `git status` 干净；没有提交 `build/`、`dist/`、`store/runtime/`、`data/`。
- [ ] 宿主机 `make` 通过；设备 `make device` + `make deploy` 通过。
- [ ] 双屏都亮（下屏黑先查背光，不要先查渲染）。
- [ ] 登录：QR 每次是新码；code 67 显示“已扫码待确认”；会话刷新成功。
- [ ] 音频：libmpv 起播、切歌不误暂停、合盖不断音、AmpWatch 不炸。
- [ ] 队列/恢复：编辑后重启仍在；resume 回到正确歌曲/位置。
- [ ] UI：至少一张设备截图；圆角、边距、TabBar 命中区无回归。
- [ ] 没有把 cookie/musickey/qrsig/二维码内容打进日志或提交。
- [ ] 没有被明确要求时，不 push 到 `main`、不打 tag、不发 Release。
