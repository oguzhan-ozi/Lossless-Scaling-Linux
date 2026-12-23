#pragma once

#include "capture/capture_backend.hpp"
#include "capture/window_tracker.hpp"
#include "core/config.hpp"
#include "core/dll_loader.hpp"
#include "engine/lsfg3_pipeline.hpp"
#include "engine/overlay_window.hpp"
#include "engine/scaler_pipeline.hpp"
#include "engine/vulkan_context.hpp"
#include "input/cursor_controller.hpp"

#include <QObject>
#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace ls {

class ScalingSession : public QObject {
    Q_OBJECT
public:
    explicit ScalingSession(QObject* parent = nullptr);
    ~ScalingSession() override;

    bool start(const AppConfig& cfg, const Profile& profile, std::string* errOut = nullptr);
    void stop();
    bool isRunning() const { return m_running.load(); }

signals:
    void statusUpdated(const QString& text);
    void sessionStopped(const QString& errorMessage);

private:
    void renderLoop();

    AppConfig m_appCfg;
    Profile m_profile;
    DllShaders m_dll;

    std::unique_ptr<CaptureBackend> m_capture;
    std::unique_ptr<CaptureBackend> m_screen; // the whole monitor, only until the window is found in it
    VulkanContext m_vk;
    Lsfg3Pipeline m_lsfg3;
    ScalerPipeline m_scaler;
    OverlayWindow m_overlay;
    CursorController m_cursor;
    WindowTracker m_tracker;

    std::atomic<bool> m_running{false};
    bool m_rtPriority = false;
    std::thread m_thread;
};

} // namespace ls
