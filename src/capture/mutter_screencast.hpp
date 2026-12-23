#pragma once

#include "capture/capture_backend.hpp"
#include "capture/session_closed_relay.hpp"

#include <QDBusConnection>
#include <QString>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>

namespace ls {

class MutterScreenCast : public CaptureBackend {
public:
    MutterScreenCast();
    ~MutterScreenCast() override;

    // Records this window instead of the focused one; call before start()
    void setWindowId(uint64_t id) { m_windowId = id; }
    bool start(bool windowMode, const std::string& monitorConnector, bool includeCursor,
               int queueTarget, std::string* errOut) override;
    void stop() override;
    bool isRunning() const override { return m_running.load(); }
    bool acquireLatestFrame(CapturedFrame& out, uint64_t& lastSeq) override;
    void setDirectRing(DirectWriteSlot* ringSlots, uint32_t count) override;
    int acquireLatestDirectSlot(uint64_t& lastSeq, int lockedA, int lockedB, int lockedC, int lockedD = -1) override;
    void waitForFrame(uint64_t lastSeq, std::chrono::steady_clock::time_point deadline) override;
    std::string backendName() const override { return "Mutter ScreenCast + PipeWire"; }

    // Called from PipeWire thread
    void onStreamFormatChanged(uint32_t w, uint32_t h, uint32_t spaFormat);
    void onFrameReceived(const uint8_t* data, uint32_t stride, uint32_t w, uint32_t h, uint32_t spaFormat);
    void onStreamClosed();

    struct PwState;
private:
    std::unique_ptr<PwState> m_pw;

    QString m_dbusConnName;
    QString m_sessionPath;
    QString m_streamPath;

    std::atomic<bool> m_running{false};
    SessionClosedRelay m_closedRelay{m_running};
    int m_queueTarget = 1;
    uint64_t m_windowId = 0;

    std::mutex m_frameMutex;
    std::condition_variable m_frameCv; // signaled after each ++m_seqCounter
    CapturedFrame m_latestFrame;
    CapturedFrame m_stagingFrame;
    uint64_t m_seqCounter = 0;

    std::mutex m_directCopyMutex;
    DirectWriteSlot* m_directSlots = nullptr;
    uint32_t m_directCount = 0;
    int m_directLatest = -1;
    int m_directLockedA = -1;
    int m_directLockedB = -1;
    int m_directLockedC = -1;
    int m_directLockedD = -1;

    uint64_t m_lastContentHash = 0;
    uint32_t m_lastFrameW = 0;
    uint32_t m_lastFrameH = 0;
    int64_t m_lastUniqueNs = 0;
};

} // namespace ls
