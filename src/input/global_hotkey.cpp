#include "input/global_hotkey.hpp"

#include <libevdev/libevdev.h>
#include <linux/input-event-codes.h>

#include <QStringList>

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/inotify.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <string>

namespace ls {

namespace {

int nameToEvdevKey(const QString& upper) {
    if (upper.size() == 1) {
        const char ch = upper[0].toLatin1();
        switch (ch) {
            case 'A': return KEY_A; case 'B': return KEY_B; case 'C': return KEY_C;
            case 'D': return KEY_D; case 'E': return KEY_E; case 'F': return KEY_F;
            case 'G': return KEY_G; case 'H': return KEY_H; case 'I': return KEY_I;
            case 'J': return KEY_J; case 'K': return KEY_K; case 'L': return KEY_L;
            case 'M': return KEY_M; case 'N': return KEY_N; case 'O': return KEY_O;
            case 'P': return KEY_P; case 'Q': return KEY_Q; case 'R': return KEY_R;
            case 'S': return KEY_S; case 'T': return KEY_T; case 'U': return KEY_U;
            case 'V': return KEY_V; case 'W': return KEY_W; case 'X': return KEY_X;
            case 'Y': return KEY_Y; case 'Z': return KEY_Z;
            case '0': return KEY_0; case '1': return KEY_1; case '2': return KEY_2;
            case '3': return KEY_3; case '4': return KEY_4; case '5': return KEY_5;
            case '6': return KEY_6; case '7': return KEY_7; case '8': return KEY_8;
            case '9': return KEY_9;
        }
    }
    if (upper == "F1") return KEY_F1;
    if (upper == "F2") return KEY_F2;
    if (upper == "F3") return KEY_F3;
    if (upper == "F4") return KEY_F4;
    if (upper == "F5") return KEY_F5;
    if (upper == "F6") return KEY_F6;
    if (upper == "F7") return KEY_F7;
    if (upper == "F8") return KEY_F8;
    if (upper == "F9") return KEY_F9;
    if (upper == "F10") return KEY_F10;
    if (upper == "F11") return KEY_F11;
    if (upper == "F12") return KEY_F12;
    if (upper == "SPACE") return KEY_SPACE;
    if (upper == "INSERT") return KEY_INSERT;
    if (upper == "HOME") return KEY_HOME;
    if (upper == "END") return KEY_END;
    if (upper == "PAUSE") return KEY_PAUSE;
    return KEY_S;
}

struct EvDevHandle {
    int fd = -1;
    libevdev* dev = nullptr;
    std::string name;
};

std::vector<EvDevHandle> openKeyboardDevices() {
    std::vector<EvDevHandle> handles;
    DIR* dir = opendir("/dev/input");
    if (!dir) return handles;

    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        if (std::strncmp(ent->d_name, "event", 5) != 0) continue;
        std::string path = std::string("/dev/input/") + ent->d_name;
        int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;

        libevdev* dev = nullptr;
        if (libevdev_new_from_fd(fd, &dev) < 0) {
            ::close(fd);
            continue;
        }

        if (libevdev_has_event_type(dev, EV_KEY) &&
            (libevdev_has_event_code(dev, EV_KEY, KEY_S) || libevdev_has_event_code(dev, EV_KEY, KEY_SPACE))) {
            const char* nm = libevdev_get_name(dev);
            handles.push_back({fd, dev, nm ? std::string(nm) : path});
        } else {
            libevdev_free(dev);
            ::close(fd);
        }
    }
    closedir(dir);
    return handles;
}

void closeKeyboardDevices(std::vector<EvDevHandle>& handles) {
    for (auto& h : handles) {
        if (h.dev) libevdev_free(h.dev);
        if (h.fd >= 0) ::close(h.fd);
    }
    handles.clear();
}

} // namespace

HotkeyBinding HotkeyBinding::parse(const QString& combo) {
    HotkeyBinding b;
    b.ctrl = false;
    b.alt = false;
    b.shift = false;
    b.super = false;
    b.keyCode = KEY_S;
    b.text = combo.trimmed().isEmpty() ? QString("Ctrl+Alt+S") : combo.trimmed();

    const QStringList parts = b.text.split('+', Qt::SkipEmptyParts);
    for (const QString& raw : parts) {
        const QString p = raw.trimmed().toUpper();
        if (p == "CTRL" || p == "CONTROL") b.ctrl = true;
        else if (p == "ALT") b.alt = true;
        else if (p == "SHIFT") b.shift = true;
        else if (p == "SUPER" || p == "META" || p == "WIN") b.super = true;
        else b.keyCode = nameToEvdevKey(p);
    }
    return b;
}

GlobalHotkey::GlobalHotkey(QObject* parent) : QObject(parent) {
    m_binding = HotkeyBinding::parse("Ctrl+Alt+S");
}

