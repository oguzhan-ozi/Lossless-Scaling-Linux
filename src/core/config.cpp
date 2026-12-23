#include "core/config.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>
#include <QVersionNumber>

namespace ls {

namespace {

QJsonObject profileToJson(const Profile& p) {
    QJsonObject o;
    o["name"] = p.name;
    o["filters"] = p.filters;
    o["autoScale"] = p.autoScale;
    o["delaySeconds"] = p.delaySeconds;

    o["fgType"] = p.fgType;
    o["fgMode"] = p.fgMode;
    o["fgMultiplier"] = p.fgMultiplier;
    o["fgTargetFps"] = p.fgTargetFps;
    o["fgFlowScale"] = p.fgFlowScale;
    o["fgPerformance"] = p.fgPerformance;

    o["scalingType"] = p.scalingType;
    o["scalingMode"] = p.scalingMode;
    o["scalingFitMode"] = p.scalingFitMode;
    o["scaleFactor"] = p.scaleFactor;
    o["resizeBeforeScaling"] = p.resizeBeforeScaling;
    o["sharpness"] = p.sharpness;
    o["ls1Performance"] = p.ls1Performance;
    o["fsrOptimized"] = p.fsrOptimized;
    o["anime4kSize"] = p.anime4kSize;
    o["vrs"] = p.vrs;

    o["captureApi"] = p.captureApi;
    o["queueTarget"] = p.queueTarget;

    o["syncMode"] = p.syncMode;
    o["maxFrameLatency"] = p.maxFrameLatency;
    o["hdrSupport"] = p.hdrSupport;
    o["gsyncSupport"] = p.gsyncSupport;
    o["drawFps"] = p.drawFps;

    o["clipCursor"] = p.clipCursor;
    o["adjustCursorSpeed"] = p.adjustCursorSpeed;
    o["hideCursor"] = p.hideCursor;
    o["scaleCursor"] = p.scaleCursor;

    o["preferredGpu"] = p.preferredGpu;
    o["outputDisplay"] = p.outputDisplay;

    o["cropTop"] = p.cropTop;
    o["cropLeft"] = p.cropLeft;
    o["cropRight"] = p.cropRight;
    o["cropBottom"] = p.cropBottom;

    o["multiDisplayMode"] = p.multiDisplayMode;
    return o;
}

Profile profileFromJson(const QJsonObject& o) {
    Profile p;
    p.name = o.value("name").toString("Default");
    p.filters = o.value("filters").toString();
    p.autoScale = o.value("autoScale").toBool(false);
    p.delaySeconds = o.value("delaySeconds").toInt(0);

    p.fgType = o.value("fgType").toString("LSFG 3.1");
    if (p.fgType == "LSFG 3.0") p.fgType = "LSFG 3.1";
    p.fgMode = o.value("fgMode").toString("Fixed");
    p.fgMultiplier = o.value("fgMultiplier").toInt(2);
    p.fgTargetFps = o.value("fgTargetFps").toInt(120);
    p.fgFlowScale = o.value("fgFlowScale").toDouble(1.0);
    p.fgPerformance = o.value("fgPerformance").toBool(false);

    p.scalingType = o.value("scalingType").toString("Off");
    p.scalingMode = o.value("scalingMode").toString("Auto");
    p.scalingFitMode = o.value("scalingFitMode").toString("Aspect ratio");
    p.scaleFactor = o.value("scaleFactor").toDouble(2.0);
    p.resizeBeforeScaling = o.value("resizeBeforeScaling").toBool(false);
    p.sharpness = o.value("sharpness").toInt(5);
    p.ls1Performance = o.value("ls1Performance").toBool(false);
    p.fsrOptimized = o.value("fsrOptimized").toBool(false);
    p.anime4kSize = o.value("anime4kSize").toString("Medium");
    p.vrs = o.value("vrs").toBool(false);

    p.captureApi = o.value("captureApi").toString("PipeWire");
    p.queueTarget = o.value("queueTarget").toInt(1);

    p.syncMode = o.value("syncMode").toString("Vsync");
    p.maxFrameLatency = o.value("maxFrameLatency").toInt(2);
    p.hdrSupport = o.value("hdrSupport").toBool(true);
    p.gsyncSupport = o.value("gsyncSupport").toBool(true);
    p.drawFps = o.value("drawFps").toBool(true);

    p.clipCursor = o.value("clipCursor").toBool(true);
    p.adjustCursorSpeed = o.value("adjustCursorSpeed").toBool(false);
    p.hideCursor = o.value("hideCursor").toBool(false);
    p.scaleCursor = o.value("scaleCursor").toBool(false);

    p.preferredGpu = o.value("preferredGpu").toString("Auto");
    p.outputDisplay = o.value("outputDisplay").toString("Auto");

    p.cropTop = o.value("cropTop").toInt(0);
    p.cropLeft = o.value("cropLeft").toInt(0);
    p.cropRight = o.value("cropRight").toInt(0);
    p.cropBottom = o.value("cropBottom").toInt(0);

    p.multiDisplayMode = o.value("multiDisplayMode").toBool(false);
    return p;
}

} // namespace

int findAutoScaleProfile(const std::vector<Profile>& profiles, const QStringList& windowNames) {
    for (size_t i = 0; i < profiles.size(); ++i) {
        if (!profiles[i].autoScale) continue;
        for (const QString& part : profiles[i].filters.split(',')) {
            const QString filter = part.trimmed();
            if (filter.isEmpty()) continue;
            for (const QString& name : windowNames) {
                if (name.contains(filter, Qt::CaseInsensitive)) return static_cast<int>(i);
            }
        }
    }
    return -1;
}

QString newerReleaseVersion(const QByteArray& releaseJson, const QString& current) {
    QString tag = QJsonDocument::fromJson(releaseJson).object().value("tag_name").toString();
    if (tag.startsWith('v')) tag.remove(0, 1);
    const QVersionNumber latest = QVersionNumber::fromString(tag);
    // normalized: Qt orders 1.5 before 1.5.0
    return latest.normalized() > QVersionNumber::fromString(current).normalized() ? latest.toString() : QString();
}

QString ConfigManager::configDir() {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/lossless-scaling-linux";
}

QString ConfigManager::configFilePath() {
    return configDir() + "/settings.json";
}

QString ConfigManager::autoDetectDllPath() {
    const QString home = QDir::homePath();
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QString(DEFAULT_DLL_SEARCH_DIR) + "/Lossless.dll",
        appDir + "/../Lossless Scaling/Lossless.dll",
        appDir + "/../../Lossless Scaling/Lossless.dll",
        appDir + "/Lossless.dll",
        home + "/.local/share/Steam/steamapps/common/Lossless Scaling/Lossless.dll",
        home + "/.steam/steam/steamapps/common/Lossless Scaling/Lossless.dll",
        home + "/Belgeler/Lossless.dll"
    };
    for (const QString& c : candidates) {
        QFileInfo fi(c);
        if (fi.exists() && fi.isFile()) {
            return fi.canonicalFilePath();
        }
    }
    return {};
}

