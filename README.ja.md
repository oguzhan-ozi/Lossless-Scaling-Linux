# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

Linux 向けネイティブ C++20 / Qt6 / Vulkan フレーム生成（**LSFG 3.1**）およびアップスケーリングアプリです。ローカルの `Lossless.dll` からネイティブ SPIR-V コンピュートシェーダーを直接読み込み、Wayland / X11 上でゲームや動画を滑らかに表示します。

> 非公式コミュニティプロジェクトです。プロプライエタリな DLL は含まれていません。Steam で所有しているご自身の `Lossless.dll` を指定してください。

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="プロファイル">
  <img src="docs/screenshot-settings.png" width="32%" alt="設定とアプリ情報">
  <img src="docs/screenshot-manual.png" width="32%" alt="マニュアル">
</p>

## 主な機能

- **ネイティブ LSFG 3.1 Vulkan エンジン**：FP16 高速化とディスク上パイプラインキャッシュに対応
- **ウィンドウ選択不要**：**スケール**（5秒カウントダウン）または **`Ctrl+Alt+S`** で即座に切り替え
- **プリセット搭載**：Default、Film (24 FPS)、Video (YouTube)、Oyun (Performans)
- **9言語対応**、`.deb` / `.rpm` / `AppImage` パッケージ対応

## インストール

[Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) からパッケージをダウンロードするか、ソースからビルドしてください：

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

## 開発者

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## ライセンス

MIT（[`LICENSE`](LICENSE) を参照）。
