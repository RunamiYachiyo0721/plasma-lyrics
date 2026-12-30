<div align="center">

# Plasma 6 桌面歌词

**面向 KDE Plasma 6 的原生同步歌词部件（C++20 · Qt 6 · Kirigami）**

基于 [swim233/plasma-lyrics](https://github.com/swim233/plasma-lyrics) 维护的个人增强分支（`yachiyo`）

[![Plasma](https://img.shields.io/badge/KDE_Plasma-6-1D99F3?style=flat-square&logo=kde&logoColor=white)](https://kde.org/plasma-desktop/)
[![Qt](https://img.shields.io/badge/Qt-6.6+-41CD52?style=flat-square&logo=qt&logoColor=white)](https://www.qt.io/)
[![C++](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=c%2B%2B&logoColor=white)](https://isocpp.org/)
[![License](https://img.shields.io/badge/License-GPL--2.0--only-blue?style=flat-square)](LICENSE)

[English](README.en.md) · [功能亮点](#功能亮点) · [构建与安装](#构建与安装) · [歌词源](#歌词源) · [文档导航](docs/README.md) · [更新日志](CHANGELOG.md)

</div>

## 功能亮点

- **桌面 + 面板双形态**：同一个 Plasma 6 部件，桌面与面板的外观和行为设置完全独立；面板设为「覆盖窗口」即可在全屏窗口旁保持可见
- **逐字动效、对唱与待唱行**：支持词级高亮、时间基弹簧抬升、发光、星芒/光点粒子与模拟逐字；支持主唱优先时间轴、桌面双行并行对唱（含可配置的紧凑分级隐藏顺序）与独立小字逐字和声行；桌面支持模糊待唱行与提前进场，高度不足时自动隐藏待唱行并裁切在底板内，不溢出到壁纸
- **亮暗双主题与统一配色**：亮/暗两套外观可随 Plasma 主题自动切换；副歌词支持翻译、罗马音或罗马音与翻译同显，并可独立设置字体与颜色；逐字颜色默认跟随文字颜色，也可单独配置三档颜色
- **多源逐字与优先策略**：内置 10 个歌词源，支持直读播放器通过 MPRIS 提供的结构化逐字歌词（如云听 `yunting:lyrics`）和增强 LRC，在线源支持网易云匿名 EAPI 逐字、AMLL、QQ音乐、酷狗、汽水、酷我、PetitLyrics 与 Deezer，并默认开启「优先逐字歌词」策略
- **精细控制与覆盖**：支持右键按曲目指定首选源、重新搜索、±0.5 s 本曲偏移与全局偏移叠加；同文译文自动去重；可放入 `.lrc` 文件手动覆盖任意歌曲

## 构建与安装

### 依赖

构建需要 CMake 3.24+、Ninja、C++20 编译器、Qt 6（≥ 6.6，含 Qt Declarative 与 SQLite 驱动）、KDE Frameworks 6（ECM、KI18n、Kirigami、KSvg、KDeclarative）、Plasma 6（`libplasma`）、`gettext`、`zlib` 与 `fontconfig`。

### 从源码编译并安装

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

可用 `-DBUILD_DAEMON=OFF`、`-DBUILD_PLASMOID=OFF`、`-DBUILD_IMPORT_WAYLYRICS=OFF` 关闭对应组件；所有歌词源固定编译，在设置页启停与排序。

### Arch Linux 本地打包

```sh
cd packaging/aur
makepkg -si
```

### 启用服务并添加部件

```sh
systemctl --user enable --now plasma-lyricsd.service
```

随后右键桌面或面板 →「添加或管理小部件…」→ 拖入 **「桌面歌词」** 即可。

## 常用操作

| 场景 | 操作方式 |
| --- | --- |
| 调整时间偏移 | 右键部件微调本曲 **±0.5 s**；「全局设置」可开启全局偏移并直接编辑本曲偏移 |
| 切换当前曲歌词源 | 右键部件选择自动或指定首选源；临时回退不会覆盖已保存的单曲偏好 |
| 强制重新搜索 | 右键部件 →「重新搜索歌词」，绕过现有缓存与负缓存 |
| 调整外观 | 右键部件 →「配置 桌面歌词…」，桌面与面板各自独立 |
| 手动覆盖歌词 | 将 `.lrc` 放到 `~/.local/share/plasma-lyrics/overrides/<provider>:<track-id>.lrc` |
| 导入 waylyrics 缓存 | `plasma-lyrics-import-waylyrics --source ~/.cache/waylyrics` |

## 歌词源

默认按顺序尝试，开启「优先逐字歌词」时若前列仅命中行级歌词会先展示并继续向后查找逐字歌词：

| 歌词源 | 逐字 | 译文 / 罗马音 | 说明 |
| --- | :---: | :---: | --- |
| `mpris`（播放器） | 支持 | 支持 | 优先读取 `yunting:lyrics` 结构化 JSON，其次读取 `xesam:asText`（含增强 LRC） |
| `local`（本地文件） | — | 双语 LRC | 先找音频同级 `.lrc`，再递归扫描歌词目录 |
| `netease`（网易云） | 支持 | 译文 / 罗马音 | 匿名桌面 EAPI `/eapi/song/lyric/v1` 获取 YRC 与常规 LRC |
| `amll`（AMLL TTML DB） | 支持 | 译文 | 缓存元数据索引后本地检索并按需拉取 TTML（索引数据采用 CC0） |
| `qq`（QQ音乐） | 支持 | 译文 / 罗马音 | QRC 解密解析 |
| `kugou`（酷狗音乐） | 支持 | 译文 / 罗马音 | KRC 解密解析 |
| `qishui`（汽水音乐） | 支持 | 译文 | 匿名检索并解析逐字结构 |
| `kuwo`（酷我音乐） | 支持 | — | LRCX 逐字歌词解析 |
| `petitlyrics` | 支持 | — | 日文曲库补充，支持逐字与行级歌词 |
| `deezer` | 支持 | — | 欧美曲库补充 |

所有在线源均可在「歌词服务」页调整顺序、开关或配置直连 / 系统代理 / 自定义 HTTP 与 SOCKS5 代理。

## 配置与数据路径

| 路径 | 用途 |
| --- | --- |
| `~/.config/plasma-lyrics/plasma-lyricsd.ini` | 守护进程配置（源顺序、平台过滤、代理、调试开关） |
| `~/.local/share/plasma-lyrics/lyrics.db` | 歌词缓存、单曲偏好、单曲偏移与全局偏移（SQLite） |
| `~/.local/share/plasma-lyrics/lyrics/` | 默认本地歌词搜索目录 |
| `~/.local/share/plasma-lyrics/overrides/` | 手动 `.lrc` 覆盖目录 |
| `$XDG_RUNTIME_DIR/plasma-lyricsd/state.json` | 守护进程发布的整曲歌词原子快照 |

## 诊断与文档

```sh
plasma-lyricsd --explain "歌名" "歌手"              # 离线复现歌词匹配过程
journalctl --user -u plasma-lyricsd.service -f     # 查看守护进程实时日志
```

更完整的架构说明、数据契约、开发验证命令与发版流程见 [文档导航](docs/README.md)。

## 许可证

基于 [swim233/plasma-lyrics](https://github.com/swim233/plasma-lyrics) 修改，采用 [GPL-2.0-only](LICENSE) 许可。
