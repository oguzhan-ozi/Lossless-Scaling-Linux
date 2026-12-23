#include "capture/window_tracker.hpp"

#include <QDBusConnection>
#include <QDBusMessage>

namespace ls {

namespace {
QDBusMessage call(const char* method) {
    return QDBusMessage::createMethodCall("org.gnome.Shell", WindowTracker::kPath, WindowTracker::kInterface, method);
}
} // namespace

uint64_t WindowTracker::start() {
    stop();
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect("org.gnome.Shell", kPath, kInterface, "Placement", this,
                SLOT(onPlacement(int, int, int, int, int, int, bool)));
    const QDBusMessage reply = bus.call(call("Follow"), QDBus::Block, 1000);
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        m_windowId = reply.arguments().first().toULongLong();
    }
    return m_windowId;
}

void WindowTracker::stop() {
    if (!m_windowId) return;
    m_windowId = 0;
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.disconnect("org.gnome.Shell", kPath, kInterface, "Placement", this,
                   SLOT(onPlacement(int, int, int, int, int, int, bool)));
    bus.send(call("Unfollow"));
    std::lock_guard<std::mutex> lk(m_mutex);
    m_placement = {};
}

WindowPlacement WindowTracker::placement() const {
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_placement;
}

void WindowTracker::onPlacement(int bufferX, int bufferY, int x, int y, int width, int height, bool visible) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_placement = {bufferX, bufferY, x, y, width, height, visible, m_placement.revision + 1};
}

} // namespace ls
