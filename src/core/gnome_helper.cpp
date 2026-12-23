#include "core/gnome_helper.hpp"
#include "capture/window_tracker.hpp"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace ls {

namespace {

const QString kUuid = "lossless-scaling-linux@oguzhan-ozi.github.io";

QString installDir() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/gnome-shell/extensions/" + kUuid;
}

QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

bool writeFiles() {
    if (!QDir().mkpath(installDir())) return false;
    for (const char* name : {"metadata.json", "extension.js"}) {
        QSaveFile f(installDir() + "/" + name);
        if (!f.open(QIODevice::WriteOnly)) return false;
        f.write(readFile(QString(":/gnome-extension/") + name).toUtf8());
        if (!f.commit()) return false;
    }
    return true;
}

// Empty on failure, otherwise a GVariant list: ['a', 'b'] or @as []
QString gsettings(const QStringList& args, bool* ok = nullptr) {
    QProcess p;
    p.start("gsettings", args);
    const bool done = p.waitForFinished(3000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (ok) *ok = done;
    return done ? QString::fromUtf8(p.readAllStandardOutput()).trimmed() : QString();
}

QString enabledExtensions() {
    return gsettings({"get", "org.gnome.shell", "enabled-extensions"});
}

} // namespace

GnomeHelper::State GnomeHelper::state() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (qgetenv("XDG_SESSION_TYPE") != "wayland" || !bus.interface() ||
        !bus.interface()->isServiceRegistered("org.gnome.Mutter.ScreenCast")) {
        return State::NotNeeded;
    }
    const QDBusMessage reply = bus.call(QDBusMessage::createMethodCall(
        "org.gnome.Shell", WindowTracker::kPath, "org.freedesktop.DBus.Introspectable", "Introspect"), QDBus::Block, 1000);
    if (reply.type() == QDBusMessage::ReplyMessage &&
        reply.arguments().value(0).toString().contains(WindowTracker::kInterface)) {
        return State::Running;
    }
    return QFile::exists(installDir() + "/extension.js") && enabledExtensions().contains("'" + kUuid + "'")
               ? State::NeedsRelogin : State::Missing;
}

bool GnomeHelper::install() {
    QString list = enabledExtensions();
    if (!list.endsWith(']') || !writeFiles()) return false;
    if (list.contains("'" + kUuid + "'")) return true;
    list.chop(1);
    list += (list.endsWith('[') ? "'" : ", '") + kUuid + "']";
    bool ok = false;
    gsettings({"set", "org.gnome.shell", "enabled-extensions", list}, &ok);
    return ok;
}

void GnomeHelper::updateInstalled() {
    const QString installed = readFile(installDir() + "/extension.js");
    if (!installed.isEmpty() && (installed != readFile(":/gnome-extension/extension.js") ||
                                 readFile(installDir() + "/metadata.json") != readFile(":/gnome-extension/metadata.json"))) {
        writeFiles();
    }
}

} // namespace ls
