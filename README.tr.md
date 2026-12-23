# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

Windows arayüzünden esinlenen modern Fluent tasarıma sahip, yerel Linux C++20 / Qt6 / Vulkan kare oluşturma (Frame Generation) ve ölçekleme uygulaması. **Lossless Scaling Linux**, yerel `Lossless.dll` dosyanızdaki **LSFG 3.1** SPIR-V hesaplama shader'larını doğrudan çalıştırarak Wayland ve X11 üzerinde oyun, video ve filmlerde akıcı kare üretimi sunar.

> Resmi olmayan topluluk projesidir; Lossless Scaling ile bağlantılı değildir. Bu depoda hiçbir tescilli dosya veya DLL bulunmaz — Steam üzerinden sahip olduğunuz kendi `Lossless.dll` dosyanızı kullanmanız gerekir.

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="Lossless Scaling Linux Profiller">
  <img src="docs/screenshot-settings.png" width="32%" alt="Lossless Scaling Linux Ayarlar ve Hakkında">
  <img src="docs/screenshot-manual.png" width="32%" alt="Lossless Scaling Linux Kılavuz">
</p>

## Özellikler

- **Yerel LSFG 3.1 Vulkan Compute Motoru:** `Lossless.dll` içindeki 98 SPIR-V shader'ı (FP16 & FP32) önceden hazırlanmış statik descriptor grafikleri ve disk tabanlı `VkPipelineCache` ile doğrudan GPU'da çalıştırır.
- **Pencere Seçicisiz Ölçekleme:** **Ölçekle** tuşuna basıp 5 saniyelik geri sayım içinde oyun/video pencerenize geçebilir veya herhangi bir penceredeyken **`Ctrl+Alt+S`** ile geri sayım olmadan anında açıp kapatabilirsiniz.
- **Hazır Profiller:** **Default**, **Film (24 FPS)**, **Video (YouTube)** ve **Oyun (Performans)** profilleriyle sinema, web videosu ve düşük gecikmeli oyun için hazır gelir.
- **Elastik PLL & FIFO Zamanlama:** 2-slotlu FIFO kuyruğu, sürekli elastik PLL ve standart kadans kilidi (`23.976 / 24 / 25 / 30 / 60 / 120 Hz`) ile akıcı kare hızı.
- **Düşük Gecikmeli Yakalama:** GNOME Mutter üzerinde doğrudan Vulkan staging ring'e yazan PipeWire yakalama; XDG Portal ve X11 yedek desteği.
- **Dahili Ölçekleyiciler:** LS1, FSR, NIS, SGSR, BCAS, Anime4K, xBR, Nearest, Integer ve 1:1 bypass (`Kapalı`).
- **9 Arayüz Dili:** Türkçe, İngilizce, Fransızca, İspanyolca, Portekizce, Almanca, Çince, Japonca ve Hintçe.
- **Masaüstü Entegrasyonu:** Sistem tepsisi, başlangıçta çalıştırma, Koyu/Açık tema ve `.deb`, `.rpm`, `AppImage` paketleri.

## Kurulum

Paketleri [Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) sayfasından indirin.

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

**Kaynaktan derleme**

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

## Kullanım

1. **Ayarlar** sayfasından yerel `Lossless.dll` dosyanızı seçin (Steam varsayılan yolunda kuruluysa otomatik bulunur).
2. Profilinizi (**Default**, **Film (24 FPS)**, **Video (YouTube)** veya **Oyun (Performans)**) seçip oyununuzu/oynatıcınızı pencereli veya kenarlıksız tam ekran açın.
3. **Ölçekle** tuşuna basın (5 sn geri sayım) veya doğrudan **`Ctrl+Alt+S`** ile anında başlatıp durdurun.

> Not: Genel kısayol (`Ctrl+Alt+S`) `libevdev` üzerinden `/dev/input/event*` kullanır. Çalışmazsa kullanıcınızı `input` grubuna ekleyin (`sudo usermod -aG input $USER` ve oturumu yeniden açın).

> Wayland üzerinde GNOME, pencerelerin yerini uygulamalara bildirmez. Karelerin tam ekran olmayan pencerelerin tam üzerine çizilmesi için uygulamanın altındaki **Pencere konumu yardımcısını kur** bağlantısına tıklayın, ardından oturumu kapatıp açın. Bu, küçük bir GNOME Shell eklentisi kurar; istediğiniz zaman Uzantılar uygulamasından kaldırabilirsiniz.

## Geliştirici

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## Lisans

MIT, [`LICENSE`](LICENSE) dosyasına bakın.
