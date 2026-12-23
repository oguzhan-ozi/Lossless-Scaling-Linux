#include "capture/display_info.hpp"
#include "capture/mutter_screencast.hpp"
#include "capture/window_locator.hpp"
#include "core/config.hpp"
#include "core/dll_loader.hpp"
#include "engine/lsfg3_pipeline.hpp"
#include "engine/overlay_window.hpp"
#include "engine/scaler_pipeline.hpp"
#include "engine/scaling_session.hpp"
#include "engine/vulkan_context.hpp"
#include "input/global_hotkey.hpp"
#include "ui/fluent_theme.hpp"
#include "ui/main_window.hpp"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QEventLoop>
#include <QImage>
#include <QTimer>
#include <QWidget>

#include <memory>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>

#include <unistd.h>

namespace {

std::vector<uint8_t> makeMovingChecker(uint32_t w, uint32_t h, int offsetX) {
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4, 255);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const int rx = static_cast<int>(x) - offsetX;
            const int inBox = (rx >= 80 && rx < 280 && y >= 60 && y < 260);
            uint8_t r = 24, g = 30, b = 42;
            if (inBox) {
                const bool chk = (((rx / 16) + (static_cast<int>(y) / 16)) & 1) != 0;
                r = chk ? 240 : 60;
                g = chk ? 210 : 120;
                b = chk ? 80 : 230;
            }
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            px[idx + 0] = r;
            px[idx + 1] = g;
            px[idx + 2] = b;
            px[idx + 3] = 255;
        }
    }
    return px;
}

double computeMeanL1(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    if (a.size() != b.size() || a.empty()) return 1e9;
    double sum = 0.0;
    const size_t n = a.size() / 4;
    for (size_t i = 0; i < n; ++i) {
        sum += std::abs(static_cast<int>(a[i * 4 + 0]) - static_cast<int>(b[i * 4 + 0]));
        sum += std::abs(static_cast<int>(a[i * 4 + 1]) - static_cast<int>(b[i * 4 + 1]));
        sum += std::abs(static_cast<int>(a[i * 4 + 2]) - static_cast<int>(b[i * 4 + 2]));
    }
    return sum / (static_cast<double>(n) * 3.0);
}

