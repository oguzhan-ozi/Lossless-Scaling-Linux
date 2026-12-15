# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

Cliente nativo Linux C++20 / Qt6 / Vulkan de geração de quadros (**LSFG 3.1**) e upscaling. Carrega os shaders SPIR-V diretamente do seu `Lossless.dll` local para jogos, vídeos e filmes no Wayland e X11.

> Projeto comunitário não oficial. Nenhum arquivo DLL proprietário é incluído; forneça seu próprio `Lossless.dll` do Steam.

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="Perfis">
  <img src="docs/screenshot-settings.png" width="32%" alt="Configurações e Sobre">
  <img src="docs/screenshot-manual.png" width="32%" alt="Manual">
</p>

## Recursos

- **Motor Vulkan LSFG 3.1 nativo** com aceleração FP16 e cache de pipelines em disco
- **Escala sem seletor:** botão **Escalar** (5 s) ou atalho global **`Ctrl+Alt+S`**
- **Perfis integrados:** Default, Film (24 FPS), Video (YouTube) e Oyun (Performans)
- **9 idiomas** e pacotes `.deb`, `.rpm` e `AppImage`

## Instalação

Baixe os pacotes em [Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) ou compile a partir do código-fonte:

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

## Desenvolvedor

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## Licença

MIT, veja [`LICENSE`](LICENSE).
