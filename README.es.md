# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

Cliente nativo de Linux C++20 / Qt6 / Vulkan para generación de fotogramas (**LSFG 3.1**) y escalado. Carga los shaders SPIR-V directamente desde tu `Lossless.dll` local para juegos, vídeos y películas en Wayland y X11.

> Proyecto comunitario no oficial. No se incluye ningún archivo DLL propietario; debes proporcionar tu propio `Lossless.dll` de Steam.

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="Perfiles">
  <img src="docs/screenshot-settings.png" width="32%" alt="Ajustes y Acerca de">
  <img src="docs/screenshot-manual.png" width="32%" alt="Manual">
</p>

## Características

- **Motor Vulkan LSFG 3.1 nativo** con aceleración FP16 y caché de pipelines en disco
- **Escalado instantáneo:** botón **Escalar** (cuenta atrás de 5 s) o atajo global **`Ctrl+Alt+S`**
- **Perfiles integrados:** Default, Film (24 FPS), Video (YouTube) y Oyun (Performans)
- **9 idiomas de interfaz** y paquetes `.deb`, `.rpm` y `AppImage`

## Instalación

Descarga los paquetes desde [Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) o compila desde el código fuente:

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

## Desarrollador

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## Licencia

MIT, consulta [`LICENSE`](LICENSE).