int runTestLsfg(const std::string& dllPath) {
    using namespace ls;
    std::cout << "[test-lsfg] Loading " << dllPath << "...\n";
    const DllShaders dll = DllLoader::loadFromFile(dllPath);
    if (!dll.valid) {
        std::cerr << "[test-lsfg] DllLoader failed: " << dll.error << "\n";
        return 1;
    }
    std::cout << "[test-lsfg] Parsed " << dll.spirvCount << " SPIR-V compute shaders (IDs 303..400).\n";

    VulkanContext vk;
    std::string err;
    if (!vk.init("Auto", true, false, &err)) {
        std::cerr << "[test-lsfg] VulkanContext init failed: " << err << "\n";
        return 1;
    }
    std::cout << "[test-lsfg] GPU: " << vk.deviceName() << " | FP16=" << (vk.fp16Supported() ? "ON" : "OFF") << "\n";

    const uint32_t W = 640, H = 360;
    const auto f0 = makeMovingChecker(W, H, 0);
    const auto fMidTruth = makeMovingChecker(W, H, 8);
    const auto f1 = makeMovingChecker(W, H, 16);

    const double baseErr0 = computeMeanL1(f0, fMidTruth);
    const double baseErr1 = computeMeanL1(f1, fMidTruth);
    std::cout << "[test-lsfg] Baseline L1 vs mid ground-truth: f0=" << baseErr0 << ", f1=" << baseErr1 << "\n";

    VulkanImage inImg;
    if (!vk.createImage(W, H, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT, inImg)) {
        std::cerr << "[test-lsfg] Failed to create test input image.\n";
        return 1;
    }

    for (bool perfMode : {false, true}) {
        Lsfg3Pipeline pipe;
        Lsfg3Config cfg;
        cfg.width = W;
        cfg.height = H;
        cfg.flowScale = 1.0f;
        cfg.performanceMode = perfMode;
        cfg.uiDetection = true;
        cfg.uiThreshold = 0.5f;

        const auto i0 = std::chrono::steady_clock::now();
        if (!pipe.init(vk, dll, cfg, &err)) {
            std::cerr << "[test-lsfg] Lsfg3Pipeline init (perf=" << perfMode << ") failed: " << err << "\n";
            vk.destroyImage(inImg);
            return 1;
        }
        const auto i1 = std::chrono::steady_clock::now();
        const double initMs = std::chrono::duration<double, std::milli>(i1 - i0).count();

        // Prime temporal state with frame 0, then frame 0 (stable prev), then push frame 1
        vk.uploadRgba8(inImg, f0.data(), f0.size());
        pipe.pushFrameSync(inImg);
        pipe.pushFrameSync(inImg);
        vk.uploadRgba8(inImg, f1.data(), f1.size());
        pipe.pushFrameSync(inImg);

        VulkanImage* outImg = nullptr;
        const auto t0 = std::chrono::steady_clock::now();
        if (!pipe.generateFrameSync(0.5f, outImg) || !outImg) {
            std::cerr << "[test-lsfg] generateFrameSync failed\n";
            vk.destroyImage(inImg);
            return 1;
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double genMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

        std::vector<uint8_t> outPx;
        if (!vk.downloadRgba8(*outImg, outPx)) {
            std::cerr << "[test-lsfg] downloadRgba8 failed\n";
            vk.destroyImage(inImg);
            return 1;
        }

        const double genErr = computeMeanL1(outPx, fMidTruth);
        std::cout << "[test-lsfg] mode=" << (perfMode ? "Performance" : "Quality")
                  << " fp16=" << (pipe.usingFp16() ? 1 : 0)
                  << " init=" << initMs << "ms"
                  << " genTime=" << genMs << "ms"
                  << " L1_vs_truth=" << genErr
                  << " (improved vs f0=" << baseErr0 << ", f1=" << baseErr1 << ")\n";

        if (!(genErr < baseErr0 && genErr < baseErr1)) {
            std::cerr << "[test-lsfg] FAIL: Generated frame did not beat both static inputs!\n";
            vk.destroyImage(inImg);
            return 1;
        }
    }

    vk.destroyImage(inImg);

    // 1080p performance benchmark (Quality & Performance, 5 iterations each)
    {
        const uint32_t BW = 1920, BH = 1080;
        const auto bf0 = makeMovingChecker(BW, BH, 0);
        VulkanImage hdImg;
        if (!vk.createImage(BW, BH, VK_FORMAT_B8G8R8A8_UNORM,
                            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT, hdImg)) {
            std::cerr << "[test-lsfg] Failed to create 1080p BGRA image.\n";
            return 1;
        }
        vk.uploadRgba8(hdImg, bf0.data(), bf0.size());
        for (bool perfMode : {false, true}) {
            Lsfg3Pipeline hdPipe;
            Lsfg3Config cfg;
            cfg.width = BW;
            cfg.height = BH;
            cfg.flowScale = 1.0f;
            cfg.performanceMode = perfMode;
            cfg.uiDetection = true;
            cfg.uiThreshold = 0.5f;
            if (!hdPipe.init(vk, dll, cfg, &err)) {
                std::cerr << "[test-lsfg] 1080p init failed: " << err << "\n";
                vk.destroyImage(hdImg);
                return 1;
            }
            hdPipe.pushFrameSync(hdImg);
            hdPipe.pushFrameSync(hdImg);

            double pushMsSum = 0.0, genMsSum = 0.0;
            constexpr int kIters = 5;
            for (int it = 0; it < kIters; ++it) {
                const auto p0 = std::chrono::steady_clock::now();
                hdPipe.pushFrameSync(hdImg);
                const auto p1 = std::chrono::steady_clock::now();
                VulkanImage* outHd = nullptr;
                const auto g0 = std::chrono::steady_clock::now();
                hdPipe.generateFrameSync(0.5f, outHd);
                const auto g1 = std::chrono::steady_clock::now();
                pushMsSum += std::chrono::duration<double, std::milli>(p1 - p0).count();
                genMsSum += std::chrono::duration<double, std::milli>(g1 - g0).count();
            }
            std::cout << "[test-lsfg] 1080p mode=" << (perfMode ? "Performance" : "Quality")
                      << " avgPush=" << (pushMsSum / kIters) << "ms"
                      << " avgGen=" << (genMsSum / kIters) << "ms\n";
        }
        vk.destroyImage(hdImg);
    }

    std::cout << "[test-lsfg] PASS\n";
    return 0;
}

// Halves a picture, brings it back to full size with every scaling type and compares it with the original
int runTestScaler(const QString& picture, const QString& outDir) {
    using namespace ls;
    const QImage truth = QImage(picture).convertToFormat(QImage::Format_RGBA8888);
    if (truth.width() < 64 || truth.height() < 64) {
        std::cerr << "[test-scaler] Cannot read " << picture.toStdString() << "\n";
        return 1;
    }
    const uint32_t w = static_cast<uint32_t>(truth.width()) / 2 * 2, h = static_cast<uint32_t>(truth.height()) / 2 * 2;
    std::vector<uint8_t> full(static_cast<size_t>(w) * h * 4), small(static_cast<size_t>(w / 2) * (h / 2) * 4);
    for (uint32_t y = 0; y < h; ++y) std::copy_n(truth.constScanLine(static_cast<int>(y)), w * 4, &full[static_cast<size_t>(y) * w * 4]);
    for (uint32_t y = 0; y < h / 2; ++y) {
        for (uint32_t i = 0; i < w / 2 * 4; ++i) {
            const size_t a = static_cast<size_t>(y) * 2 * w * 4 + i / 4 * 8 + i % 4;
            small[static_cast<size_t>(y) * (w / 2) * 4 + i] =
                static_cast<uint8_t>((full[a] + full[a + 4] + full[a + w * 4] + full[a + w * 4 + 4] + 2) / 4);
        }
    }

    VulkanContext vk;
    std::string err;
    VulkanImage in;
    if (!vk.init("Auto", true, false, &err) ||
        !vk.createImage(w / 2, h / 2, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, in)) {
        std::cerr << "[test-scaler] Vulkan failed: " << err << "\n";
        return 1;
    }
    vk.uploadRgba8(in, small.data(), small.size());
    std::cout << "[test-scaler] " << vk.deviceName() << ", " << w / 2 << "x" << h / 2 << " -> " << w << "x" << h << "\n";

    double bilinear = 0.0;
    bool ok = true;
    for (const char* type : {"Off", "LS1", "FSR", "NIS", "SGSR", "BCAS", "Anime4K", "xBR", "Sharp Bilinear", "Integer"}) {
        Profile p;
        p.scalingType = type;
        ScalerPipeline scaler;
        if (!scaler.init(vk, w, h, p, &err)) {
            std::cerr << "[test-scaler] init failed: " << err << "\n";
            return 1;
        }
        constexpr int kRuns = 25;
        VulkanImage* out = nullptr;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < kRuns; ++i) {
            VkCommandBuffer cmd = vk.beginSingleTimeCommands();
            out = &scaler.run(cmd, in);
            vk.endSingleTimeCommands(cmd);
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / kRuns;
        std::vector<uint8_t> px;
        vk.downloadRgba8(*out, px);
        const double diff = computeMeanL1(px, full);
        if (p.scalingType == "Off") bilinear = diff;
        const bool mustWin = p.scalingType == "LS1" || p.scalingType == "FSR" || p.scalingType == "NIS";
        if (mustWin && diff > bilinear * 1.1) ok = false; // sharpening costs a little on plain gradients
        std::cout << "[test-scaler] " << type << ": error=" << diff << " time=" << ms << "ms\n";
        if (!outDir.isEmpty()) {
            QImage(px.data(), static_cast<int>(w), static_cast<int>(h), static_cast<int>(w) * 4, QImage::Format_RGBA8888)
                .save(outDir + "/" + QString(type).remove(' ') + ".png");
        }
    }
    vk.destroyImage(in);
    std::cout << "[test-scaler] " << (ok ? "PASS" : "FAIL: a scaler is worse than bilinear") << "\n";
    return ok ? 0 : 1;
}

// A window with moving content must be found where it is, and not at all when it is not on the screen
int runTestLocate() {
    using namespace ls;
    constexpr int W = 1920, H = 1080;
    auto blank = [] {
        CapturedFrame f;
        f.width = W;
        f.height = H;
        f.rgba.assign(static_cast<size_t>(W) * H * 4, 0);
        return f;
    };
    auto put = [](CapturedFrame& f, int x, int y, uint32_t v) {
        if (x < 0 || y < 0 || x >= W || y >= H) return;
        for (int c = 0; c < 3; ++c) f.rgba[(static_cast<size_t>(y) * W + x) * 4 + c] = static_cast<uint8_t>(v);
    };
    // An 800x500 window at (24, 25) of its buffer: still text-like detail on top, a picture that changes below
    auto drawWindow = [&](CapturedFrame& f, int ox, int oy, uint32_t scene) {
        for (int y = 0; y < 500; ++y) {
            for (int x = 0; x < 800; ++x) {
                uint32_t cell = static_cast<uint32_t>(x / 7) * 2654435761u ^ static_cast<uint32_t>(y / 5) * 2246822519u;
                if (y >= 250) cell = (cell ^ scene) * 3266489917u;
                put(f, ox + 24 + x, oy + 25 + y, 30 + ((cell >> 13) & 0x7F));
            }
        }
    };
    auto desktop = [&] {
        CapturedFrame f = blank();
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) put(f, x, y, 60 + static_cast<uint32_t>(x / 16 + y / 9) % 90);
        return f;
    };
    CapturedFrame window = blank();
    drawWindow(window, 0, 0, 0);
    bool ok = isSmallWindow(window) && !locateWindow(window, desktop());
    double ms = 0.0;
    for (const auto& [x, y] : {std::pair{476, 275}, {-24, 7}, {1100, 700}, {-300, 100}}) {
        CapturedFrame screen = desktop();
        drawWindow(screen, x, y, 77);
        const auto t0 = std::chrono::steady_clock::now();
        const auto r = locateWindow(window, screen);
        ms = std::max(ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        ok = ok && r && r->bufferX == x && r->bufferY == y && r->x == x + 24 && r->y == y + 25 && r->width == 800 && r->height == 500;
    }
    CapturedFrame bars = blank(); // a fullscreen picture between black bars is not a small window
    drawWindow(bars, 0, 0, 0);
    const auto full = locateWindow(bars, bars);
    ok = ok && full && full->width == W && full->height == H;
    std::cout << "[test-locate] slowest search " << ms << " ms\n[test-locate] " << (ok ? "PASS" : "FAIL") << "\n";
    return ok ? 0 : 1;
}

int runTestCapture() {
    using namespace ls;
    MutterScreenCast cap;
    std::string err;
    std::cout << "[test-capture] Starting Mutter ScreenCast RecordWindow...\n";
    if (!cap.start(true, "", false, 1, &err)) {
        std::cerr << "[test-capture] Start failed: " << err << "\n";
        return 1;
    }

    uint64_t seq = 0;
    int gotFrames = 0;
    uint32_t lastW = 0, lastH = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < deadline && gotFrames < 5) {
        CapturedFrame frame;
        if (cap.acquireLatestFrame(frame, seq)) {
            ++gotFrames;
            lastW = frame.width;
            lastH = frame.height;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
    }
    cap.stop();
    std::cout << "[test-capture] Backend=" << cap.backendName()
              << " frames=" << gotFrames << " size=" << lastW << "x" << lastH << "\n";
    return (gotFrames > 0) ? 0 : 1;
}

int runTestHotkeys() {
    using namespace ls;
    const auto devs = GlobalHotkey::probeKeyboardDevices();
    std::cout << "[test-hotkeys] Keyboard evdev devices found: " << devs.size() << "\n";
    for (const auto& d : devs) std::cout << "  - " << d << "\n";
    const auto b = HotkeyBinding::parse("Ctrl+Alt+S");
    std::cout << "[test-hotkeys] Parsed Ctrl+Alt+S -> ctrl=" << b.ctrl << " alt=" << b.alt
              << " shift=" << b.shift << " super=" << b.super << " keyCode=" << b.keyCode << "\n";
    return (!devs.empty() && b.ctrl && b.alt && b.keyCode == 31) ? 0 : 1;
}

int runTestAutoScale() {
    std::vector<ls::Profile> p(4);
    p[0].filters = "eldenring";                       // auto-scale off: never matches
    p[1].autoScale = true;                            // no filter: must not match everything
    p[2].autoScale = true; p[2].filters = " , EldenRing ,steam_app_42";
    p[3].autoScale = true; p[3].filters = "elden";
    const bool ok = ls::findAutoScaleProfile(p, {"ELDEN RING", "steam_app_1", "eldenring.exe"}) == 2 &&
                    ls::findAutoScaleProfile(p, {"", "steam_app_42", ""}) == 2 &&
                    ls::findAutoScaleProfile(p, {"Elden Lord", "", ""}) == 3 &&
                    ls::findAutoScaleProfile(p, {"Firefox", "", ""}) == -1 &&
                    ls::findAutoScaleProfile(p, {}) == -1;
    std::cout << "[test-autoscale] " << (ok ? "PASS" : "FAIL") << "\n";
    return ok ? 0 : 1;
}

int runTestUpdate() {
    auto check = [](const char* json) { return ls::newerReleaseVersion(json, "1.5.0"); };
    const bool ok = check(R"({"tag_name":"v1.5.1"})") == "1.5.1" && check(R"({"tag_name":"v1.10.0"})") == "1.10.0" &&
                    check(R"({"tag_name":"v1.5.0"})").isEmpty() && check(R"({"tag_name":"v1.5"})").isEmpty() &&
                    check(R"({"tag_name":"v1.0.0"})").isEmpty() && check(R"({"tag_name":"nightly"})").isEmpty() &&
                    check(R"({"message":"rate limit"})").isEmpty() && check("<html>").isEmpty() && check("").isEmpty();
    std::cout << "[test-update] " << (ok ? "PASS" : "FAIL") << "\n";
    return ok ? 0 : 1;
}

int runTestMonitors() {
    using namespace ls;
    const auto mons = DisplayInfo::enumerateMonitors();
    std::cout << "[test-monitors] Found " << mons.size() << " monitor(s):\n";
    for (const auto& m : mons) {
        std::cout << "  - " << m.connector
                  << " render=" << m.width << "x" << m.height
                  << " x11=" << m.x11Width << "x" << m.x11Height << "+" << m.x11X << "+" << m.x11Y
                  << " hz=" << m.refreshHz
                  << " primary=" << (m.primary ? 1 : 0) << "\n";
    }
    const auto picked = DisplayInfo::pickTargetMonitor("Auto");
    std::cout << "[test-monitors] pickTargetMonitor(Auto) -> " << picked.connector
              << " render=" << picked.width << "x" << picked.height
              << " x11=" << picked.x11Width << "x" << picked.x11Height << "+" << picked.x11X << "+" << picked.x11Y << "\n";
    return mons.empty() ? 1 : 0;
}

int runTestPresent(const std::string& dllPath, const std::string& preferredGpu) {
    using namespace ls;
    const DllShaders dll = DllLoader::loadFromFile(dllPath);
    if (!dll.valid) {
        std::cerr << "[test-present] DllLoader failed: " << dll.error << "\n";
        return 1;
    }
    const auto mon = DisplayInfo::pickTargetMonitor("Auto");
    VulkanContext vk;
    std::string err;
    if (!vk.init(preferredGpu.empty() ? "Auto" : preferredGpu, true, true, &err)) {
        std::cerr << "[test-present] VulkanContext init failed: " << err << "\n";
        return 1;
    }
    OverlayWindow overlay;
    if (!overlay.init(vk, mon.x11X, mon.x11Y, static_cast<uint32_t>(mon.x11Width),
                      static_cast<uint32_t>(mon.x11Height), "Default", 2, &err)) {
        std::cerr << "[test-present] OverlayWindow init failed: " << err << "\n";
        return 1;
    }
    overlay.setHudStats(60, 144, true);

    const uint32_t W = 1920, H = 1080;
    VulkanImage inImg;
    if (!vk.createImage(W, H, VK_FORMAT_B8G8R8A8_UNORM,
                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, inImg)) {
        std::cerr << "[test-present] Failed to create input image\n";
        return 1;
    }
    const auto px = makeMovingChecker(W, H, 0);
    vk.uploadRgba8(inImg, px.data(), px.size());

    Lsfg3Pipeline lsfg;
    Lsfg3Config lcfg{W, H, 0, 0, 1.0f, false, true, 0.5f, true};
    if (!lsfg.init(vk, dll, lcfg, &err)) {
        std::cerr << "[test-present] Lsfg3Pipeline init failed: " << err << "\n";
        vk.destroyImage(inImg);
        return 1;
    }
    lsfg.pushFrameSync(inImg);
    lsfg.pushFrameSync(inImg);

    constexpr int kWarmup = 16;
    constexpr int kFrames = 240;
    for (int i = 0; i < kWarmup; ++i) {
        overlay.pumpEvents();
        const bool doPush = ((i % 3) == 0);
        const float t = static_cast<float>((i % 3) + 1) / 4.0f;
        if (!overlay.renderAndPresent([&](VkCommandBuffer cmd, uint32_t) -> const VulkanImage& {
            if (doPush) lsfg.pushFrame(cmd, inImg.view);
            return lsfg.generateFrame(cmd, t);
        })) {
            std::cerr << "[test-present] warmup renderAndPresent failed at frame " << i << "\n";
            vk.destroyImage(inImg);
            return 1;
        }
    }
    vkDeviceWaitIdle(vk.device());

    // Timed 240-frame async direct-bypass burst (pre-baked static descriptors + IMMEDIATE + fragment HUD)
    double cpuRecordUsSum = 0.0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < kFrames; ++i) {
        overlay.pumpEvents();
        const bool doPush = ((i % 3) == 0);
        const float t = static_cast<float>((i % 3) + 1) / 4.0f;
        if (!overlay.renderAndPresent([&](VkCommandBuffer cmd, uint32_t) -> const VulkanImage& {
            if (doPush) lsfg.pushFrame(cmd, inImg.view);
            return lsfg.generateFrame(cmd, t);
        })) {
            std::cerr << "[test-present] renderAndPresent failed at frame " << i << "\n";
            vk.destroyImage(inImg);
            return 1;
        }
        cpuRecordUsSum += overlay.lastCpuRecordUs();
    }
    vkDeviceWaitIdle(vk.device());
    const auto t1 = std::chrono::steady_clock::now();
    const double totalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double avgMs = totalMs / kFrames;
    const double fps = 1000.0 / avgMs;

    std::cout << "[test-present] GPU=" << vk.deviceName()
              << " swap=" << overlay.width() << "x" << overlay.height()
              << " frames=" << kFrames
              << " avgCpuRecord=" << (cpuRecordUsSum / kFrames) << "us"
              << " avgFrame=" << avgMs << "ms"
              << " liveThroughput=" << fps << " FPS\n";

    lsfg.shutdown();
    overlay.shutdown();
    vk.destroyImage(inImg);
    return 0;
}

