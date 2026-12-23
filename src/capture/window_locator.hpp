#pragma once

#include "capture/capture_backend.hpp"

#include <optional>

namespace ls {

// Physical pixels on the monitor
struct LocatedWindow {
    int bufferX = 0, bufferY = 0;            // where the captured image starts
    int x = 0, y = 0, width = 0, height = 0; // the window itself; the whole monitor if nothing is around it
    float match = 0.0f;                      // 0..1, low when the two pictures were not taken at the same moment
};

// Finds the window inside a picture of the whole monitor. Both frames must have the same size, as Mutter delivers them.
std::optional<LocatedWindow> locateWindow(const CapturedFrame& window, const CapturedFrame& screen);

// Whether the captured image is a window smaller than the monitor, i.e. mostly empty on the right or at the bottom
bool isSmallWindow(const CapturedFrame& window);

} // namespace ls
