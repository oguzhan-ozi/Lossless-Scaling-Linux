#include "engine/scaling_session.hpp"

#include "capture/display_info.hpp"
#include "capture/mutter_screencast.hpp"
#include "capture/portal_screencast.hpp"
#include "capture/window_locator.hpp"
#include "capture/x11_capture.hpp"
#include "core/i18n.hpp"

#include <sys/prctl.h>
#include <pthread.h>
#include <sched.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QMetaObject>

namespace ls {

ScalingSession::ScalingSession(QObject* parent) : QObject(parent) {}

ScalingSession::~ScalingSession() {
    stop();
}

bool ScalingSession::start(const AppConfig& cfg, const Profile& profile, std::string* errOut) {
    stop();
    m_appCfg = cfg;
    m_profile = profile;

    const bool useFg = (profile.fgType != "Off");
    if (useFg) {
        m_dll = DllLoader::loadFromFile(cfg.dllPath.toStdString());
        if (!m_dll.valid) {
            if (errOut) *errOut = m_dll.error.empty() ? "Invalid Lossless.dll" : m_dll.error;
            return false;
        }
    }

    // Start capture (active window zero-picker on Mutter, with fallbacks)
    const bool includeCursor = !profile.hideCursor && profile.scaleCursor;
    const std::string monConn = profile.outputDisplay.toStdString();

    if (profile.captureApi == "Portal") {
        m_capture = std::make_unique<PortalScreenCast>();
    } else if (profile.captureApi == "X11") {
        m_capture = std::make_unique<X11Capture>();
    } else {
        auto mutter = std::make_unique<MutterScreenCast>();
        mutter->setWindowId(m_tracker.start());
        m_capture = std::move(mutter);
    }

    std::string capErr;
    bool capOk = m_capture->start(true, monConn, includeCursor, profile.queueTarget, &capErr);
    // Wayland desktops other than GNOME: only the portal can see native Wayland windows
    auto* dbus = QDBusConnection::sessionBus().interface();
    if (!capOk && profile.captureApi == "PipeWire" && qgetenv("XDG_SESSION_TYPE") == "wayland" && dbus &&
        !dbus->isServiceRegistered("org.gnome.Mutter.ScreenCast")) {
        m_capture = std::make_unique<PortalScreenCast>();
        capOk = m_capture->start(true, monConn, includeCursor, profile.queueTarget, &capErr);
    }
    if (!capOk) {
        m_tracker.stop();
        // Last resort: X11, unless the user dismissed the portal's window picker
        if (profile.captureApi != "X11" && capErr != PortalScreenCast::kCancelled) {
            m_capture = std::make_unique<X11Capture>();
            std::string x11Err;
            if (!m_capture->start(true, monConn, includeCursor, profile.queueTarget, &x11Err)) {
                if (errOut) *errOut = capErr + " | X11 fallback: " + x11Err;
                m_capture.reset();
                return false;
            }
        } else {
            if (errOut) *errOut = capErr;
            m_capture.reset();
            return false;
        }
    }

    if (dynamic_cast<MutterScreenCast*>(m_capture.get()) && !m_tracker.active()) {
        m_screen = std::make_unique<MutterScreenCast>();
        std::string ignored; // without it the image is drawn as captured
        if (!m_screen->start(false, DisplayInfo::pickTargetMonitor(monConn).connector, false, 0, &ignored)) m_screen.reset();
    }

    m_running.store(true);
    m_thread = std::thread(&ScalingSession::renderLoop, this);
    return true;
}

void ScalingSession::stop() {
    m_running.store(false);
    if (m_thread.joinable()) {
        m_thread.join();
    }
    m_tracker.stop();
    m_cursor.restore();
    m_overlay.shutdown();
    m_scaler.shutdown();
    m_lsfg3.shutdown();
    m_vk.shutdown();
    if (m_capture) {
        m_capture->stop();
        m_capture.reset();
    }
    m_screen.reset();
}

void ScalingSession::renderLoop() {
    using Clock = std::chrono::steady_clock;
    // Minimize Linux kernel nanosleep timer slack on this render thread
    ::prctl(PR_SET_TIMERSLACK, 1, 0, 0, 0);
    // Best-effort real-time priority so compositor/browser load can't preempt frame pacing.
    // Succeeds only with CAP_SYS_NICE or an RLIMIT_RTPRIO grant; otherwise stays SCHED_OTHER silently.
    {
        sched_param sp{};
        sp.sched_priority = 10;
        m_rtPriority = (pthread_setschedparam(pthread_self(), SCHED_RR, &sp) == 0);
    }

    // Wait up to 3s for first frame from PipeWire/X11
    CapturedFrame frame;
    uint64_t lastSeq = 0;
    auto waitStart = Clock::now();
    while (m_running.load() && !m_capture->acquireLatestFrame(frame, lastSeq)) {
        if (!m_capture->isRunning() || Clock::now() - waitStart > std::chrono::seconds(3)) {
            m_running.store(false);
            emit sessionStopped("Timed out waiting for captured window frames");
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (!m_running.load()) return;

    DisplayMonitor mon = DisplayInfo::pickTargetMonitor(m_profile.outputDisplay.toStdString());
    if (m_tracker.active() && m_profile.outputDisplay == "Auto") { // the monitor the window is on, not the pointer
        for (int i = 0; i < 100 && m_running.load() && m_tracker.placement().revision == 0; ++i) { // arrives right away
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        const WindowPlacement p = m_tracker.placement();
        const int cx = p.x + p.width / 2, cy = p.y + p.height / 2;
        for (const auto& m : DisplayInfo::enumerateMonitors()) {
            if (cx >= m.x && cx < m.x + m.width / m.scale && cy >= m.y && cy < m.y + m.height / m.scale) mon = m;
        }
    }
    // Without the GNOME helper: look for the window in a picture of the monitor, before the overlay covers it.
    // shortcut: a window that moves later is not followed; the helper does that.
    std::optional<LocatedWindow> located;
    if (m_screen) {
        CapturedFrame screen;
        uint64_t screenSeq = 0;
        const auto until = Clock::now() + std::chrono::milliseconds(1200);
        auto matched = [&] { return located && located->match >= 0.97f; }; // less: the two pictures are from different moments
        bool fresh = true;
        while (m_running.load() && !matched() && Clock::now() < until && m_screen->isRunning()) {
            fresh |= m_screen->acquireLatestFrame(screen, screenSeq);
            fresh |= m_capture->acquireLatestFrame(frame, lastSeq);
            if (fresh && !screen.rgba.empty()) {
                const auto found = locateWindow(frame, screen);
                if (found && (!located || found->match > located->match)) located = found;
                fresh = false;
            }
            if (!matched()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        QMetaObject::invokeMethod(this, [this, done = m_screen.get()] { // its D-Bus side belongs to the main thread
            if (m_screen.get() == done) m_screen.reset();
        }, Qt::QueuedConnection);
        if (!m_running.load()) return;
        if (!located && isSmallWindow(frame)) { // rather nothing than a second copy of the window in the corner
            m_running.store(false);
            emit sessionStopped(I18n::tr("WindowNotFound"));
            return;
        }
    }

    std::string err;
    if (!m_vk.init(m_profile.preferredGpu.toStdString(), m_appCfg.allowFp16, true, &err)) {
        m_running.store(false);
        emit sessionStopped(QString::fromStdString("Vulkan init failed: " + err));
        return;
    }

    if (!m_overlay.init(m_vk, mon.x11X, mon.x11Y, static_cast<uint32_t>(mon.x11Width),
                        static_cast<uint32_t>(mon.x11Height), m_profile.syncMode,
                        m_profile.maxFrameLatency, &err)) {
        m_running.store(false);
        emit sessionStopped(QString::fromStdString("Overlay init failed: " + err));
        return;
    }

    uint32_t curW = frame.width;
    uint32_t curH = frame.height;
    bool curBgr = frame.isBgr;
    const bool useFg = (m_profile.fgType != "Off");

    auto rawFmtFor = [](bool bgr) {
        return bgr ? VK_FORMAT_B8G8R8A8_UNORM : VK_FORMAT_R8G8B8A8_UNORM;
    };

    // Direct Vulkan staging ring (7 x >=16MB slots -> PipeWire writes straight into GPU staging memory!)
    // 1 active + 2 FIFO queued + 1 in-flight GPU + 1 latest + 2 free = zero contention!
    constexpr uint32_t kDirectSlots = 7;
    const size_t directSlotBytes = std::max<size_t>(frame.rgba.size(), 16u * 1024u * 1024u);
    std::array<VulkanBuffer, kDirectSlots> directBufs{};
    std::array<DirectWriteSlot, kDirectSlots> directSlots{};
    auto destroyAllDirect = [&]() {
        if (m_capture) m_capture->setDirectRing(nullptr, 0);
        for (auto& b : directBufs) m_vk.destroyBuffer(b);
    };
    for (uint32_t s = 0; s < kDirectSlots; ++s) {
        if (!m_vk.createBuffer(directSlotBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                               directBufs[s], true)) {
            destroyAllDirect();
            m_running.store(false);
            emit sessionStopped("Failed to allocate direct Vulkan staging ring");
            return;
        }
        directSlots[s].mapped = directBufs[s].mapped;
        directSlots[s].capacity = directBufs[s].size;
    }

    // Fallback staging buffer only needed if a frame exceeds 16MB or capture backend doesn't support direct slots
    VulkanBuffer fallbackStaging;
    auto ensureFallbackStaging = [&](size_t neededBytes) -> bool {
        if (fallbackStaging.size >= neededBytes && fallbackStaging.mapped != nullptr) return true;
        m_vk.destroyBuffer(fallbackStaging);
        return m_vk.createBuffer(
            neededBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            fallbackStaging, true);
    };
    if (!ensureFallbackStaging(frame.rgba.size())) {
        destroyAllDirect();
        m_running.store(false);
        emit sessionStopped("Failed to allocate Vulkan staging buffer");
        return;
    }

    VulkanImage rawInputImg;
    if (!m_vk.createImage(curW, curH, rawFmtFor(curBgr),
                          VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, rawInputImg)) {
        destroyAllDirect();
        m_vk.destroyBuffer(fallbackStaging);
        m_running.store(false);
        emit sessionStopped("Failed to create raw input texture");
        return;
    }

    struct FrameView {
        const uint8_t* ptr = nullptr;
        size_t byteSize = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        bool isBgr = false;
        int directSlot = -1;
        int64_t timestampNs = 0;
        uint64_t contentHash = 0;
    };

    auto cmdUploadView = [&](VkCommandBuffer cmd, const FrameView& fv) {
        VkBuffer srcBuf = VK_NULL_HANDLE;
        if (fv.directSlot >= 0 && fv.directSlot < static_cast<int>(kDirectSlots)) {
            srcBuf = directBufs[fv.directSlot].buffer;
        } else {
            ensureFallbackStaging(fv.byteSize);
            std::memcpy(fallbackStaging.mapped, fv.ptr, fv.byteSize);
            srcBuf = fallbackStaging.buffer;
        }
        // Wait for earlier compute/fragment reads of rawInputImg before overwriting it (WAR)
        VulkanContext::cmdTransitionImage(cmd, rawInputImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                          VK_PIPELINE_STAGE_TRANSFER_BIT,
                                          0, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {rawInputImg.width, rawInputImg.height, 1};
        vkCmdCopyBufferToImage(cmd, srcBuf, rawInputImg.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        VulkanContext::cmdTransitionImage(cmd, rawInputImg, VK_IMAGE_LAYOUT_GENERAL,
                                          VK_PIPELINE_STAGE_TRANSFER_BIT,
                                          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                          VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    };

    FrameView activeView{frame.rgba.data(), frame.rgba.size(), frame.width, frame.height,
                         frame.isBgr, -1, frame.timestampNs, frame.contentHash};
    std::array<FrameView, 2> queuedViews{};
    std::array<CapturedFrame, 2> queuedFrames{};
    int queueCount = 0;

    if (useFg) {
        Lsfg3Config lcfg;
        lcfg.width = curW;
        lcfg.height = curH;
        lcfg.cropLeft = static_cast<uint32_t>(std::max(0, m_profile.cropLeft));
        lcfg.cropTop = static_cast<uint32_t>(std::max(0, m_profile.cropTop));
        lcfg.flowScale = static_cast<float>(m_profile.fgFlowScale);
        lcfg.performanceMode = m_profile.fgPerformance;
        // shortcut: capture is always 8-bit SDR, which HdrSupport makes the luma pass read as scRGB (c/7.5, then
        // gamma 1/2.2; --test-lsfg error was lower with it off in 5 of 6 cases). Honor m_profile.hdrSupport
        // again once an HDR (FP16/10-bit) capture path exists.
        lcfg.hdrSupport = false;
        if (!m_lsfg3.init(m_vk, m_dll, lcfg, &err)) {
            destroyAllDirect();
            m_vk.destroyBuffer(fallbackStaging);
            m_vk.destroyImage(rawInputImg);
            m_running.store(false);
            emit sessionStopped(QString::fromStdString("LSFG3 init failed: " + err));
            return;
        }
        for (int p = 0; p < 2; ++p) {
            VkCommandBuffer cmd = m_vk.beginSingleTimeCommands();
            if (p == 0) cmdUploadView(cmd, activeView);
            m_lsfg3.pushFrame(cmd, rawInputImg.view);
            m_vk.endSingleTimeCommands(cmd);
        }
    } else {
        VkCommandBuffer cmd = m_vk.beginSingleTimeCommands();
        cmdUploadView(cmd, activeView);
        m_vk.endSingleTimeCommands(cmd);
    }

    if (!m_scaler.init(m_vk, static_cast<uint32_t>(mon.width), static_cast<uint32_t>(mon.height), m_profile, &err)) {
        destroyAllDirect();
        m_vk.destroyBuffer(fallbackStaging);
        m_vk.destroyImage(rawInputImg);
        m_running.store(false);
        emit sessionStopped(QString::fromStdString("Scaler init failed: " + err));
        return;
    }

    m_capture->setDirectRing(directSlots.data(), kDirectSlots);

    if (m_profile.hideCursor) m_cursor.hide();

    emit statusUpdated(QString("Resolution: %1x%2 -> %3x%4 (%5)")
                           .arg(curW).arg(curH).arg(mon.width).arg(mon.height)
                           .arg(QString::fromStdString(m_vk.deviceName())));

    // Trimmed-mean tracker over last 8 capture intervals (insertion sort -> zero GCC -Warray-bounds)
    std::array<double, 8> dtHist{};
    dtHist.fill(1.0 / 60.0);
    size_t dtHistIdx = 0;
    size_t dtHistCnt = 0;
    double avgCapDt = 1.0 / 60.0;

    auto recordCapInterval = [&](double dt) {
        if (dt <= 0.004 || dt >= 0.15) return;
        dtHist[dtHistIdx] = dt;
        dtHistIdx = (dtHistIdx + 1) % dtHist.size();
        dtHistCnt = std::min(dtHistCnt + 1, dtHist.size());
        const size_t n = std::clamp<size_t>(dtHistCnt, 1, dtHist.size());
        std::array<double, 8> sorted = dtHist;
        for (size_t i = 1; i < n; ++i) {
            const double key = sorted[i];
            size_t j = i;
            while (j > 0 && sorted[j - 1] > key) {
                sorted[j] = sorted[j - 1];
                --j;
            }
            sorted[j] = key;
        }
        double rawAvgDt = avgCapDt;
        if (n >= 4) {
            double sum = 0.0;
            for (size_t i = 1; i + 1 < n; ++i) sum += sorted[i];
            rawAvgDt = std::clamp(sum / static_cast<double>(n - 2), 1.0 / 240.0, 1.0 / 8.0);
        } else {
            double sum = 0.0;
            for (size_t i = 0; i < n; ++i) sum += sorted[i];
            rawAvgDt = std::clamp(sum / static_cast<double>(n), 1.0 / 240.0, 1.0 / 8.0);
        }

        // Standard-cadence soft lock: snaps within +/-3.5% of cinema/video/game rates for quartz-stable pacing
        static constexpr double kStdRates[] = {
            23.976, 24.0, 25.0, 29.97, 30.0, 48.0, 50.0, 59.94, 60.0, 72.0, 90.0, 120.0
        };
        const double rawFps = 1.0 / rawAvgDt;
        double lockedDt = rawAvgDt;
        for (double r : kStdRates) {
            if (std::abs(rawFps - r) / r <= 0.035) {
                lockedDt = 0.75 * (1.0 / r) + 0.25 * rawAvgDt;
                break;
            }
        }
        avgCapDt = lockedDt;
    };

    CapturedFrame pollFrame;
    int lastSubmittedSlot = -1;
    int64_t lastCapTsNs = frame.timestampNs;

    auto pushToQueue = [&](const FrameView& fv) {
        auto storeAt = [&](int idx) {
            if (fv.directSlot < 0) {
                std::swap(queuedFrames[idx], pollFrame);
                queuedViews[idx] = {queuedFrames[idx].rgba.data(), queuedFrames[idx].rgba.size(),
                                    queuedFrames[idx].width, queuedFrames[idx].height,
                                    queuedFrames[idx].isBgr, -1,
                                    queuedFrames[idx].timestampNs, queuedFrames[idx].contentHash};
            } else {
                queuedViews[idx] = fv;
            }
        };
        if (queueCount < 2) {
            storeAt(queueCount++);
        } else {
            // Queue full (2 pending): keep newest frames without blocking PipeWire
            if (queuedViews[1].directSlot < 0) {
                std::swap(queuedFrames[0], queuedFrames[1]);
                queuedViews[0] = {queuedFrames[0].rgba.data(), queuedFrames[0].rgba.size(),
                                  queuedFrames[0].width, queuedFrames[0].height,
                                  queuedFrames[0].isBgr, -1,
                                  queuedFrames[0].timestampNs, queuedFrames[0].contentHash};
            } else {
                queuedViews[0] = queuedViews[1];
            }
            storeAt(1);
        }
    };

    auto popFromQueueToActive = [&]() {
        if (queuedViews[0].directSlot < 0) {
            std::swap(frame, queuedFrames[0]);
            activeView = {frame.rgba.data(), frame.rgba.size(), frame.width, frame.height,
                          frame.isBgr, -1, frame.timestampNs, frame.contentHash};
        } else {
            activeView = queuedViews[0];
        }
        if (queueCount == 2) {
            if (queuedViews[1].directSlot < 0) {
                std::swap(queuedFrames[0], queuedFrames[1]);
                queuedViews[0] = {queuedFrames[0].rgba.data(), queuedFrames[0].rgba.size(),
                                  queuedFrames[0].width, queuedFrames[0].height,
                                  queuedFrames[0].isBgr, -1,
                                  queuedFrames[0].timestampNs, queuedFrames[0].contentHash};
            } else {
                queuedViews[0] = queuedViews[1];
            }
            queuedViews[1] = {};
            queueCount = 1;
        } else {
            queuedViews[0] = {};
            queueCount = 0;
        }
    };

    auto fpsTimer = Clock::now();
    int capCount = 0;
    std::vector<double> presentIntervalsMs;
    presentIntervalsMs.reserve(512);
    Clock::time_point lastPresentTime{};
    int outCount = 0;
    uint64_t totalCaptured = 1;
    int capFps = 60;
    int outFps = useFg ? (m_profile.fgMode == "Adaptive" ? m_profile.fgTargetFps : 60 * m_profile.fgMultiplier) : 60;
    m_overlay.setHudStats(capFps, outFps, m_profile.drawFps);

    auto lastCapTime = Clock::now();
    auto lastTickTime = lastCapTime;
    const bool adaptive = (m_profile.fgMode == "Adaptive");
    // A target within 0.2% of the panel rate (144 on a 144.06 Hz panel) runs at the measured rate;
    // otherwise the ticks drift against vblank and a frame repeats every ~16 s.
    const double targetHz = std::max(30, m_profile.fgTargetFps);
    const auto targetOutDt = std::chrono::duration<double>(
        1.0 / (std::abs(targetHz - mon.refreshHz) < 0.002 * mon.refreshHz ? mon.refreshHz : targetHz));
    // Output faster than the panel refresh is dropped or tears. 60.0 is also DisplayInfo's
    // fallback when detection fails, so only cap on a detected high-refresh panel.
    // Vsync 1/2 and 1/3 cap the output at that fraction of the refresh rate.
    const int vsyncDiv = m_profile.syncMode == "Vsync 1/2" ? 2 : (m_profile.syncMode == "Vsync 1/3" ? 3 : 1);
    const auto minOutDt = std::chrono::duration<double>(
        (vsyncDiv > 1 || mon.refreshHz > 60.5) ? vsyncDiv / mon.refreshHz : 0.0);
    auto nextPresent = Clock::now();

    double displayPhase = 1.0;
    bool heldStatic = true;
    bool staticShown = false; // the final real frame of a static scene is on screen; nothing to redraw
    bool pendingPush = false;
    // Queue target 0 (games): each new frame is stepped to in as many ticks as fit before the next one is due, the
    // last being the real frame itself. The elastic clock used otherwise is smoother but a full source frame behind.
    const bool lowLatency = m_profile.queueTarget <= 0;
    int frameTicks = 1, frameTick = 0;

    bool canBypassScaler = (m_profile.scalingType == "Off") &&
                           m_profile.cropLeft == 0 && m_profile.cropTop == 0 &&
                           m_profile.cropRight == 0 && m_profile.cropBottom == 0 &&
                           curW == static_cast<uint32_t>(mon.width) &&
                           curH == static_cast<uint32_t>(mon.height);

    // Draws the window where it really is, so that clicks land on what is shown. Mutter's image is as large as the
    // monitor with the window in its top left corner, so this only fits while the scaler keeps the size 1:1.
    // With a custom factor just the window is enlarged, in the middle of the monitor.
    auto place = [&](const LocatedWindow& p) {
        const bool monitorSized = curW == static_cast<uint32_t>(mon.width) && curH == static_cast<uint32_t>(mon.height) &&
                                  m_profile.cropLeft == 0 && m_profile.cropTop == 0 &&
                                  m_profile.cropRight == 0 && m_profile.cropBottom == 0;
        const bool enlarge = m_profile.scalingType != "Off" && m_profile.scalingMode == "Custom";
        Profile scaled = m_profile;
        if (monitorSized && enlarge) {
            scaled.cropLeft = std::max(0, p.x - p.bufferX);
            scaled.cropTop = std::max(0, p.y - p.bufferY);
            scaled.cropRight = std::max(0, mon.width - scaled.cropLeft - p.width);
            scaled.cropBottom = std::max(0, mon.height - scaled.cropTop - p.height);
        }
        m_scaler.updateProfile(scaled);
        if (!monitorSized || enlarge) {
            m_overlay.setPlacement({0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 1.0f});
        } else {
            auto u = [&](int x) { return static_cast<float>(x) / mon.width; };
            auto v = [&](int y) { return static_cast<float>(y) / mon.height; };
            m_overlay.setPlacement({u(p.bufferX), v(p.bufferY)}, {u(p.x), v(p.y), u(p.x + p.width), v(p.y + p.height)});
        }
    };
    uint32_t placementRevision = 0;
    uint32_t placedW = 0, placedH = 0;
    auto updatePlacement = [&]() -> bool {
        const WindowPlacement p = m_tracker.placement();
        const bool resized = placedW != curW || placedH != curH;
        if (!(m_tracker.active() || located) || (p.revision == placementRevision && !resized)) return false;
        placementRevision = p.revision;
        placedW = curW;
        placedH = curH;
        if (located) {
            place(*located);
        } else if (!p.visible) {
            m_overlay.setPlacement({0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f});
        } else {
            auto px = [&](int v, int origin) { return static_cast<int>(std::lround((v - origin) * mon.scale)); };
            const int x = px(p.x, mon.x), y = px(p.y, mon.y);
            place({px(p.bufferX, mon.x), px(p.bufferY, mon.y), x, y, px(p.x + p.width, mon.x) - x, px(p.y + p.height, mon.y) - y, 1.0f});
        }
        return true;
    };
    if (m_tracker.active()) m_overlay.setPlacement({0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}); // until the first placement

    auto handleResizeOrFormat = [&](const FrameView& fv) -> bool {
        if (fv.width == 0 || fv.height == 0 || fv.ptr == nullptr) return false;
        if (fv.width == curW && fv.height == curH && fv.isBgr == curBgr) return true;
        if (useFg && (fv.width < 128 || fv.height < 128)) return false;
        vkDeviceWaitIdle(m_vk.device());
        curW = fv.width;
        curH = fv.height;
        curBgr = fv.isBgr;
        canBypassScaler = (m_profile.scalingType == "Off") &&
                          m_profile.cropLeft == 0 && m_profile.cropTop == 0 &&
                          m_profile.cropRight == 0 && m_profile.cropBottom == 0 &&
                          curW == static_cast<uint32_t>(mon.width) &&
                          curH == static_cast<uint32_t>(mon.height);
        m_vk.destroyImage(rawInputImg);
        if (!m_vk.createImage(curW, curH, rawFmtFor(curBgr),
                              VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, rawInputImg)) {
            m_running.store(false);
            emit sessionStopped("Failed to recreate raw input texture after resize");
            return false;
        }
        if (useFg) {
            Lsfg3Config lcfg;
            lcfg.width = curW;
            lcfg.height = curH;
            lcfg.cropLeft = static_cast<uint32_t>(std::max(0, m_profile.cropLeft));
            lcfg.cropTop = static_cast<uint32_t>(std::max(0, m_profile.cropTop));
            lcfg.flowScale = static_cast<float>(m_profile.fgFlowScale);
            lcfg.performanceMode = m_profile.fgPerformance;
            lcfg.hdrSupport = false; // SDR capture, see init above
            std::string reinitErr;
            if (!m_lsfg3.init(m_vk, m_dll, lcfg, &reinitErr)) {
                m_running.store(false);
                emit sessionStopped(QString::fromStdString("LSFG3 resize re-init failed: " + reinitErr));
                return false;
            }
            VkCommandBuffer cmd = m_vk.beginSingleTimeCommands();
            cmdUploadView(cmd, fv);
            m_lsfg3.pushFrame(cmd, rawInputImg.view);
            m_vk.endSingleTimeCommands(cmd);
        }
        return true;
    };

    // Age of what is shown, from its capture until it is handed to the GPU
    int64_t prevContentNs = 0, curContentNs = 0;
    double ageSumMs = 0.0;
    int ageCount = 0;

    auto presentAsync = [&](bool doUploadAndPush, bool interpolate, float tVal) {
        if (!m_running.load()) return;
        if (doUploadAndPush) {
            prevContentNs = curContentNs;
            curContentNs = activeView.timestampNs;
        }
        if (!heldStatic && prevContentNs > 0) {
            const double shownNs = interpolate ? static_cast<double>(prevContentNs) + tVal * static_cast<double>(curContentNs - prevContentNs)
                                               : static_cast<double>(curContentNs);
            ageSumMs += (static_cast<double>(Clock::now().time_since_epoch().count()) - shownNs) * 1e-6;
            ++ageCount;
        }
        if (doUploadAndPush && activeView.directSlot >= 0) {
            lastSubmittedSlot = activeView.directSlot;
        }
        m_overlay.renderAndPresent([&](VkCommandBuffer cmd, uint32_t) -> const VulkanImage& {
            if (doUploadAndPush) {
                cmdUploadView(cmd, activeView);
                if (useFg && m_lsfg3.initialized()) {
                    m_lsfg3.pushFrame(cmd, rawInputImg.view);
                }
            }
            if (useFg && interpolate && m_lsfg3.initialized()) {
                VulkanImage& gen = m_lsfg3.generateFrame(cmd, tVal);
                return canBypassScaler ? gen : m_scaler.run(cmd, gen);
            }
            return canBypassScaler ? rawInputImg : m_scaler.run(cmd, rawInputImg);
        });
        ++outCount;
        const auto pNow = Clock::now();
        if (lastPresentTime.time_since_epoch().count() != 0) {
            presentIntervalsMs.push_back(std::chrono::duration<double, std::milli>(pNow - lastPresentTime).count());
        }
        lastPresentTime = pNow;
    };

    while (m_running.load()) {
        m_overlay.pumpEvents();
        if (!m_capture->isRunning()) { // captured window closed
            m_running.store(false);
            emit sessionStopped(QString());
            break;
        }
        if (updatePlacement()) {
            staticShown = false;
            if (!useFg) presentAsync(false, false, 0.0f);
        }
        if (!useFg && vsyncDiv > 1 && Clock::now() < nextPresent) {
            std::this_thread::sleep_until(nextPresent);
        }

        FrameView pollView{};
        bool gotFrame = false;
        const int dSlot = m_capture->acquireLatestDirectSlot(
            lastSeq,
            activeView.directSlot,
            (queueCount >= 1) ? queuedViews[0].directSlot : -1,
            (queueCount >= 2) ? queuedViews[1].directSlot : -1,
            lastSubmittedSlot);
        if (dSlot >= 0) {
            const DirectWriteSlot& ds = directSlots[dSlot];
            pollView = {static_cast<const uint8_t*>(ds.mapped),
                        static_cast<size_t>(ds.width) * ds.height * 4u,
                        ds.width, ds.height, ds.isBgr, dSlot,
                        ds.timestampNs, ds.contentHash};
            gotFrame = true;
        } else if (m_capture->acquireLatestFrame(pollFrame, lastSeq)) {
            pollView = {pollFrame.rgba.data(), pollFrame.rgba.size(),
                        pollFrame.width, pollFrame.height, pollFrame.isBgr, -1,
                        pollFrame.timestampNs, pollFrame.contentHash};
            gotFrame = true;
        }
        if (gotFrame && (pollView.width == 0 || pollView.height == 0 || pollView.ptr == nullptr)) {
            gotFrame = false;
        }

        if (gotFrame) {
            const auto now = Clock::now();
            // True PipeWire arrival cadence (unaffected by render-thread poll jitter!)
            double dtSinceCap = std::chrono::duration<double>(now - lastCapTime).count();
            if (pollView.timestampNs > 0 && lastCapTsNs > 0 && pollView.timestampNs > lastCapTsNs) {
                dtSinceCap = static_cast<double>(pollView.timestampNs - lastCapTsNs) * 1e-9;
            }

            // O(1) duplicate check using PipeWire's cached-RAM contentHash (ZERO uncached WC reads!)
            const FrameView& refView = (queueCount > 0) ? queuedViews[queueCount - 1] : activeView;
            const bool isDuplicate = useFg && pollView.contentHash != 0 &&
                                     pollView.contentHash == refView.contentHash &&
                                     pollView.width == refView.width && pollView.height == refView.height &&
                                     dtSinceCap < 0.25;

            if (!isDuplicate) {
                recordCapInterval(dtSinceCap);
                lastCapTime = now;
                if (pollView.timestampNs > 0) lastCapTsNs = pollView.timestampNs;
                ++capCount;
                ++totalCaptured;

                if (useFg) {
                    if (!lowLatency && !pendingPush && queueCount == 0 && (heldStatic || displayPhase >= 0.85)) {
                        if (pollView.directSlot < 0) {
                            std::swap(frame, pollFrame);
                            activeView = {frame.rgba.data(), frame.rgba.size(), frame.width, frame.height,
                                          frame.isBgr, -1, frame.timestampNs, frame.contentHash};
                        } else {
                            activeView = pollView;
                        }
                        handleResizeOrFormat(activeView);
                        pendingPush = true;
                        displayPhase = heldStatic ? 0.02 : std::clamp(displayPhase - 1.0, 0.01, 0.25);
                        heldStatic = false;
                    } else {
                        pushToQueue(pollView);
                    }
                } else {
                    if (pollView.directSlot < 0) {
                        std::swap(frame, pollFrame);
                        activeView = {frame.rgba.data(), frame.rgba.size(), frame.width, frame.height,
                                      frame.isBgr, -1, frame.timestampNs, frame.contentHash};
                    } else {
                        activeView = pollView;
                    }
                    handleResizeOrFormat(activeView);
                    const auto step = std::chrono::duration_cast<Clock::duration>(minOutDt);
                    nextPresent = std::max(nextPresent, now - step) + step;
                    presentAsync(true, false, 0.0f);
                    pendingPush = false;
                }
            }
        }

        const auto now = Clock::now();

        if (useFg) {
            // Unified DLSS MFG-grade Continuous Elastic PLL for BOTH Adaptive and Fixed (2x..20x) modes:
            // - Adaptive: fixed target output cadence (1 / fgTargetFps)
            // - Fixed:    locked multiplier cadence (avgCapDt / fgMultiplier) with 2-slot FIFO jitter absorption!
            const auto stepOutDt = std::max(minOutDt, adaptive
                ? targetOutDt
                : std::chrono::duration<double>(
                      std::clamp(avgCapDt / static_cast<double>(std::clamp(m_profile.fgMultiplier, 2, 20)),
                                 1.0 / 360.0, 1.0 / 24.0)));

            const int qTarget = std::clamp(m_profile.queueTarget, 0, 2);

            if (staticShown && heldStatic && queueCount == 0) {
                // Paused video or menu: the overlay already shows this frame, so leave the GPU idle until a new one lands
                m_capture->waitForFrame(lastSeq, now + std::chrono::milliseconds(50));
                lastTickTime = nextPresent = Clock::now();
                lastPresentTime = {}; // the pause is not a stutter
            } else if (now >= nextPresent) {
                const double tickDt = std::clamp(std::chrono::duration<double>(now - lastTickTime).count(), 0.0, 0.1);
                lastTickTime = now;
                bool showPrevReal = false;

                if (lowLatency) {
                    if (queueCount > 0) {
                        if (queueCount > 1) popFromQueueToActive(); // only the newest one matters
                        popFromQueueToActive();
                        handleResizeOrFormat(activeView);
                        pendingPush = true;
                        heldStatic = false;
                        const double age = activeView.timestampNs > 0
                            ? static_cast<double>(now.time_since_epoch().count() - activeView.timestampNs) * 1e-9 : 0.0;
                        frameTicks = std::clamp(static_cast<int>(std::ceil((avgCapDt - age) / stepOutDt.count())), 1, 20);
                        frameTick = 0;
                    } else if (!heldStatic && std::chrono::duration<double>(now - lastCapTime).count() > std::max(0.08, 2.2 * avgCapDt)) {
                        heldStatic = true;
                    }
                    ++frameTick;
                    displayPhase = heldStatic ? 1.0 : std::min(1.0, static_cast<double>(frameTick) / frameTicks);
                } else if (!heldStatic) {
                    // Queue-target aware Elastic Continuous PLL:
                    // - queueTarget=0 (Oyun): ultra-low latency, drains immediately
                    // - queueTarget=1 (Video): 1-frame jitter headroom
                    // - queueTarget=2 (Film): 2-frame cinema buffer for rock-solid 24fps smoothness
                    double pllScale = 1.0;
                    if (queueCount > qTarget) {
                        pllScale = (queueCount - qTarget >= 2) ? 1.32 : (qTarget == 0 ? 1.12 : 1.18);
                    } else if (queueCount == qTarget && queueCount > 0) {
                        pllScale = 1.02;
                    } else if (queueCount == 0) {
                        if (displayPhase > 0.94) {
                            pllScale = 0.20;
                        } else if (displayPhase > 0.85) {
                            pllScale = 0.55;
                        } else if (qTarget >= 2) {
                            pllScale = 0.96; // gently build 1-frame cinema buffer
                        }
                    }

                    displayPhase += (tickDt / std::max(0.004, avgCapDt)) * pllScale;
                    if (displayPhase >= 1.0) {
                        if (queueCount > 0) {
                            popFromQueueToActive();
                            handleResizeOrFormat(activeView);
                            pendingPush = true;
                            displayPhase = std::clamp(displayPhase - 1.0, 0.01, 0.30);
                            // Integer ratio (X2, X3...) with no backlog: lock the phase to 0 so every M-th
                            // output is the real previous frame instead of a generated near-copy of it.
                            const double ratio = avgCapDt / stepOutDt.count();
                            const double m = std::round(ratio);
                            if (queueCount == 0 && m >= 2.0 && std::abs(ratio - m) < 0.02 && displayPhase < 0.5 / m) {
                                displayPhase = 0.0;
                                showPrevReal = true;
                            }
                        } else {
                            const double sinceLastCap = std::chrono::duration<double>(now - lastCapTime).count();
                            if (sinceLastCap > std::max(0.08, 2.2 * avgCapDt)) {
                                heldStatic = true;
                                displayPhase = 1.0;
                            } else {
                                displayPhase = 0.99;
                            }
                        }
                    }
                } else if (queueCount > 0) {
                    popFromQueueToActive();
                    handleResizeOrFormat(activeView);
                    pendingPush = true;
                    heldStatic = false;
                    displayPhase = 0.02;
                }

                const bool canInterp = (totalCaptured >= 2) && !heldStatic && (displayPhase < 0.97);
                const float t = static_cast<float>(std::clamp(displayPhase, 0.01, 0.97));

                if (lowLatency && frameTick > frameTicks && !heldStatic) {
                    // the next frame is late: the real one is on screen already
                } else if (showPrevReal) {
                    // rawInputImg still holds the previous real frame; the new one is uploaded next tick
                    presentAsync(false, false, 0.0f);
                } else {
                    presentAsync(pendingPush, canInterp, t);
                    pendingPush = false;
                }
                staticShown = heldStatic;

                nextPresent += std::chrono::duration_cast<Clock::duration>(stepOutDt);
                const auto afterPresent = Clock::now();
                if (nextPresent < afterPresent - std::chrono::milliseconds(4)) {
                    nextPresent = afterPresent;
                }
            } else {
                // Sleep until the next output tick, or earlier when a capture frame lands (no spin-wait)
                m_capture->waitForFrame(lastSeq, nextPresent);
            }
        } else {
            m_capture->waitForFrame(lastSeq, now + std::chrono::milliseconds(50));
        }

        const auto fpsNow = Clock::now();
        const double sec = std::chrono::duration<double>(fpsNow - fpsTimer).count();
        if (sec >= 1.0) {
            staticShown = false; // redraw a static scene once per second to keep the FPS HUD current
            capFps = static_cast<int>(std::lround(capCount / sec));
            outFps = static_cast<int>(std::lround(outCount / sec));
            capCount = 0;
            outCount = 0;
            fpsTimer = fpsNow;
            m_overlay.setHudStats(capFps, outFps, m_profile.drawFps);
            double p50 = 0.0, p99 = 0.0, pMax = 0.0;
            int hitches = 0;
            if (!presentIntervalsMs.empty()) {
                std::vector<double> s = presentIntervalsMs;
                std::sort(s.begin(), s.end());
                p50 = s[s.size() / 2];
                p99 = s[std::min(s.size() - 1, (s.size() * 99) / 100)];
                pMax = s.back();
                for (double v : s) if (v > 2.0 * p50) ++hitches;
            }
            presentIntervalsMs.clear();
            emit statusUpdated(QString("%1x%2 -> %3x%4  |  %5 / %6 FPS  |  delay=%12ms  |  frame p50=%7ms p99=%8ms max=%9ms stutter=%10%11")
                                   .arg(curW).arg(curH).arg(mon.width).arg(mon.height)
                                   .arg(capFps).arg(outFps)
                                   .arg(p50, 0, 'f', 2).arg(p99, 0, 'f', 2).arg(pMax, 0, 'f', 2)
                                   .arg(hitches).arg(m_rtPriority ? " rt" : "")
                                   .arg(ageCount > 0 ? ageSumMs / ageCount : 0.0, 0, 'f', 1));
            ageSumMs = 0.0;
            ageCount = 0;
        }
    }

    vkDeviceWaitIdle(m_vk.device());
    destroyAllDirect();
    m_vk.destroyBuffer(fallbackStaging);
    m_vk.destroyImage(rawInputImg);
}

} // namespace ls
