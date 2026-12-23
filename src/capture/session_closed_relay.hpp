#pragma once

#include <QObject>
#include <atomic>

namespace ls {

// Receives the D-Bus "Closed" signal of a Mutter/Portal screencast session (captured window closed, sharing
// stopped from the panel, ...) and marks the capture as no longer running.
class SessionClosedRelay : public QObject {
    Q_OBJECT
public:
    explicit SessionClosedRelay(std::atomic<bool>& running) : m_running(running) {}

public slots:
    void onClosed() { m_running.store(false); }

private:
    std::atomic<bool>& m_running;
};

} // namespace ls