GlobalHotkey::~GlobalHotkey() {
    stop();
}

void GlobalHotkey::setHotkey(const QString& combo) {
    std::lock_guard<std::mutex> lk(m_bindingMutex);
    m_binding = HotkeyBinding::parse(combo);
}

QString GlobalHotkey::hotkey() const {
    std::lock_guard<std::mutex> lk(m_bindingMutex);
    return m_binding.text;
}

std::vector<std::string> GlobalHotkey::probeKeyboardDevices() {
    std::vector<std::string> out;
    auto handles = openKeyboardDevices();
    for (const auto& h : handles) out.push_back(h.name);
    closeKeyboardDevices(handles);
    return out;
}

bool GlobalHotkey::start() {
    if (m_running.load()) return true;
    m_running.store(true);
    m_thread = std::thread(&GlobalHotkey::listenLoop, this);
    return true;
}

void GlobalHotkey::stop() {
    m_running.store(false);
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void GlobalHotkey::listenLoop() {
    auto handles = openKeyboardDevices();
    // Hotplug: udev creates the node first and grants access a moment later (IN_ATTRIB)
    const int ino = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (ino >= 0) ::inotify_add_watch(ino, "/dev/input", IN_CREATE | IN_ATTRIB | IN_DELETE);
    bool rescan = false;

    bool lCtrl = false, rCtrl = false;
    bool lAlt = false, rAlt = false;
    bool lShift = false, rShift = false;
    bool lSuper = false, rSuper = false;
    auto lastFire = std::chrono::steady_clock::now() - std::chrono::seconds(2);

    while (m_running.load()) {
        if (rescan) {
            rescan = false;
            std::this_thread::sleep_for(std::chrono::milliseconds(300)); // one plug causes a burst of events
            char buf[4096];
            while (ino >= 0 && ::read(ino, buf, sizeof(buf)) > 0) {}
            closeKeyboardDevices(handles);
            handles = openKeyboardDevices();
            lCtrl = rCtrl = lAlt = rAlt = lShift = rShift = lSuper = rSuper = false;
        }

        std::vector<pollfd> pfds(handles.size());
        for (size_t i = 0; i < handles.size(); ++i) {
            pfds[i].fd = handles[i].fd;
            pfds[i].events = POLLIN;
            pfds[i].revents = 0;
        }
        pfds.push_back({ino, POLLIN, 0}); // poll ignores it if inotify is unavailable (fd -1)

        int ret = ::poll(pfds.data(), static_cast<nfds_t>(pfds.size()), 150);
        if (ret <= 0) continue;

        if (pfds.back().revents) rescan = true;

        HotkeyBinding bind;
        {
            std::lock_guard<std::mutex> lk(m_bindingMutex);
            bind = m_binding;
        }

        for (size_t i = 0; i < handles.size(); ++i) {
            if (pfds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) { // unplugged: poll would return at once forever
                rescan = true;
                continue;
            }
            if (!(pfds[i].revents & POLLIN)) continue;
            struct input_event ev{};
            int rc = 0;
            while ((rc = libevdev_next_event(handles[i].dev, LIBEVDEV_READ_FLAG_NORMAL, &ev)) == LIBEVDEV_READ_STATUS_SUCCESS ||
                   rc == LIBEVDEV_READ_STATUS_SYNC) {
                if (ev.type != EV_KEY) continue;
                const bool down = (ev.value != 0);
                switch (ev.code) {
                    case KEY_LEFTCTRL:  lCtrl = down; break;
                    case KEY_RIGHTCTRL: rCtrl = down; break;
                    case KEY_LEFTALT:   lAlt = down; break;
                    case KEY_RIGHTALT:  rAlt = down; break;
                    case KEY_LEFTSHIFT: lShift = down; break;
                    case KEY_RIGHTSHIFT:rShift = down; break;
                    case KEY_LEFTMETA:  lSuper = down; break;
                    case KEY_RIGHTMETA: rSuper = down; break;
                    default:
                        if (ev.value == 1 && static_cast<int>(ev.code) == bind.keyCode) {
                            const bool ctrlOk  = ((lCtrl || rCtrl) == bind.ctrl);
                            const bool altOk   = ((lAlt || rAlt) == bind.alt);
                            const bool shiftOk = ((lShift || rShift) == bind.shift);
                            const bool superOk = ((lSuper || rSuper) == bind.super);
                            if (ctrlOk && altOk && shiftOk && superOk) {
                                auto now = std::chrono::steady_clock::now();
                                if (now - lastFire > std::chrono::milliseconds(250)) {
                                    lastFire = now;
                                    emit hotkeyTriggered();
                                }
                            }
                        }
                        break;
                }
            }
        }
    }

    closeKeyboardDevices(handles);
    if (ino >= 0) ::close(ino);
}

} // namespace ls
