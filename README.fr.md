# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

Client natif Linux C++20 / Qt6 / Vulkan de génération d'images (**LSFG 3.1**) et de mise à l'échelle. Charge les shaders SPIR-V directement depuis votre fichier local `Lossless.dll` pour des jeux, vidéos et films fluides sous Wayland et X11.

> Projet communautaire non officiel. Aucun fichier DLL propriétaire n'est inclus ; vous devez fournir votre propre `Lossless.dll` depuis Steam.

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="Profils">
  <img src="docs/screenshot-settings.png" width="32%" alt="Paramètres et À propos">
  <img src="docs/screenshot-manual.png" width="32%" alt="Manuel">
</p>

## Fonctionnalités

- **Moteur Vulkan LSFG 3.1 natif** avec FP16, descripteurs statiques et cache de pipelines sur disque
- **Mise à l'échelle sans sélecteur :** bouton **Mettre à l'échelle** (5 s) ou raccourci global **`Ctrl+Alt+S`**
- **Profils intégrés :** Default, Film (24 FPS), Video (YouTube) et Oyun (Performans)
- **9 langues d'interface** et paquets `.deb`, `.rpm` et `AppImage`

## Installation

Téléchargez les paquets depuis [Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) ou compilez depuis les sources :

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

## Développeur

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## Licence

MIT, voir [`LICENSE`](LICENSE).
