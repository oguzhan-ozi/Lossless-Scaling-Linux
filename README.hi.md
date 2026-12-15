# Lossless Scaling Linux

🌐 **Language / Dil / Langue / Idioma / Sprache / 语言 / 言語 / भाषा**: [English](README.md) | [Türkçe](README.tr.md) | [Français](README.fr.md) | [Español](README.es.md) | [Português](README.pt.md) | [Deutsch](README.de.md) | [中文](README.zh.md) | [日本語](README.ja.md) | [हिन्दी](README.hi.md)

Linux के लिए नेटिव C++20 / Qt6 / Vulkan फ़्रेम जनरेशन (**LSFG 3.1**) और अपस्केलिंग क्लाइंट। यह सीधे आपकी लोकल `Lossless.dll` से नेटिव SPIR-V कंप्यूट शेडर लोड करता है और Wayland व X11 पर गेम्स, वीडियो और फ़िल्मों को स्मूद बनाता है।

> अनौपचारिक कम्युनिटी प्रोजेक्ट। इस रिपॉजिटरी में कोई भी प्रोप्राइटरी DLL शामिल नहीं है — कृपया Steam से अपनी कानूनी `Lossless.dll` फ़ाइल उपयोग करें।

<p align="center">
  <img src="docs/screenshot-profiles.png" width="32%" alt="प्रोफ़ाइल">
  <img src="docs/screenshot-settings.png" width="32%" alt="सेटिंग्स और परिचय">
  <img src="docs/screenshot-manual.png" width="32%" alt="मैनुअल">
</p>

## विशेषताएँ

- **नेटिव LSFG 3.1 Vulkan इंजन:** FP16 त्वरण और डिस्क पाइपलाइन कैश के साथ
- **त्वरित स्केलिंग:** **स्केल करें** (5 सेकंड काउंटडाउन) या ग्लोबल हॉटकी **`Ctrl+Alt+S`**
- **इनबिल्ट प्रोफ़ाइल:** Default, Film (24 FPS), Video (YouTube) और Oyun (Performans)
- **9 भाषाएँ** और `.deb`, `.rpm`, `AppImage` पैकेज

## इंस्टॉलेशन

[Releases](https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest) से पैकेज डाउनलोड करें या सोर्स से बिल्ड करें:

```bash
git clone https://github.com/oguzhan-ozi/Lossless-Scaling-Linux
cd Lossless-Scaling-Linux
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/lossless-scaling-linux
```

## डेवलपर

**Oğuzhan Arslan** · [github.com/oguzhan-ozi](https://github.com/oguzhan-ozi)

## लाइसेंस

MIT, [`LICENSE`](LICENSE) देखें।