int runTestSession(QApplication& app, int durationSec, int contentFps) {
    using namespace ls;
    AppConfig cfg = ConfigManager::load();
    const Profile prof = cfg.profiles.empty() ? Profile{} : cfg.profiles.front();

    // Optional deterministic animated source window (known FPS) so pacing is measurable/repeatable
    std::unique_ptr<QWidget> bench;
    int benchTick = 0;
    std::unique_ptr<QTimer> benchTimer;
    if (contentFps > 0) {
        bench = std::make_unique<QWidget>();
        bench->setWindowTitle("LS pacing bench");
        bench->resize(1280, 720);
        bench->setAutoFillBackground(true);
        bench->show();
        bench->raise();
        bench->activateWindow();
        benchTimer = std::make_unique<QTimer>();
        benchTimer->setTimerType(Qt::PreciseTimer);
        QObject::connect(benchTimer.get(), &QTimer::timeout, [&]() {
            ++benchTick;
            QPalette pal = bench->palette();
            // Full-frame color change every tick guarantees a unique captured frame
            pal.setColor(QPalette::Window, QColor::fromHsv((benchTick * 7) % 360, 200, 60 + (benchTick % 2) * 40));
            bench->setPalette(pal);
            bench->update();
        });
        benchTimer->start(1000 / contentFps);
        QEventLoop settle;
        QTimer::singleShot(800, &settle, &QEventLoop::quit);
        settle.exec();
    }
    ScalingSession session;
    QString lastStatus;
    QString stopReason;
    QObject::connect(&session, &ScalingSession::statusUpdated, [&](const QString& s) {
        lastStatus = s;
        std::cout << "[test-session] " << s.toStdString() << "\n";
    });
    QObject::connect(&session, &ScalingSession::sessionStopped, [&](const QString& r) {
        stopReason = r;
        std::cerr << "[test-session] stopped early: " << r.toStdString() << "\n";
        app.quit();
    });
    std::string err;
    if (!session.start(cfg, prof, &err)) {
        std::cerr << "[test-session] start failed: " << err << "\n";
        return 1;
    }
    QTimer::singleShot(std::max(1, durationSec) * 1000, &app, [&]() {
        session.stop();
        app.quit();
    });
    app.exec();
    session.stop();
    if (!stopReason.isEmpty()) return 1;
    std::cout << "[test-session] PASS lastStatus=\"" << lastStatus.toStdString() << "\"\n";
    return 0;
}

} // namespace

