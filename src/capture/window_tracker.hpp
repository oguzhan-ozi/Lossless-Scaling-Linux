#pragma once

#include <QObject>
#include <cstdint>
#include <mutex>

namespace ls {

// Where the followed window is, in desktop (logical) coordinates
struct WindowPlacement {
    int bufferX = 0, bufferY = 0;            // where the captured image starts (includes the window's shadow)
    int x = 0, y = 0, width = 0, height = 0; // the window itself
    bool visible = false;                    // false while covered, minimized or being moved
    uint32_t revision = 0;
};

// Follows the focused window through our GNOME Shell extension: Wayland does not tell apps where windows are.
class WindowTracker : public QObject {
    Q_OBJECT
public:
    static constexpr const char* kPath = "/io/github/oguzhan_ozi/LosslessScalingLinux";
    static constexpr const char* kInterface = "io.github.oguzhan_ozi.LosslessScalingLinux";

    ~WindowTracker() override { stop(); }

    // Mutter window id, or 0 if the extension is not running or nothing is focused
    uint64_t start();
    void stop();
    bool active() const { return m_windowId != 0; }
    WindowPlacement placement() const; // any thread

private slots:
    void onPlacement(int bufferX, int bufferY, int x, int y, int width, int height, bool visible);

private:
    uint64_t m_windowId = 0;
    mutable std::mutex m_mutex;
    WindowPlacement m_placement;
};

} // namespace ls
