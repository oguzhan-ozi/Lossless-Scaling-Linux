#include "input/cursor_controller.hpp"

#include <X11/Xlib.h>
#include <X11/extensions/Xfixes.h>

namespace ls {

CursorController::~CursorController() {
    restore();
}

void CursorController::apply(bool hideCursor, bool clipCursor, int rx, int ry, int rw, int rh) {
    (void)rx; (void)ry; (void)rw; (void)rh;
    if (hideCursor && !m_hidden) {
        Display* dpy = XOpenDisplay(nullptr);
        if (dpy) {
            int evBase = 0, errBase = 0;
            if (XFixesQueryExtension(dpy, &evBase, &errBase)) {
                XFixesHideCursor(dpy, DefaultRootWindow(dpy));
                XFlush(dpy);
                m_hidden = true;
            }
            XCloseDisplay(dpy);
        }
    }
    m_clipped = clipCursor;
}

void CursorController::restore() {
    if (m_hidden) {
        Display* dpy = XOpenDisplay(nullptr);
        if (dpy) {
            int evBase = 0, errBase = 0;
            if (XFixesQueryExtension(dpy, &evBase, &errBase)) {
                XFixesShowCursor(dpy, DefaultRootWindow(dpy));
                XFlush(dpy);
            }
            XCloseDisplay(dpy);
        }
        m_hidden = false;
    }
    m_clipped = false;
}

} // namespace ls
