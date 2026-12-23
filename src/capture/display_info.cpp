#include "capture/display_info.hpp"
#include "engine/vulkan_context.hpp"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusArgument>
#include <QGuiApplication>
#include <QScreen>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrandr.h>

#include <cmath>
#include <sstream>

namespace ls {

void DisplayInfo::installX11ErrorHandler() {
    XSetErrorHandler([](Display*, XErrorEvent*) { return 0; }); // failed calls still report through their return value
}

std::vector<std::string> DisplayInfo::enumerateGpus() {
    return VulkanContext::enumerateGpuNames();
}

std::vector<DisplayMonitor> DisplayInfo::enumerateMonitors() {
    std::vector<DisplayMonitor> out;

    // 1. Try Qt screens first (works natively on Wayland and X11)
    if (qApp) {
        const auto screens = QGuiApplication::screens();
        QScreen* prim = QGuiApplication::primaryScreen();
        for (QScreen* s : screens) {
            DisplayMonitor m;
            m.connector = s->name().toStdString();
            const QRect g = s->geometry();
            m.x = g.x();
            m.y = g.y();
            m.width = static_cast<int>(std::lround(g.width() * s->devicePixelRatio()));
            m.height = static_cast<int>(std::lround(g.height() * s->devicePixelRatio()));
            m.x11X = m.x;
            m.x11Y = m.y;
            m.x11Width = m.width;
            m.x11Height = m.height;
            m.scale = s->devicePixelRatio();
            m.refreshHz = s->refreshRate() > 1.0 ? s->refreshRate() : 60.0;
            m.primary = (s == prim);
            std::ostringstream oss;
            oss << m.connector << " (" << m.width << "x" << m.height << " @ " << static_cast<int>(std::lround(m.refreshHz)) << "Hz)";
            m.description = oss.str();
            out.push_back(std::move(m));
        }
    }

    // 2. Always query XRandR so X11/XWayland window coordinates match XWayland fractional scaling
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy) {
        Window root = DefaultRootWindow(dpy);
        XRRScreenResources* res = XRRGetScreenResourcesCurrent(dpy, root);
        if (res) {
            RROutput primaryOut = XRRGetOutputPrimary(dpy, root);
            const bool hadQt = !out.empty();
            for (int i = 0; i < res->noutput; ++i) {
                XRROutputInfo* oi = XRRGetOutputInfo(dpy, res, res->outputs[i]);
                if (!oi || oi->connection != RR_Connected || oi->crtc == None) {
                    if (oi) XRRFreeOutputInfo(oi);
                    continue;
                }
                XRRCrtcInfo* ci = XRRGetCrtcInfo(dpy, res, oi->crtc);
                if (ci && ci->width > 0 && ci->height > 0) {
                    const std::string connName = oi->name ? oi->name : "Monitor";
                    bool matched = false;
                    if (hadQt) {
                        for (auto& m : out) {
                            if (m.connector == connName) {
                                m.x11X = ci->x;
                                m.x11Y = ci->y;
                                m.x11Width = static_cast<int>(ci->width);
                                m.x11Height = static_cast<int>(ci->height);
                                matched = true;
                                break;
                            }
                        }
                    }
                    if (!hadQt && !matched) {
                        DisplayMonitor m;
                        m.connector = connName;
                        m.x = ci->x;
                        m.y = ci->y;
                        m.width = static_cast<int>(ci->width);
                        m.height = static_cast<int>(ci->height);
                        m.x11X = m.x;
                        m.x11Y = m.y;
                        m.x11Width = m.width;
                        m.x11Height = m.height;
                        m.primary = (res->outputs[i] == primaryOut);
                        double hz = 60.0;
                        for (int mIdx = 0; mIdx < res->nmode; ++mIdx) {
                            if (res->modes[mIdx].id == ci->mode && res->modes[mIdx].hTotal > 0 && res->modes[mIdx].vTotal > 0) {
                                hz = static_cast<double>(res->modes[mIdx].dotClock) /
                                     (static_cast<double>(res->modes[mIdx].hTotal) * res->modes[mIdx].vTotal);
                                break;
                            }
                        }
                        m.refreshHz = hz;
                        std::ostringstream oss;
                        oss << m.connector << " (" << m.width << "x" << m.height << " @ " << static_cast<int>(std::lround(hz)) << "Hz)";
                        m.description = oss.str();
                        out.push_back(std::move(m));
                    }
                }
                if (ci) XRRFreeCrtcInfo(ci);
                XRRFreeOutputInfo(oi);
            }
            XRRFreeScreenResources(res);
        }
        XCloseDisplay(dpy);
    }

