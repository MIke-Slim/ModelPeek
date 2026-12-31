# AGENTS.md — ModelPeek 仓库协作与迁移说明

本文件供 ChatGPT / Codex 及其他 AI 协作者在操作 `MIke-Slim/ModelPeek` 仓库时参考。

## 1. 官方网站迁移声明

- ModelPeek 官方网站已从旧地址 `https://modelpeek.mythickoala2.chatgpt.site` 迁移至 Cloudflare 托管域名 **`https://modelpeek.ccwu.cc`**。
- 官网静态源码位于仓库 **`website/`** 目录，已通过 Cloudflare Pages（`modelpeek-site`）关联 GitHub `main` 分支实现自动同步部署（安装包下载按钮直连 GitHub Releases，不将 `.exe`/`.zip` 提交进 Git）。
- GitHub 源码仓库：`https://github.com/MIke-Slim/ModelPeek`。
- 后续所有文档、README、发布说明与网页链接请统一使用 **`https://modelpeek.ccwu.cc`**，不再引用旧的 `chatgpt.site` 域名。

## 2. 构建产物管理规范（`dist/` 已取消跟踪）

- `dist/` 下的编译产物（`.dll` / `.exe`）、同步副本（`dist/viewer/`、`dist/cad_processor.py`）以及嵌入式 Python 运行时（`dist/python/`）已从 Git 取消跟踪（仅保留 `dist/install.bat` 与 `dist/uninstall.bat`）。
- 修改代码请仅在 `src/`、`scripts/`、`tests/`、`manifests/` 中进行，并通过 `scripts/build.ps1`（纯编译可加 `-NoRegister`）与 `scripts/package_release.ps1` 在本地或 CI 生成产物，安装包通过 GitHub Releases 分发。
- 不要再将 `.dll`、`.exe`、`.zip`、`dist/viewer/` 或 `dist/python/` 提交进 Git 仓库。

## 3. 协作注意事项

- 保留 `src/viewer/libs/3MFLoader.js` 中的 Production Extension 修复，避免无故回退。
- 不要修改或接管 `.xlsx`、`.docx`、`.dwg` 等非 ModelPeek 支持的系统文件关联。
- 不要在仓库中提交个人视频制作素材包（`website/assets/alipay.jpg` 为用户指定保留的官网收款码，请勿删除）。
