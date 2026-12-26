# 项目文档导航

## 文档索引

- [项目说明](../README.md)（[English](../README.en.md)）：特性概览、构建安装、歌词源与常用操作
- [仓库开发约定](../AGENTS.md)：模块边界、开发红线与本地验证命令
- [提交消息规范](../commit-message-style.md)：提交格式、scope 白名单与用词约定
- [架构与设计说明](DESIGN.md)：系统架构、快照契约、歌词源策略、缓存结构与外观渲染规则
- [发版与打包说明](RELEASE.md)：更新日志规范、发版流程与 AUR 打包维护
- [更新日志](../CHANGELOG.md)：按版本整理的用户可见变更记录

## 分支与上游同步

| 名称 | 角色 |
| --- | --- |
| `origin` | [个人仓库](https://github.com/RunamiYachiyo0721/plasma-lyrics)，日常拉取与推送 |
| `upstream` | [原版上游](https://github.com/swim233/plasma-lyrics)，只拉取，禁止推送 |
| `yachiyo` | 默认主分支，跟踪 `origin/yachiyo` |
| `main` | 上游基线分支 |

### 合并原版上游

```sh
git fetch upstream main
git switch yachiyo
git merge upstream/main
```

解决冲突后执行完整编译、单测、`qmllint` 与翻译检查（见 [AGENTS.md](../AGENTS.md#构建与验证)），确认通过后再推送 `origin/yachiyo`。
