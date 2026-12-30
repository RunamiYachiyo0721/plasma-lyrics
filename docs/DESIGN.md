# 架构与设计说明

本文档说明 `plasma-lyrics`（`yachiyo` 分支）的整体架构、运行边界、数据契约、歌词源策略、缓存结构与外观渲染规则。

## 1. 系统架构

系统由后台守护进程与前端小部件组成，读取走整曲原子快照，控制操作走会话 D-Bus：

```text
会话 D-Bus (MPRIS)             MPRIS 歌词 / 本地 .lrc / 在线歌词源
        │                                       │
        ▼                                       ▼
┌──────────────────────────────────────────────────────────┐
│ plasma-lyricsd（C++20 / Qt 6，systemd --user 服务）       │
│ 监听 MPRIS → 去重与音乐识别 → 指纹 → 缓存/多源解析 → 写快照 │
└────────────────────────────┬─────────────────────────────┘
                             │ $XDG_RUNTIME_DIR/plasma-lyricsd/state.json
                             │（QSaveFile 原子替换 + 单调递增 seq）
             ┌───────────────┴───────────────┐
             ▼                               ▼
     桌面部件实例（Planar）            面板部件实例（Panel）
     各自持有 LyricSource             各自持有 LyricSource
     本地按锚点推进时间轴             本地按锚点推进时间轴
             └───────────────┬───────────────┘
                             ▼
      会话 D-Bus io.github.swim233.PlasmaLyrics.Control
      （单曲首选源、恢复自动、重新搜索、本曲偏移、刷新全局偏移）
```

### 目录结构

| 目录 | 职责与边界 |
| --- | --- |
| `core/` | 纯逻辑：LRC/YRC/QRC/KRC/TTML 解析、模拟逐字、时间轴计算、匹配打分、SQLite 存储（`LyricStore`）、覆盖读取（`LyricOverrideStore`）、配置辅助。**不依赖 `QtNetwork` / `QtDBus`** |
| `providers/` | 10 个固定编译的歌词源实现与共用 HTTP 辅助（`Provider` 接口） |
| `daemon/` | `plasma-lyricsd` 入口、配置读写、MPRIS 管理、解析编排（`Resolver`）、D-Bus `Control` 服务、快照写入（`SnapshotWriter`） |
| `frontend/qmlmodule/` | 原生 QML 模块 `io.github.swim233.lyrics`：`LyricSource`、自动隐藏状态机 `VisibilityPolicy`、字体目录 `FontCatalog`、粒子渲染 `WordParticleLayer`、配置桥接 `BackendConfig` / `GlobalConfig` |
| `frontend/plasmoid/` | Plasma 6 小部件 QML、KConfig schema（`main.xml`）、桌面/面板配置页与翻译目录 |
| `tools/import-waylyrics/` | 一次性导入 waylyrics 缓存的独立工具 `plasma-lyrics-import-waylyrics` |
| `packaging/`、`systemd/` | Arch AUR PKGBUILD 与检查脚本、systemd 用户服务与默认启用 preset |

### 数据契约与通信

- **整曲快照（`state.json`）**：守护进程每次切歌、拿到歌词、切换状态或偏移变化时原子写出整首歌词、播放锚点（`positionUs` + `CLOCK_MONOTONIC` 纳秒时间戳 `anchorMonotonicNs` + `rate`）与来源元信息。前端按单调时钟本地外推播放位置，并用单次 `Qt::PreciseTimer` 精确唤醒到下一行边界；仅在启用逐字或仍有粒子存活时由 QML `FrameAnimation` 逐帧拉取位置。
- **状态枚举（`lyric.state`）**：`ok`、`searching`、`not-found`、`no-lyric`（曲目匹配但源站无词）、`network-error`、`filtered`（非音乐媒体或无活跃播放器）。
- **控制接口（`io.github.swim233.PlasmaLyrics.Control`）**：右键菜单命令（`SetPreferredProvider`、`ClearPreferredProvider`、`Research`、`AdjustOffset`、`ResetOffset`）均校验当前指纹，避免切歌竞态；设置页通过 `AvailableProviders` 查询可用源，通过 `SetOffsetForTrack` / `RefreshGlobalOffset` 调整偏移并触发重发快照。
- **配置持久化分工**：
  - 部件外观与文本配置存在各自实例的 Plasma KConfig，桌面与面板互不干扰。
  - 守护进程配置存在 `~/.config/plasma-lyrics/plasma-lyricsd.ini`，由「歌词服务」与「诊断」页保存并重启服务生效。
  - 歌词缓存、单曲首选与偏移存在 `~/.local/share/plasma-lyrics/lyrics.db`。