AppConfig ConfigManager::load() {
    AppConfig cfg;
    QFile f(configFilePath());
    if (f.open(QIODevice::ReadOnly)) {
        QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            QJsonObject o = doc.object();
            cfg.dllPath = o.value("dllPath").toString();
            cfg.scaleHotkey = o.value("scaleHotkey").toString("Ctrl+Alt+S");
            cfg.language = o.value("language").toString("System");
            cfg.theme = o.value("theme").toString("Dark");
            cfg.allowFp16 = o.value("allowFp16").toBool(true);
            cfg.minimizeToTray = o.value("minimizeToTray").toBool(false);
            cfg.closeToTray = o.value("closeToTray").toBool(true);
            cfg.startAtStartup = o.value("startAtStartup").toBool(false);
            cfg.startMinimized = o.value("startMinimized").toBool(false);
            cfg.helperOffered = o.value("helperOffered").toBool(false);
            cfg.checkUpdates = o.value("checkUpdates").toBool(true);
            cfg.notifiedVersion = o.value("notifiedVersion").toString();
            cfg.presetsSeeded = o.value("presetsSeeded").toBool(false);
            cfg.selectedProfileIndex = o.value("selectedProfileIndex").toInt(0);

            const QJsonArray arr = o.value("profiles").toArray();
            for (const QJsonValue& v : arr) {
                if (v.isObject()) {
                    cfg.profiles.push_back(profileFromJson(v.toObject()));
                }
            }
        }
    }

    if (cfg.dllPath.isEmpty() || !QFileInfo::exists(cfg.dllPath)) {
        cfg.dllPath = autoDetectDllPath();
    }
    if (cfg.profiles.empty()) {
        cfg.profiles.push_back(Profile{});
    }

    // Seed built-in preset profiles (Film, Video, Oyun) once for both new and existing users
    if (!cfg.presetsSeeded) {
        const QString baseGpu = cfg.profiles.front().preferredGpu;
        const QString baseDisp = cfg.profiles.front().outputDisplay;
        auto hasProfileNamed = [&](const QString& n) {
            for (const auto& p : cfg.profiles) {
                if (p.name.compare(n, Qt::CaseInsensitive) == 0) return true;
            }
            return false;
        };

        if (!hasProfileNamed("Film (24 FPS)")) {
            Profile film;
            film.name = "Film (24 FPS)";
            film.fgType = "LSFG 3.1";
            film.fgMode = "Adaptive";
            film.fgTargetFps = 144;
            film.fgMultiplier = 3;
            film.fgFlowScale = 0.85;
            film.fgPerformance = false;
            film.scalingType = "Off";
            film.captureApi = "PipeWire";
            film.queueTarget = 2; // 2-frame cinema buffer for rock-solid 23.976/24fps pacing
            film.syncMode = "Default";
            film.maxFrameLatency = 3;
            film.hdrSupport = true;
            film.gsyncSupport = true;
            film.drawFps = false; // clean cinema view without HUD
            film.clipCursor = false;
            film.preferredGpu = baseGpu;
            film.outputDisplay = baseDisp;
            cfg.profiles.push_back(film);
        }

        if (!hasProfileNamed("Video (YouTube)")) {
            Profile vid;
            vid.name = "Video (YouTube)";
            vid.fgType = "LSFG 3.1";
            vid.fgMode = "Adaptive";
            vid.fgTargetFps = 144;
            vid.fgMultiplier = 2;
            vid.fgFlowScale = 0.80;
            vid.fgPerformance = false;
            vid.scalingType = "Off";
            vid.captureApi = "PipeWire";
            vid.queueTarget = 1; // 1-frame jitter absorption for 30/60fps web video
            vid.syncMode = "Default";
            vid.maxFrameLatency = 2;
            vid.hdrSupport = true;
            vid.gsyncSupport = true;
            vid.drawFps = true;
            vid.clipCursor = false;
            vid.preferredGpu = baseGpu;
            vid.outputDisplay = baseDisp;
            cfg.profiles.push_back(vid);
        }

        if (!hasProfileNamed("Oyun (Performans)")) {
            Profile game;
            game.name = "Oyun (Performans)";
            game.fgType = "LSFG 3.1";
            game.fgMode = "Adaptive";
            game.fgTargetFps = 144;
            game.fgMultiplier = 2;
            game.fgFlowScale = 0.75;
            game.fgPerformance = true; // ultra-fast 0.44ms push / 0.78ms gen
            game.scalingType = "Off";
            game.captureApi = "PipeWire";
            game.queueTarget = 0; // lowest possible input latency
            game.syncMode = "Default";
            game.maxFrameLatency = 1;
            game.hdrSupport = true;
            game.gsyncSupport = true;
            game.drawFps = true;
            game.clipCursor = true;
            game.preferredGpu = baseGpu;
            game.outputDisplay = baseDisp;
            cfg.profiles.push_back(game);
        }

        cfg.presetsSeeded = true;
        save(cfg);
    }

    if (cfg.selectedProfileIndex < 0 ||
        cfg.selectedProfileIndex >= static_cast<int>(cfg.profiles.size())) {
        cfg.selectedProfileIndex = 0;
    }
    return cfg;
}

