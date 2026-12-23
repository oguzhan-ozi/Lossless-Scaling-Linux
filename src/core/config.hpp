#pragma once

#include <QString>
#include <QStringList>
#include <vector>

namespace ls {

// clipCursor, adjustCursorSpeed, vrs, resizeBeforeScaling, hdrSupport, gsyncSupport and multiDisplayMode are not
// implemented and maxFrameLatency hardly matters, so the UI does not offer them; they only survive load/save.
struct Profile {
    QString name = "Default";
    QString filters;          // comma-separated window titles / process names
    bool autoScale = false;
    int delaySeconds = 0;

    // Frame Generation
    QString fgType = "LSFG 3.1";    // "Off", "LSFG 3.1"
    QString fgMode = "Fixed";       // "Fixed", "Adaptive"
    int fgMultiplier = 2;           // 2..20
    int fgTargetFps = 120;          // Adaptive target FPS
    double fgFlowScale = 1.0;       // 0.25 .. 1.0
    bool fgPerformance = false;

    // Scaling
    QString scalingType = "Off";    // "Off", "LS1", "FSR", "NIS", "SGSR", "BCAS", "Anime4K", "xBR", "Sharp Bilinear", "Integer", "Nearest Neighbor"
    QString scalingMode = "Auto";   // "Auto", "Custom"
    QString scalingFitMode = "Aspect ratio"; // "Aspect ratio", "Fullscreen"
    double scaleFactor = 2.0;
    bool resizeBeforeScaling = false;
    int sharpness = 5;              // 0..10
    bool ls1Performance = false;
    bool fsrOptimized = false;
    QString anime4kSize = "Medium"; // "Small", "Medium", "Large", "Very Large", "Ultra Large"
    bool vrs = false;

    // Capture
    QString captureApi = "PipeWire"; // "PipeWire", "Portal", "X11"
    int queueTarget = 1;             // 0..2

    // Rendering
    QString syncMode = "Vsync";      // "Default", "Off (Allow tearing)", "Vsync", "Vsync 1/2", "Vsync 1/3"
    int maxFrameLatency = 2;         // 1..10
    bool hdrSupport = true;
    bool gsyncSupport = true;
    bool drawFps = true;

    // Cursor
    bool clipCursor = true;
    bool adjustCursorSpeed = false;
    bool hideCursor = false;
    bool scaleCursor = false;

    // GPU & Display
    QString preferredGpu = "Auto";
    QString outputDisplay = "Auto";

    // Crop Input
    int cropTop = 0;
    int cropLeft = 0;
    int cropRight = 0;
    int cropBottom = 0;

    // Behavior
    bool multiDisplayMode = false;
};

// First auto-scale profile with a filter contained in one of the window's names (title, class, process), or -1
int findAutoScaleProfile(const std::vector<Profile>& profiles, const QStringList& windowNames);

// Version in a GitHub "latest release" response if it is newer than current, else empty
QString newerReleaseVersion(const QByteArray& releaseJson, const QString& current);

struct AppConfig {
    QString dllPath;
    QString scaleHotkey = "Ctrl+Alt+S";
    QString language = "System";     // "System", "en", "tr"
    QString theme = "Dark";          // "Dark", "Light", "System"
    bool allowFp16 = true;
    bool minimizeToTray = false;
    bool closeToTray = true;
    bool startAtStartup = false;
    bool startMinimized = false;
    bool checkUpdates = true;
    bool helperOffered = false;      // the GNOME helper is offered in a dialog once, later only as a link
    QString notifiedVersion;         // last new version announced, so each one is announced once
    bool presetsSeeded = false;
    int selectedProfileIndex = 0;
    std::vector<Profile> profiles;
};

class ConfigManager {
public:
    static QString configDir();
    static QString configFilePath();
    static QString autoDetectDllPath();

    static AppConfig load();
    static bool save(const AppConfig& cfg);
    static bool exportToLsfgVkToml(const AppConfig& cfg, const Profile& activeProfile);
    static void updateAutostartDesktop(bool enabled);
};

} // namespace ls