## 2. 平台与环境约束

### MPRIS 播放源行为

- `plasma-browser-integration`（浏览器网易云/Apple Music 网页版）的 `mpris:trackid` 恒定不变且不发 `Seeked` 信号，因此换歌识别基于 `kde:mediaSrc` 或清洗后的标题/歌手/专辑指纹，进度拖动依靠定时轮询 `Position` 与跳变检测。
- 浏览器同时暴露 `chromium.instance<pid>` 与 `plasma-browser-integration` 时，通过 `kde:pid` 去重，避免把标签页标题当歌名搜索。
- `xesam:artist` 中的斜杠拼接字符串会在匹配前拆分清洗；非音乐标签页通过平台白名单（网易云、Apple Music）、URL 前缀与启发式规则过滤。
- `org.mpris.MediaPlayer2.kdeconnect.*` 默认在播放器黑名单中，可在设置页调整。

### Plasma 6 与 Qt 约束

- **桌面无法置顶**：桌面小部件位于普通窗口之下；若需全屏可见，可将部件放进面板并将面板设为「覆盖窗口」。
- **毛玻璃底板**：KWin 不对桌面窗口开启窗口级模糊；主题带 `blurred-*` 元素时由 `plasmashell` 负责绘制底板。静止显示时保持 `DefaultBackground` 交由 shell 绘制，仅在开启自动隐藏且处于淡入淡出/隐藏阶段时临时切换为部件自绘底板。
- **字体与文字渲染**：字族默认跟随 Plasma 字体，并经 `fontconfig` 列出各语言别名供搜索；字重按 CSS 规则吸附到字族实际存在的字面，不依赖合成粗体。歌词与曲目信息在 Qt 6.7+ 统一使用 `Text.CurveRendering`，避免连续出现 CJK 新字形导致距离场纹理膨胀。
- **QtDBus 阻塞调用**：`QDBus::Block` / `AutoDetect` 不会旋转 Qt 事件循环，因此 `MprisPlayer` 内的同步 D-Bus 读取不会在调用中途触发重入销毁。

## 3. 歌词源、解析与匹配

### 内置歌词源与默认顺序

所有 10 个源固定编译，默认顺序为：

`mpris → local → netease → amll → qq → kugou → qishui → kuwo → petitlyrics → deezer`

- **`mpris`（播放器直出）**：属于实时源（`isLiveSource() == true`），不写入 SQLite 缓存，也不受网络代理限制。优先解析播放器在 MPRIS `Metadata` 中附带的 `yunting:lyrics` 结构化 JSON（v1 格式，含逐字时间轴、译文、罗马音、和声标记 `background` 与 `songId`），缺失时回退解析 `xesam:asText`（支持增强 LRC `<mm:ss.xx>` 与普通/双语 LRC）。
- **`local`（本地文件）**：优先查找本地音频同级 `.lrc`，再递归扫描配置的歌词目录（按文件名与 `[ti:]`/`[ar:]`/`[al:]`/`[length:]` 匹配），支持同时间戳双语 LRC。
- **`netease`（网易云）**：搜索走明文 GET；歌词拉取走匿名 Windows 桌面 EAPI `/eapi/song/lyric/v1`，无需登录即可获取逐字 `yrc`、`ytlrc`、`yromalrc` 及常规 `lrc` / `tlyric` / `romalrc`。
- **`amll`（AMLL TTML DB）**：本地缓存元数据索引并按间隔刷新，命中后按需拉取 TTML 逐字歌词、翻译与 `x-bg` 和声行。
- **`qq` / `kugou` / `qishui` / `kuwo` / `petitlyrics` / `deezer`**：均支持匿名搜索与解析，其中 QQ（QRC）、酷狗（KRC）、汽水、酷我（LRCX）与 PetitLyrics 提供逐字时间轴。

### 逐字优先与回退规则

- 守护进程默认启用 `lyrics/preferWordByWord = true`（手动为当前歌曲指定首选源时禁用）。
- 当较高优先级的源仅返回行级歌词（`hasWords == false`）时，先即时发布该行级结果作为临时回退，同时继续沿后续源查找逐字歌词；若后续命中逐字歌词则无缝替换为逐字版本，否则保留行级结果。
- 搜索无候选、匹配不合格、网络/解析错误或空歌词会继续尝试下一个源；缺少译文不算失败。

