#pragma once

#include "capture/capture_backend.hpp"

#include <atomic>
#include <mutex>
#include <thread>

namespace ls {

class X11Capture : public CaptureBackend {
public:
    X11Capture() = default;
    ~X11Capture() override;

    bool start(bool windowMode, const std::string& monitorConnector, bool includeCursor,
               int queueTarget, std::string* errOut) override;
    void stop() override;
    bool isRunning() const override { return m_running.load(); }
    bool acquireLatestFrame(CapturedFrame& out, uint64_t& lastSeq) override;
    std::string backendName() const override { return "X11 / XShm"; }

private:
    void captureLoop();

    std::atomic<bool> m_running{false};
    std::thread m_thread;
    unsigned long m_targetWindow = 0;

    std::mutex m_frameMutex;
    CapturedFrame m_latestFrame;
    uint64_t m_seqCounter = 0;
};

} // namespace ls
