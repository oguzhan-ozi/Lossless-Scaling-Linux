#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace ls {

// Fast cached-RAM visual fingerprint (strided 8x8, skips top 48px HUD strip, masks low 3 noise bits).
// Runs in ~15us on PipeWire's cached buffer so the render thread NEVER reads uncached Vulkan WC memory!
inline uint64_t computeFastFrameHash(const uint8_t* data, uint32_t stride, uint32_t w, uint32_t h) {
    uint64_t h1 = 0xcbf29ce484222325ull;
    const uint32_t yStart = (h > 96u) ? 48u : 0u;
    for (uint32_t y = yStart; y < h; y += 8u) {
        const uint8_t* row = data + static_cast<size_t>(y) * stride;
        for (uint32_t x = 0; x < w; x += 8u) {
            uint32_t px = 0;
            std::memcpy(&px, row + static_cast<size_t>(x) * 4u, 4);
            px &= 0x00F8F8F8u; // ignore alpha and +/-7 LSB dithering/compression noise
            h1 ^= static_cast<uint64_t>(px);
            h1 *= 0x100000001b3ull;
        }
    }
    h1 ^= (static_cast<uint64_t>(w) << 32) | h;
    return h1 ? h1 : 1ull;
}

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

    // Blocks until a frame newer than lastSeq is published or the deadline passes.
    // shortcut: backends without a frame signal poll every 1 ms, add a condition variable like Mutter's if one becomes the main path.
    virtual void waitForFrame(uint64_t lastSeq, std::chrono::steady_clock::time_point deadline) {
        (void)lastSeq;
        std::this_thread::sleep_until(std::min(deadline, std::chrono::steady_clock::now() + std::chrono::milliseconds(1)));
    }

    virtual std::string backendName() const = 0;
};

} // namespace ls
