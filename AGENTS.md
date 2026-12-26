# 仓库开发约定

基于 [swim233/plasma-lyrics](https://github.com/swim233/plasma-lyrics) 维护的个人分支 `yachiyo`。开发与改动请先浏览 [docs/README.md](docs/README.md) 与 [docs/DESIGN.md](docs/DESIGN.md)。

## 目录与分层边界

- `core/`：纯逻辑层（歌词解析、匹配打分、时间轴、SQLite 缓存与配置模型），仅依赖 `QtCore` 与 `QtSql`，**禁止引入 `QtNetwork` 或 `QtDBus`**。
- `providers/`：歌词源实现（`mpris`、`local`、`netease`、`amll`、`qq`、`kugou`、`qishui`、`kuwo`、`petitlyrics`、`deezer`），全部固定编译。
- `daemon/`：后台服务 `plasma-lyricsd`，负责 MPRIS 监听、解析调度、D-Bus `Control` 控制接口与原子快照写入。
- `frontend/`：Plasma 6 小部件（`frontend/plasmoid/`）与原生 QML 模块（`frontend/qmlmodule/`）。部件实例保持快照只读消费者定位；用户操作经 D-Bus `Control` 交给守护进程（配置页写入 INI 与全局偏移除外）。
- `packaging/`、`systemd/`、`tools/`：Arch / Debian 打包配置、systemd 用户服务单元与 waylyrics 缓存导入工具。
- `docs/`：文档导航（[docs/README.md](docs/README.md)）、架构设计（[docs/DESIGN.md](docs/DESIGN.md)）与发版说明（[docs/RELEASE.md](docs/RELEASE.md)）。

## 关键实现红线

- **MPRIS 兼容性**：`plasma-browser-integration` 的 `mpris:trackid` 恒定且不发 `Seeked`，禁止用 `trackid` 替代元数据/媒体源指纹，也不得移除位置跳变检测。
- **KConfig XML 语法**：`frontend/plasmoid/package/contents/config/main.xml` 的注释内禁止出现 `--`，否则 `KConfigLoader` 会在首处静默截断，导致后续配置键全部丢失。
- **单测环境隔离**：
  - 所有 `add_test` 必须带 `ENVIRONMENT "LC_ALL=C.UTF-8"`（合并到已有列表），避免 Qt 告警写入本机 journal；`appstreamtest` 除外。
  - 调用 `QStandardPaths::setTestModeEnabled(true)` 的测试须附加 `HOME=${PLASMA_LYRICS_TEST_HOME}`，避免与本机配置冲突。
  - 模拟子进程崩溃一律使用 `SIGKILL`，禁止使用 `SIGSEGV` / `SIGABRT`，以免触发 `systemd-coredump`。

## 构建与验证

```sh
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

修改 QML、配置键或界面文案后，同步运行以下检查：

```sh
/usr/lib/qt6/bin/qmllint --bare -I build/bin -I /usr/lib/qt6/qml \
  --unqualified disable --max-warnings 0 \
  frontend/plasmoid/package/contents/config/config.qml \
  frontend/plasmoid/package/contents/ui/*.qml \
  frontend/plasmoid/package/contents/ui/config/*.qml
sh frontend/plasmoid/translations/check-message-coverage.sh
sh frontend/plasmoid/translations/check-pot-freshness.sh
```

> 必须使用 Qt 6 的 `/usr/lib/qt6/bin/qmllint` 并带 `--bare`，避免落入 Qt 5 的空转脚本或加载系统已安装的旧版 QML 模块。

## 提交与文档同步

- 提交消息遵循 [commit-message-style.md](commit-message-style.md)（`type(scope): 中文主题`，不加 `Co-Authored-By`）。
- 功能或行为变更同步更新 [docs/DESIGN.md](docs/DESIGN.md)、[README.md](README.md) / [README.en.md](README.en.md) 与 [CHANGELOG.md](CHANGELOG.md)；发版与打包流程见 [docs/RELEASE.md](docs/RELEASE.md)。
- 推送目标：`origin` 为个人分支仓库（默认分支 `yachiyo`），`upstream` 为原版上游（只拉取、禁止推送）。
