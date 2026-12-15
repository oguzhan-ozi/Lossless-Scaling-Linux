# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

Nativer Linux-C++20 / Qt6 / Vulkan-Client für Frame-Generierung (**LSFG 3.1**) und Upscaling. Lädt die SPIR-V-Compute-Shader direkt aus deiner lokalen `Lossless.dll` für flüssige Spiele, Videos und Filme unter Wayland und X11.

> Inoffizielles Community-Projekt. Keine proprietären DLLs enthalten — du benötigst deine eigene `Lossless.dll` von Steam.

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="Profile">
  <img src="docs/screenshot-settings.png" width="32%" alt="Einstellungen und Über">
  <img src="docs/screenshot-manual.png" width="32%" alt="Handbuch">
</p>

## Funktionen

- **Native LSFG 3.1 Vulkan-Engine** mit FP16-Beschleunigung und persistentem Pipeline-Cache
- **Skalierung ohne Fenster-Picker:** Button **Skalieren** (5 s) oder globaler Hotkey **`Ctrl+Alt+S`**
- **Integrierte Profile:** Default, Film (24 FPS), Video (YouTube) und Oyun (Performans)
- **9 Oberflächensprachen** sowie `.deb`-, `.rpm`- und `AppImage`-Pakete

## Installation

Lade die Pakete unter [Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) herunter oder baue aus dem Quellcode:

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

## Entwickler

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## Lizenz

MIT, siehe [`LICENSE`](LICENSE).