### 文本清洗与过滤

- **同文译文去重**：MPRIS 结构化歌词、eLRC、LRC、YRC、QRC、KRC 在解析译文时，若译文与原文在折叠空白与忽略大小写后完全一致，丢弃该译文，避免纯中文行出现两行相同文字。
- **制作人员行过滤**：优先信任解析器标记的 `LyricLine::credit`（如网易云 JSON 制作信息行、QQ 标题与制作信息段）；其余带时间戳的开头行在前奏 30 秒内按 `^[^\s：:]{1,12}[：:]\s*.+$`（先折叠冒号两侧空白）连续过滤，遇到第一行不匹配即停止。
- **候选匹配**：清洗标题与艺人后按标题、艺人、专辑与时长打分；若标题带括号副标题/译名，还会尝试剥离括号后匹配，此时要求艺人相符且时长偏差在 2 秒内。

### `Provider` 核心接口

每个歌词源实现 `providers/provider.h` 中的 `Provider` 基类：

- `id()`、`isConfigured()`、`supportsSearch()`、`isLiveSource()`
- `matchPolicy()`（如 AMLL 保留版本后缀）
- `cacheVersion()` / `knownCacheVersion()`（驱动负缓存版本失效）
- `search()` / `searchPrepared()` 与 `fetch()`

## 4. 缓存、覆盖与配置存储

### SQLite 数据库（`~/.local/share/plasma-lyrics/lyrics.db`）

数据库放在 `~/.local/share` 而非 `~/.cache`，因为其中包含用户的不可再生数据（偏移与单曲偏好）：

| 表名 | 用途 |
| --- | --- |
| `lyric` | 规范化后的歌词正文、逐字标记与来源元数据，主键 `(provider, track_id)` |
| `fingerprint` / `provider_fingerprint` | 曲目指纹到各源 `track_id` 的映射与匹配得分 |
| `track_preference` | 用户手动指定的单曲首选源 |
| `provider_miss` | 按源隔离的负缓存（网络失败冷却 5 分钟，无匹配冷却 7 天，随 `cache_version` 失效） |
| `miss` | 旧版全局负缓存表，仅保留兼容，不再读取 |
| `offset` | 每首歌按 `(provider, track_id)` 保存的本曲偏移（毫秒，范围 ±10000 ms） |
| `setting` | 全局偏移开关/数值与一次性数据清理标记（如 `migration/qq-qrc-reparse-1`、`migration/netease-yrc-upgrade-1`） |

### 手动覆盖与 INI 空列表处理

- **手工覆盖**：在 `~/.local/share/plasma-lyrics/overrides/<provider>:<track-id>.lrc` 放入 `.lrc` 文件即可替换对应歌曲的缓存正文，不修改数据库。
- **INI 空列表伴生键**：`QSettings` 会将空 `QStringList` 序列化为 `@Invalid()`；因此 `players/blacklist`、`filter/musicUrlPrefixes`、`filter/platforms` 通过 `core/config/stringlistsetting.*` 使用 `*Empty` 伴生布尔键表达「用户显式清空」，避免与「未设置」混淆。`providers/order` 与 `providers/enabled` 写入时不产生 `@Invalid()`，留空时回退内置默认顺序。

## 5. 外观与渲染规则

- **亮暗两套外观**：桌面与面板各自维护亮/暗两套主题键（`ThemePolicy.js`、`AppearanceTheme.qml`），支持跟随 Plasma 外观样式自动切换，切换时颜色平滑过渡。
- **文字与逐字配色**：
  - 副歌词支持翻译、罗马音、罗马音与翻译同显或不显示，默认沿用主文字颜色的 68% 不透明度，可勾选启用独立颜色与独立字体。
  - 逐字歌词通过 `WordColorsEnabled`（默认关闭）控制：关闭时未唱 / 正在唱 / 已唱三档颜色按默认不透明度（`0x8c` / `0xe6` / `0xc4`）跟随主文字颜色，粒子默认跟随当前词颜色；开启后使用三档独立颜色。旧版已修改过逐字颜色的配置在迁移到版本 3 时自动开启该开关。
