#pragma once

#include "capture/capture_backend.hpp"
#include "capture/session_closed_relay.hpp"

#include <QString>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>

namespace ls {

class PortalScreenCast : public CaptureBackend {
public:
    // errOut of start() when the user dismissed the window picker
    static constexpr const char* kCancelled = "Window selection cancelled";

    PortalScreenCast();
    ~PortalScreenCast() override;

    bool start(bool windowMode, const std::string& monitorConnector, bool includeCursor,
               int queueTarget, std::string* errOut) override;
    void stop() override;
    bool isRunning() const override { return m_running.load(); }
    bool acquireLatestFrame(CapturedFrame& out, uint64_t& lastSeq) override;
    void waitForFrame(uint64_t lastSeq, std::chrono::steady_clock::time_point deadline) override;
    std::string backendName() const override { return "XDG Portal ScreenCast + PipeWire"; }

    void onFrameReceived(const uint8_t* data, uint32_t stride, uint32_t w, uint32_t h, uint32_t spaFormat);
    void onStreamClosed();

    struct PwState;
private:
    std::unique_ptr<PwState> m_pw;
    QString m_sessionHandle;
    // Skips the window picker on the next start; forgotten once the chosen window closes or the app exits
    static inline QString s_restoreToken;
    std::atomic<bool> m_running{false};
    SessionClosedRelay m_closedRelay{m_running};
    std::mutex m_frameMutex;
    std::condition_variable m_frameCv; // signaled after each ++m_seqCounter
    CapturedFrame m_latestFrame;
    CapturedFrame m_stagingFrame;
    uint64_t m_seqCounter = 0;
};

} // namespace ls
