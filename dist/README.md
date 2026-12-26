# Weqi 可分发目录

本目录包含打包脚本与桌面入口/图标。脚本会先从项目根目录 CMake 构建
**Weqi** 并同步根目录 `ai_adapter/`，再生成 `.deb`（Linux）、`.rpm`（Linux）、
`.exe`（Windows）、`.AppImage`（Linux）等安装包。

可通过环境变量 `WEQI_BINARY` 指定已编译的二进制、`WEQI_BUILD_DIR` 指定构建目录。

## 目录结构

```
dist/
├── package-deb.sh        # 打包 .deb（Linux）
├── package-rpm.sh        # 打包 .rpm（Linux，Fedora/RHEL/openSUSE）
├── weqi.spec             # RPM spec 文件
├── package-exe.sh        # 打包 .exe（Windows，需在 Windows 上运行）
├── package-appimage.sh   # 打包 .AppImage（Linux，任意发行版）
├── weqi.desktop          # AppImage 桌面入口
├── weqi.png              # AppImage 图标（512×512）
└── README.md
```

## 运行依赖

- **Linux**: Qt 6（≥ 6.2，Widgets + Network 模块）、Python 3
- **Windows**: Qt 6（≥ 6.2，Widgets + Network 模块）、Python 3

> 二进制链接的是系统 Qt6 共享库，未静态打包。打包安装包时需一并带上
> Qt 运行库（见下方各平台说明）。

## 二进制如何找到 AI 适配器

`Weqi` 启动时会按以下顺序查找 `ai_adapter/main.py`：

1. `<可执行文件目录>/ai_adapter/main.py`
2. `<可执行文件目录>/../ai_adapter/main.py`
3. `<可执行文件目录>/../../ai_adapter/main.py`
4. `/usr/share/weqi/ai_adapter/main.py`（Linux 打包安装时）

因此开发构建时 `build/Weqi` 与根目录 `ai_adapter/` 平级即可正常工作；
RPM/deb 安装到 `/usr/bin/weqi` 时，适配器位于 `/usr/share/weqi/ai_adapter/` 也能被找到。

## 打包 .deb（Linux）

```bash
./package-deb.sh
```

脚本会生成 `weqi_0.1.0_amd64.deb`，安装到 `/usr/bin/weqi` 与
`/usr/share/weqi/`。安装后运行 `weqi` 即可。

## 打包 .rpm（Linux）

```bash
./package-rpm.sh
```

脚本会生成 `weqi-0.1.0-1.fc44.x86_64.rpm`（需已安装 `rpm-build`）。
安装到 `/usr/bin/weqi` 与 `/usr/share/weqi/`。安装后运行 `weqi` 即可。

## 打包 .exe（Windows）

在 Windows 上执行：

```bash
./package-exe.sh
```

脚本使用 `windeployqt` 收集 Qt 运行库，并生成 `Weqi.exe` 与
`ai_adapter/` 到 `weqi-win/` 目录，可直接分发或进一步用
Inno Setup / NSIS 打成安装包。

## 打包 .AppImage（Linux）

```bash
./package-appimage.sh
```

脚本使用 `linuxdeploy` + `linuxdeploy-plugin-qt` 收集 Qt 运行库并生成
`Weqi-0.1.0-x86_64.AppImage`（单文件，无需安装，任意发行版可直接运行）。
首次运行会自动下载 linuxdeploy 工具到 `~/.cache/weqi-appimage/`。

> **已知问题与修复**：linuxdeploy 用 patchelf 给库加 `RUNPATH=$ORIGIN` 时，
> 会把 `.init` 段从 `0x2cc` 移到别处，但不更新动态段里的 `DT_INIT` 标签，
> 导致动态链接器跳转到零填充内存 → 启动即 SIGSEGV（Wayland 会话下尤为明显）。
> 脚本在打包前会用系统原始版本替换所有 `DT_INIT` 与 `.init` 段地址不一致的
> 库/插件，因此生成的 AppImage 在 Wayland 与 X11 下均可正常运行。

## 数据存储

程序数据（设置、配置、战绩、历史、存档）保存在系统用户数据目录：

- Linux: `~/.local/share/Weqi/`
- Windows: `%APPDATA%/Weqi/`

AI 提供商的 API Key 仅保存在该目录的 `config/ai_providers.json`，不会写入项目。
