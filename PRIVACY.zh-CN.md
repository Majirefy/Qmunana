# 隐私

Qmunana 是非官方 QQ 音乐客户端，与腾讯无隶属关系。

- 登录 Cookie（`data/qq-cookies.txt`）、登录响应、续播文件、封面/歌词缓存都保存在
  App 的 `data/` 与 `cache/` 目录；
- 没有遥测、分析或崩溃上传；
- 网络请求发往 QQ 音乐接口与 CDN，用于搜索/元数据、播放地址、歌词/封面和登录；
- 音频仅在线播放，Qmunana 不内置或再分发音乐文件；
- 删除 `data/qq-cookies.txt`（或使用“退出登录”）会清除本地 QQ 会话；
- Store 升级保留 `data/`、`cache/`；需要清除全部本地状态时删除这两个目录。
