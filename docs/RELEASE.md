# 发版与打包说明

本文记录 `CHANGELOG.md` 写法、版本发布步骤与 Arch Linux AUR 打包要点。

## 1. 更新日志规范

- 文件位于根目录 [CHANGELOG.md](../CHANGELOG.md)，仅维护简体中文，未发布改动写在顶部 `## 未发布` 下。
- 面向最终用户描述可见变化，省略纯内部重构、测试与实现细节；代码项、路径、配置键用反引号，界面名称用「」。
- 分类顺序固定为：`Breaking Changes` → `Added` → `Changed` → `Fixed` → `Removed` → `Security`（空分类省略）；Breaking Changes 须附 `**迁移**：` 说明。
- 版本标题固定为 `## v<x.y.z> - <YYYY-MM-DD>`（与 Git tag 一致，CI 的 `.github/workflows/release.yml` 按此标题提取 Release 正文）；历史版本 `v0.1.0`–`v0.2.0` 保持原文不动。

## 2. 切版本步骤

1. **整理发布提交**：
   - 将 `CHANGELOG.md` 中的 `## 未发布` 改为 `## v<x.y.z> - <当天日期>`，末尾附完整变更对比链接，并在上方新建空的 `## 未发布`。
   - 同步更新 `CMakeLists.txt` 的 `project(VERSION)` 与 `frontend/plasmoid/package/metadata.json` 的 `Version`（两者不一致时构建会直接报错）。
   - 使用固定格式提交：
     ```text
     chore(构建): 发布 <x.y.z>

     版本号与 metadata.json 同步为 <x.y.z>，未发布段落归入 v<x.y.z>。
     ```
2. **推送并打标签**：
   - 先推送目标分支，确认 CI 全绿后再对同一提交打附注标签：`git tag -a v<x.y.z> -m v<x.y.z>` 并推送标签。
3. **核对 Release 草稿**：
   - 确认草稿正文与 `CHANGELOG.md` 提取内容一致，所有构建产物与 `SHA256SUMS` 校验通过后再正式发布。

## 3. Arch Linux 打包说明

- `packaging/aur/PKGBUILD`（`-git` 包）是唯一手工维护的配方；发布版的源码包与二进制包配方由 `packaging/aur/generate.sh` 从它派生，改动依赖只改 `packaging/aur/PKGBUILD`。
- 本地安装或调试 `yachiyo` 分支可直接用本地仓库构建，或在 `packaging/aur/` 下执行 `makepkg -si`。
- 校验构建产物依赖时，对生成的 `.pkg.tar.*` 运行 `packaging/aur/namcap-check.sh`（不要对 PKGBUILD 运行，后者不含 ELF 链接信息）。
- 推送上游 AUR 包前，须在临时副本中验证 `makepkg --verifysource` / `makepkg --printsrcinfo > .SRCINFO`，避免将源码包或构建目录混入 AUR 仓库。