bool ConfigManager::save(const AppConfig& cfg) {
    QDir().mkpath(configDir());
    QJsonObject o;
    o["dllPath"] = cfg.dllPath;
    o["scaleHotkey"] = cfg.scaleHotkey;
    o["language"] = cfg.language;
    o["theme"] = cfg.theme;
    o["allowFp16"] = cfg.allowFp16;
    o["minimizeToTray"] = cfg.minimizeToTray;
    o["closeToTray"] = cfg.closeToTray;
    o["startAtStartup"] = cfg.startAtStartup;
    o["startMinimized"] = cfg.startMinimized;
    o["helperOffered"] = cfg.helperOffered;
    o["checkUpdates"] = cfg.checkUpdates;
    o["notifiedVersion"] = cfg.notifiedVersion;
    o["presetsSeeded"] = cfg.presetsSeeded;
    o["selectedProfileIndex"] = cfg.selectedProfileIndex;

    QJsonArray arr;
    for (const Profile& p : cfg.profiles) {
        arr.append(profileToJson(p));
    }
    o["profiles"] = arr;

    QSaveFile f(configFilePath()); // replaces the file only once fully written, so profiles survive a crash
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return f.commit();
}

bool ConfigManager::exportToLsfgVkToml(const AppConfig& cfg, const Profile& activeProfile) {
    const QString tomlDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/lsfg-vk";
    QDir().mkpath(tomlDir);
    QFile f(tomlDir + "/conf.toml");
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    QTextStream out(&f);
    out << "version = 2\n\n[global]\n";
    out << "allow_fp16 = " << (cfg.allowFp16 ? "true" : "false") << "\n";
    if (!cfg.dllPath.isEmpty()) {
        out << "dll = \"" << cfg.dllPath << "\"\n";
    }
    out << "log_level = \"info\"\n\n";

    for (const Profile& p : cfg.profiles) {
        out << "[[profile]]\n";
        out << "name = \"" << p.name << "\"\n";
        if (!p.filters.trimmed().isEmpty()) {
            const QStringList parts = p.filters.split(',', Qt::SkipEmptyParts);
            out << "active_in = [";
            for (int i = 0; i < parts.size(); ++i) {
                if (i > 0) out << ", ";
                out << "\"" << parts[i].trimmed() << "\"";
            }
            out << "]\n";
        }
        out << "multiplier = " << p.fgMultiplier << "\n";
        out << "flow_scale = " << QString::number(p.fgFlowScale, 'f', 2) << "\n";
        out << "performance_mode = " << (p.fgPerformance ? "true" : "false") << "\n";
        out << "pacing_mode = \"vsync\"\n";
        out << "override_present_mode = true\n";
        out << "preserve_swapchain_image_count = false\n\n";
    }
    Q_UNUSED(activeProfile);
    return true;
}

void ConfigManager::updateAutostartDesktop(bool enabled) {
    const QString autostartDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart";
    const QString path = autostartDir + "/lossless-scaling-linux.desktop";
    if (!enabled) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(autostartDir);
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream out(&f);
        out << "[Desktop Entry]\n"
            << "Type=Application\n"
            << "Name=Lossless Scaling\n"
            << "Exec=\"" << QCoreApplication::applicationFilePath() << "\" --start-minimized\n"
            << "Terminal=false\n"
            << "X-GNOME-Autostart-enabled=true\n";
    }
}

} // namespace ls