- **逐字动效与性能**：
  - 抬升采用绝对时间二阶阻尼弹簧（起唱 150 ms 到顶、回落 300 ms，停稳后归零），面板强制关闭抬升。
  - 粒子由 C++ 场景图节点 `WordParticleLayer` 单节点绘制（桌面为星芒、面板为光点），仅在启用且有可见粒子时保留渲染节点。
  - 整行描边使用 8 方向偏移副本；逐字模式改用 `Text.Outline` 控制换行重建开销。
  - 桌面行高渲染下限 125%，面板下限 100%；超长行支持 `fit` / `wrap` / `marquee`（逐字模式在 `wrap` 或缩到下限仍放不下时回退整行）。
- **对唱并行与和声显示**：
  - 时间轴计算保证主唱优先：`background` 和声行不会顶替正在演唱的主唱，仅在无主唱空档落入主位；待唱行预览默认跟随主唱序列。
  - 桌面模式在两句主唱存在真实时间重叠（>50 ms）时，将仍在唱的前序主唱连同其副歌词保留在当前句上方作为并行对唱行继续逐字推进；存在活跃和声行时在当前句下方以约 0.72× 字号与柔和不透明度展示独立逐字和声行；面板模式保持单行主唱优先不叠行。
  - 当桌面小组件高度不足以完整显示双行对唱及全部副歌词时，按桌面外观「对唱空间不足时」（`desktopDuetCompactOrder`，默认先隐藏罗马音、再隐藏翻译，可切换为先隐藏翻译、再隐藏罗马音）对双行整体分级隐去副歌词，避免主唱正文被裁切。
- **待唱行与防溢出布局**：
  - 桌面模式支持在当前行下方以 0.75× 缩放和模糊显示待唱行，并支持提前进场（`desktopLeadInMs`，默认 2000 ms，范围 0–5000 ms）。
  - 歌词区高度不足以同时容纳当前行块（含副歌词）与待唱行时，自动隐藏待唱行，避免待唱行掉出底板下沿；部件拉高后自动恢复显示。
  - `AnimatedLyric` 舞台同时裁切上沿（避开曲目信息）与下沿（贴合底板边界），确保待唱行与切行动画不会画到底板之外。
- **自动隐藏**：仅在服务可用、非暂停状态且处于停止或被过滤非音乐媒体超过缓冲时间后触发（桌面淡出、面板切换 `HiddenStatus`）；守护进程不可用或过期时永不隐藏，保证诊断提示可见。

## 6. 诊断与验证

### 离线匹配与日志

- `plasma-lyricsd --explain [--provider <id>] [--platform netease|apple] [--length-ms <ms>] "歌名" "歌手"`：离线打印解析链与各候选打分，不修改配置或缓存。
- `journalctl --user -u plasma-lyricsd.service -f`：查看守护进程日志，单次解析以 `#编号` 关联；在「诊断」设置页可开启 debug 级日志或文件日志（文件日志以追加写入、不做自动轮转）。
- 修改配置会以 `plasmalyrics.config` 分类记录旧值与新值（代理地址自动脱敏凭据）。

### 自动化验证

完整命令见 [AGENTS.md](../AGENTS.md#构建与验证)，覆盖：

- `core/`：各歌词格式解析、时间轴与提前进场、模拟逐字、匹配打分、SQLite 存储、代理与列表配置
- `providers/`：MPRIS 结构化/eLRC、本地源、网易云 EAPI、AMLL、QQ 与五个外部逐字源
- `daemon/`：私有 D-Bus 会话总线上的 MPRIS 发现与生命周期、解析编排、控制接口与快照往返
- `frontend/`：后端配置与全局偏移读写、状态快照消费（`LyricSource`），以及 Qt 6 `qmllint` 与翻译覆盖校验

## 7. 明确不做的事项

| 事项 | 说明 |
| --- | --- |
| 部件自绘窗口级毛玻璃 | KWin 桌面窗口不支持，静止态依赖 shell 主题底板 |
| 内置播放控制按钮 | 属于媒体控制小部件职责，本部件只负责歌词 |
| 上架 KDE Store | 依赖系统级 QML 模块与 systemd 用户服务，与纯 QML 包分发不兼容 |
| 运行时 `.so` 歌词源插件 | 维护稳定 ABI 成本远高于收益，全部歌词源固定编译 |
| 直接读取 waylyrics 运行时缓存 | 避免耦合外部格式，只提供一次性导入工具 |
| 日志文件自动轮转 | 日常排查走 systemd journal，文件日志仅作临时诊断 |
