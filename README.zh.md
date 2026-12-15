# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

面向 Linux 的原生 C++20 / Qt6 / Vulkan 帧生成（**LSFG 3.1**）与超分辨率缩放应用。直接从本地 `Lossless.dll` 加载原生 SPIR-V 计算着色器，在 Wayland 和 X11 上为游戏、视频和电影提供流畅的帧生成体验。

> 非官方社区项目。本仓库不包含任何专有 DLL 文件，请提供您自己在 Steam 购买的 `Lossless.dll`。

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="配置文件">
  <img src="docs/screenshot-settings.png" width="32%" alt="设置与关于">
  <img src="docs/screenshot-manual.png" width="32%" alt="使用手册">
</p>

## 功能特性

- **原生 LSFG 3.1 Vulkan 计算引擎**：支持 FP16 加速、静态描述符图与磁盘管道缓存
- **免选窗缩放**：点击**缩放**（5 秒倒计时）或全局快捷键 **`Ctrl+Alt+S`** 立即开关
- **内置预设配置**：Default、Film (24 FPS)、Video (YouTube) 与 Oyun (Performans)
- **支持 9 种界面语言**，提供 `.deb`、`.rpm` 与 `AppImage` 安装包

## 安装

从 [Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) 页面下载安装包，或从源码编译：

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

## 开发者

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## 许可证

MIT，详见 [`LICENSE`](LICENSE)。