    return out;
}

DisplayMonitor DisplayInfo::pickTargetMonitor(const std::string& preferredConnector) {
    auto mons = enumerateMonitors();
    if (mons.empty()) {
        return DisplayMonitor{"Auto", "Default (1920x1080 @ 60Hz)", 0, 0, 1920, 1080, 0, 0, 1920, 1080, 60.0, 1.0, true};
    }
    if (!preferredConnector.empty() && preferredConnector != "Auto") {
        for (const auto& m : mons) {
            if (m.connector == preferredConnector || m.description == preferredConnector) {
                return m;
            }
        }
    }
    // In Auto mode, prefer the monitor containing the current pointer in X11/XWayland space
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy) {
        Window rootRet = None, childRet = None;
        int rootX = 0, rootY = 0, winX = 0, winY = 0;
        unsigned int mask = 0;
        if (XQueryPointer(dpy, DefaultRootWindow(dpy), &rootRet, &childRet, &rootX, &rootY, &winX, &winY, &mask)) {
            for (const auto& m : mons) {
                if (rootX >= m.x11X && rootX < m.x11X + m.x11Width &&
                    rootY >= m.x11Y && rootY < m.x11Y + m.x11Height) {
                    XCloseDisplay(dpy);
                    return m;
                }
            }
        }
        XCloseDisplay(dpy);
    }
    for (const auto& m : mons) {
        if (m.primary) return m;
    }
    return mons.front();
}

ActiveWindowInfo DisplayInfo::queryActiveX11Window() {
    ActiveWindowInfo info;
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) return info;

    Window root = DefaultRootWindow(dpy);
    Atom activeAtom = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", True);
    if (activeAtom != None) {
        Atom actualType = None;
        int actualFormat = 0;
        unsigned long nitems = 0, bytesAfter = 0;
        unsigned char* prop = nullptr;
        if (XGetWindowProperty(dpy, root, activeAtom, 0, 1, False, XA_WINDOW,
                               &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
            if (nitems >= 1) {
                Window w = *reinterpret_cast<Window*>(prop);
                if (w != None && w != root) {
                    info.x11Window = static_cast<unsigned long>(w);
                    XWindowAttributes attrs{};
                    if (XGetWindowAttributes(dpy, w, &attrs)) {
                        info.width = attrs.width;
                        info.height = attrs.height;
                        Window child = None;
                        XTranslateCoordinates(dpy, w, root, 0, 0, &info.x, &info.y, &child);
                    }
                    char* name = nullptr;
                    if (XFetchName(dpy, w, &name) && name) {
                        info.title = name;
                        XFree(name);
                    }
                    XClassHint cls{};
                    if (XGetClassHint(dpy, w, &cls)) {
                        if (cls.res_class) info.wmClass = cls.res_class;
                        if (cls.res_name) XFree(cls.res_name);
                        if (cls.res_class) XFree(cls.res_class);
                    }
                    unsigned char* pidProp = nullptr;
                    if (XGetWindowProperty(dpy, w, XInternAtom(dpy, "_NET_WM_PID", False), 0, 1, False, XA_CARDINAL,
                                           &actualType, &actualFormat, &nitems, &bytesAfter, &pidProp) == Success && pidProp) {
                        if (nitems == 1) info.pid = static_cast<int>(*reinterpret_cast<unsigned long*>(pidProp));
                        XFree(pidProp);
                    }
                }
            }
            XFree(prop);
        }
    }
    XCloseDisplay(dpy);
    return info;
}

} // namespace ls