constexpr const char* kService = "io.github.oguzhan_ozi.LosslessScalingLinux";
constexpr const char* kAppPath = "/App";

// Two copies would both react to the hotkey, draw two overlays and generate every frame twice.
// Returns true if this version runs already (and now shows its window). Other versions, such as the one still in the
// tray after an update, are closed; those before 1.5.4 are not on D-Bus, so they are found by their executable.
bool alreadyRunning(bool show) {
    QDBusMessage call = QDBusMessage::createMethodCall(kService, kAppPath, QString(), "present");
    call << show;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 2000);
    if (reply.type() == QDBusMessage::ReplyMessage && reply.arguments().value(0).toString() == APP_VERSION) return true;

    const QByteArray bus = "DBUS_SESSION_BUS_ADDRESS=" + qgetenv("DBUS_SESSION_BUS_ADDRESS");
    std::vector<pid_t> others;
    for (const QString& entry : QDir("/proc").entryList(QDir::Dirs)) {
        const pid_t pid = entry.toInt();
        if (pid <= 0 || pid == getpid()) continue;
        const QString exe = QFile::symLinkTarget("/proc/" + entry + "/exe"); // empty for other users' processes
        QFile environment("/proc/" + entry + "/environ");
        if (exe.section('/', -1).remove(" (deleted)") != "lossless-scaling-linux" || !environment.open(QIODevice::ReadOnly) ||
            !environment.readAll().split('\0').contains(bus)) continue; // only in this desktop session
        if (kill(pid, SIGTERM) == 0) others.push_back(pid);
    }
    for (int i = 0; i < 40 && std::any_of(others.begin(), others.end(), [](pid_t p) { return kill(p, 0) == 0; }); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

int main(int argc, char* argv[]) {
    // Prevent globally installed VkLayer_LSFGVK from intercepting our own Vulkan instances
    setenv("DISABLE_LSFGVK", "1", 1);

    std::string testLsfgPath;
    std::string testPresentPath;
    QString testScalerPath, testScalerOut;
    std::string testPresentGpu;
    bool testCapture = false;
    bool testHotkeys = false;
    bool testMonitors = false;
    bool testAutoScale = false;
    bool testUpdate = false;
    bool testLocate = false;
    int testSessionSec = 0;
    int testContentFps = 0;
    bool startMinimized = false;
    QString screenshotPath;
    int screenshotPage = 0;
    QString screenshotLang;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--test-lsfg" && i + 1 < argc) {
            testLsfgPath = argv[++i];
        } else if (arg == "--test-scaler" && i + 1 < argc) {
            testScalerPath = QString::fromUtf8(argv[++i]);
            if (i + 1 < argc && argv[i + 1][0] != '-') testScalerOut = QString::fromUtf8(argv[++i]);
        } else if (arg == "--test-present" && i + 1 < argc) {
            testPresentPath = argv[++i];
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                testPresentGpu = argv[++i];
            }
        } else if (arg == "--test-capture") {
            testCapture = true;
        } else if (arg == "--test-hotkeys") {
            testHotkeys = true;
        } else if (arg == "--test-monitors") {
            testMonitors = true;
        } else if (arg == "--test-autoscale") {
            testAutoScale = true;
        } else if (arg == "--test-update") {
            testUpdate = true;
        } else if (arg == "--test-locate") {
            testLocate = true;
        } else if (arg == "--test-session") {
            testSessionSec = (i + 1 < argc && argv[i + 1][0] != '-') ? std::atoi(argv[++i]) : 3;
        } else if (arg == "--bench-content" && i + 1 < argc) {
            testContentFps = std::atoi(argv[++i]);
        } else if (arg == "--start-minimized") {
            startMinimized = true;
        } else if (arg == "--screenshot" && i + 1 < argc) {
            screenshotPath = QString::fromUtf8(argv[++i]);
        } else if (arg == "--screenshot-page" && i + 1 < argc) {
            screenshotPage = std::atoi(argv[++i]);
        } else if (arg == "--screenshot-lang" && i + 1 < argc) {
            screenshotLang = QString::fromUtf8(argv[++i]);
        }
    }

    if (!testLsfgPath.empty()) {
        return runTestLsfg(testLsfgPath);
    }
    if (!testScalerPath.isEmpty()) {
        return runTestScaler(testScalerPath, testScalerOut);
    }
    if (testAutoScale) {
        return runTestAutoScale();
    }
    if (testLocate) {
        return runTestLocate();
    }
    if (testUpdate) {
        return runTestUpdate();
    }
    if (testHotkeys) {
        return runTestHotkeys();
    }

    QApplication app(argc, argv);
    app.setStyle("Fusion"); // system styles such as Kvantum make our drop-down lists see-through
    ls::DisplayInfo::installX11ErrorHandler();
    app.setApplicationName("Lossless Scaling Linux");
    app.setApplicationVersion(APP_VERSION);
    app.setDesktopFileName("lossless-scaling-linux");
    app.setWindowIcon(QIcon(":/assets/app_icon.png"));

    if (testMonitors) {
        return runTestMonitors();
    }
    if (!testPresentPath.empty()) {
        return runTestPresent(testPresentPath, testPresentGpu);
    }
    if (testCapture) {
        return runTestCapture();
    }
    if (testSessionSec > 0) {
        return runTestSession(app, testSessionSec, testContentFps);
    }

    if (screenshotPath.isEmpty() && alreadyRunning(!startMinimized)) return 0;

    ls::MainWindow win;
    if (screenshotPath.isEmpty()) {
        QDBusConnection::sessionBus().registerObject(kAppPath, &win, QDBusConnection::ExportScriptableSlots);
        QDBusConnection::sessionBus().registerService(kService);
    } else {
        if (!screenshotLang.isEmpty()) win.applyLanguageOverride(screenshotLang);
        if (screenshotPage > 0) win.showPage(screenshotPage);
        win.resize(1120, 820);
        win.show();
        QTimer::singleShot(350, &app, [&]() {
            win.grab().save(screenshotPath);
            app.quit();
        });
        return app.exec();
    }

    if (!startMinimized) {
        win.show();
        QTimer::singleShot(0, &win, &ls::MainWindow::offerGnomeHelper);
    }
    return app.exec();
}
