# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

Native Linux C++20 / Qt6 / Vulkan frame generation and upscaling client with a Windows-inspired Fluent interface. **Lossless Scaling Linux** loads the native **LSFG 3.1** SPIR-V compute shaders directly from your local `Lossless.dll` and delivers smooth frame generation for games, videos, and movies on Wayland and X11.

> Unofficial community project, not affiliated with Lossless Scaling. No proprietary files or DLLs are included in this repository — you must supply your own legally owned `Lossless.dll` from Steam.

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="Lossless Scaling Linux Profiles">
  <img src="docs/screenshot-settings.png" width="32%" alt="Lossless Scaling Linux Settings and About">
  <img src="docs/screenshot-manual.png" width="32%" alt="Lossless Scaling Linux Manual">
</p>

## Features

- **Native LSFG 3.1 Vulkan Compute Engine:** directly parses and executes the 98 SPIR-V compute shaders (FP16 & FP32) from your local `Lossless.dll` with pre-baked static descriptor graphs and on-disk `VkPipelineCache`.
- **Zero-Picker Scaling:** click **Scale** for a 5-second countdown and switch to your game/video window, or press **`Ctrl+Alt+S`** anywhere to immediately toggle scaling on the active window without any countdown.
- **Built-in Preset Profiles:** comes ready with **Default**, **Film (24 FPS)**, **Video (YouTube)**, and **Oyun (Performans / Gaming)** profiles tailored for cinema, web video, and low-latency gaming.
- **Smooth Elastic PLL & FIFO Pacing:** unified 2-slot FIFO queue + continuous elastic PLL with standard-cadence soft locking (`23.976 / 24 / 25 / 30 / 60 / 120 Hz`) and `queueTarget` tuning.
- **Low-Overhead Capture:** zero-double-copy PipeWire direct Vulkan staging ring on GNOME Mutter (`org.gnome.Mutter.ScreenCast`), with XDG Portal and X11 fallback.
- **Built-in Upscalers:** LS1, FSR, NIS, SGSR, BCAS, Anime4K, xBR, Nearest, and Integer scaling alongside `Off` (1:1 bypass).
- **9 Interface Languages:** English, Turkish, French, Spanish, Portuguese, German, Chinese, Japanese, and Hindi (follows system language or selectable in Settings).
- **Desktop Integration:** system tray support, start at login, Fluent Dark & Light themes, and `.deb`, `.rpm`, and `AppImage` packages.

## Installation

Download the packages from the [Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) page.

**Debian / Ubuntu / Mint**

```bash
sudo apt install ./lossless-scaling-linux_1.5.4_amd64.deb
```

**Fedora / openSUSE / RHEL**

```bash
sudo dnf install ./lossless-scaling-linux-1.5.4-1.x86_64.rpm
```

**AppImage**

```bash
chmod +x Lossless-Scaling-Linux-1.5.4-x86_64.AppImage
./Lossless-Scaling-Linux-1.5.4-x86_64.AppImage
```

**Build from source**

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

Dependencies: C++20 compiler, CMake ≥ 3.22, Ninja, `glslc`, Qt 6 (`Widgets`, `DBus`, `Network`), Vulkan loader + headers, `libpipewire-0.3`, `libevdev`, `libX11`/`libXext`/`libXfixes`/`libXrandr`, `wayland-client`.

## Usage

1. Open **Settings** and select your local `Lossless.dll` (auto-detected if installed in Steam's default library path).
2. Pick a profile (**Default**, **Film (24 FPS)**, **Video (YouTube)**, or **Oyun (Performans)**) and run your game or player in windowed or borderless fullscreen mode.
3. Click **Scale** (5-second countdown) and focus your target window — or press **`Ctrl+Alt+S`** directly inside your game/video to toggle immediately.

> Note: Global hotkey (`Ctrl+Alt+S`) uses `/dev/input/event*` via `libevdev`. Add your user to the `input` group (`sudo usermod -aG input $USER`, then re-login) if the hotkey does not trigger.

> GNOME on Wayland does not tell apps where windows are. To draw frames exactly over windows that are not fullscreen, click **Install window position helper** at the bottom of the app, then log out and back in. It adds a small GNOME Shell extension; remove it any time in the Extensions app.

## How it works

PipeWire delivers frames directly into a 7-slot mapped Vulkan staging ring with a cached-RAM duplicate filter so static frames skip PCIe copies. The GPU runs the LSFG 3.1 optical-flow and synthesis passes directly from `Lossless.dll` using FP16 acceleration and ReBAR VRAM constant buffers, then presents to a click-through, non-occluding overlay window with an integrated fragment-shader FPS HUD.

## Developer

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## License

MIT, see the [`LICENSE`](LICENSE) file.
