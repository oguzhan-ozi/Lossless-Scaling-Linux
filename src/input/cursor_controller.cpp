#include "input/cursor_controller.hpp"

#include <X11/Xlib.h>
#include <X11/extensions/Xfixes.h>

namespace ls {

CursorController::~CursorController() {
    restore();
}

void CursorController::hide() {
    if (m_display) return;
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) return;
    int evBase = 0, errBase = 0;
    int major = 4, minor = 0; // HideCursor needs XFixes 4, and the server rejects requests above the negotiated version
    if (!XFixesQueryExtension(dpy, &evBase, &errBase) || !XFixesQueryVersion(dpy, &major, &minor) || major < 4) {
        XCloseDisplay(dpy);
        return;
    }
    XFixesHideCursor(dpy, DefaultRootWindow(dpy));
    XSync(dpy, False);
    m_display = dpy;
}

void CursorController::restore() {
    if (!m_display) return;
    XCloseDisplay(static_cast<Display*>(m_display));
    m_display = nullptr;
}

} // namespace ls
