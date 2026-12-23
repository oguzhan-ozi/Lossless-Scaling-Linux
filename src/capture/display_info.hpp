#pragma once

#include <string>
#include <vector>

namespace ls {

struct DisplayMonitor {
    std::string connector;   // e.g. "eDP-1"
    std::string description; // e.g. "eDP-1 (1920x1080 @ 144Hz)"
    int x = 0;
    int y = 0;
    int width = 1920;
    int height = 1080;
    int x11X = 0;
    int x11Y = 0;
    int x11Width = 1920;
    int x11Height = 1080;
    double refreshHz = 60.0;
    double scale = 1.0; // physical pixels per desktop unit; x and y are desktop units, width and height physical
    bool primary = false;
};

struct ActiveWindowInfo {
    unsigned long x11Window = 0;
    std::string title;
    std::string wmClass;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    int pid = 0; // from _NET_WM_PID, 0 if unknown
};

class DisplayInfo {
public:
    // Xlib's default handler exits the whole process, e.g. when a window we look at closes in between two calls
    static void installX11ErrorHandler();
    static std::vector<std::string> enumerateGpus();
    static std::vector<DisplayMonitor> enumerateMonitors();
    static DisplayMonitor pickTargetMonitor(const std::string& preferredConnector);
    static ActiveWindowInfo queryActiveX11Window();
};

} // namespace ls
