#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ls {

struct CapturedFrame {
    uint32_t width = 0;
    uint32_t height = 0;
    uint64_t sequence = 0;
    int64_t timestampNs = 0;
    uint64_t contentHash = 0;
    bool isBgr = false;
    std::vector<uint8_t> rgba; // tightly packed RGBA8 or BGRA8 (width * height * 4)
};

struct DirectWriteSlot {
    void* mapped = nullptr;
    size_t capacity = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    bool isBgr = false;
    uint64_t sequence = 0;
    int64_t timestampNs = 0;
    uint64_t contentHash = 0;
};

class CaptureBackend {
public:
    virtual ~CaptureBackend() = default;

    // Starts capture. For zero-picker active-window mode, targetMonitor can be empty or connector name.
    virtual bool start(bool windowMode, const std::string& monitorConnector, bool includeCursor,
                       int queueTarget, std::string* errOut) = 0;
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;

    // Copies the latest captured frame if sequence > lastSeq. Returns true if a new frame was copied.
    virtual bool acquireLatestFrame(CapturedFrame& out, uint64_t& lastSeq) = 0;

    // Optional zero-double-copy direct write into caller-owned mapped Vulkan staging buffers.
    virtual void setDirectRing(DirectWriteSlot* ringSlots, uint32_t count) {
        (void)ringSlots;
        (void)count;
    }
    virtual int acquireLatestDirectSlot(uint64_t& lastSeq, int lockedA, int lockedB, int lockedC, int lockedD = -1) {
        (void)lastSeq;
        (void)lockedA;
        (void)lockedB;
        (void)lockedC;
        (void)lockedD;
        return -1;
    }

    virtual std::string backendName() const = 0;
};

} // namespace ls
