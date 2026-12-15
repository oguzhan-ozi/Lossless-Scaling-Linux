#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

namespace ls {

struct HotkeyBinding {
    bool ctrl = true;
    bool alt = true;
    bool shift = false;
    bool super = false;
    int keyCode = 31; // KEY_S = 31
    QString text = "Ctrl+Alt+S";

    static HotkeyBinding parse(const QString& combo);
};

class GlobalHotkey : public QObject {
    Q_OBJECT
public:
    explicit GlobalHotkey(QObject* parent = nullptr);
    ~GlobalHotkey() override;

    void setHotkey(const QString& combo);
    QString hotkey() const;

    bool start();
    void stop();

    static std::vector<std::string> probeKeyboardDevices();

signals:
    void hotkeyTriggered();

private:
    void listenLoop();
    void tryPortalGlobalShortcuts();

    HotkeyBinding m_binding;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_reloadBinding{false};
    std::thread m_thread;
};

} // namespace ls
