#pragma once

#include "capture/capture_backend.hpp"

#include <QString>
#include <atomic>
#include <memory>
#include <mutex>

namespace ls {

class PortalScreenCast : public CaptureBackend {
public:
    PortalScreenCast();
    ~PortalScreenCast() override;

    bool start(bool windowMode, const std::string& monitorConnector, bool includeCursor,
               int queueTarget, std::string* errOut) override;
    void stop() override;
    bool isRunning() const override { return m_running.load(); }
    bool acquireLatestFrame(CapturedFrame& out, uint64_t& lastSeq) override;
    std::string backendName() const override { return "XDG Portal ScreenCast + PipeWire"; }

    void onFrameReceived(const uint8_t* data, uint32_t stride, uint32_t w, uint32_t h, uint32_t spaFormat);
    void onStreamClosed();

    struct PwState;
private:
    std::unique_ptr<PwState> m_pw;
    QString m_sessionHandle;
    QString m_restoreToken;
    std::atomic<bool> m_running{false};
    std::mutex m_frameMutex;
    CapturedFrame m_latestFrame;
    CapturedFrame m_stagingFrame;
    uint64_t m_seqCounter = 0;
};

} // namespace ls
