#include "capture/x11_capture.hpp"
#include "capture/display_info.hpp"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <sys/ipc.h>
#include <sys/shm.h>

#include <chrono>
#include <cstring>

namespace ls {

X11Capture::~X11Capture() {
    stop();
}

bool X11Capture::start(bool windowMode, const std::string& monitorConnector, bool includeCursor,
                       int queueTarget, std::string* errOut) {
    (void)monitorConnector;
    (void)includeCursor;
    (void)queueTarget;
    stop();

    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
        if (errOut) *errOut = "Cannot open X11 display";
        return false;
    }

    m_targetWindow = DefaultRootWindow(dpy);
    if (windowMode) {
        auto active = DisplayInfo::queryActiveX11Window();
        if (active.x11Window != 0 && active.width > 0 && active.height > 0) {
            m_targetWindow = active.x11Window;
        }
    }
    XCloseDisplay(dpy);

    m_running.store(true);
    m_thread = std::thread(&X11Capture::captureLoop, this);
    return true;
}

void X11Capture::stop() {
    m_running.store(false);
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void X11Capture::captureLoop() {
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
        m_running.store(false);
        return;
    }

    Window win = static_cast<Window>(m_targetWindow);
    int curW = 0, curH = 0;
    XShmSegmentInfo shmInfo{};
    XImage* img = nullptr;
    bool hasShm = XShmQueryExtension(dpy) != 0;

    auto cleanupShm = [&]() {
        if (img) {
            XShmDetach(dpy, &shmInfo);
            XDestroyImage(img);
            shmdt(shmInfo.shmaddr);
            shmctl(shmInfo.shmid, IPC_RMID, nullptr);
            img = nullptr;
        }
    };

    while (m_running.load()) {
        XWindowAttributes attrs{};
        if (!XGetWindowAttributes(dpy, win, &attrs) || attrs.width <= 0 || attrs.height <= 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            continue;
        }

        if (hasShm && (attrs.width != curW || attrs.height != curH || !img)) {
            cleanupShm();
            curW = attrs.width;
            curH = attrs.height;
            img = XShmCreateImage(dpy, attrs.visual, attrs.depth, ZPixmap, nullptr, &shmInfo, curW, curH);
            if (img) {
                shmInfo.shmid = shmget(IPC_PRIVATE, static_cast<size_t>(img->bytes_per_line) * curH, IPC_CREAT | 0600);
                if (shmInfo.shmid >= 0) {
                    shmInfo.shmaddr = img->data = static_cast<char*>(shmat(shmInfo.shmid, nullptr, 0));
                    shmInfo.readOnly = False;
                    XShmAttach(dpy, &shmInfo);
                } else {
                    XDestroyImage(img);
                    img = nullptr;
                    hasShm = false;
                }
            }
        }

        XImage* captured = nullptr;
        bool needDestroy = false;
        if (hasShm && img) {
            if (XShmGetImage(dpy, win, img, 0, 0, AllPlanes)) {
                captured = img;
            }
        } else {
            captured = XGetImage(dpy, win, 0, 0, attrs.width, attrs.height, AllPlanes, ZPixmap);
            needDestroy = (captured != nullptr);
        }

        if (captured) {
            const uint32_t w = static_cast<uint32_t>(captured->width);
            const uint32_t h = static_cast<uint32_t>(captured->height);
            std::vector<uint8_t> rgba(static_cast<size_t>(w) * h * 4);
            for (uint32_t y = 0; y < h; ++y) {
                const uint8_t* src = reinterpret_cast<const uint8_t*>(captured->data) + y * captured->bytes_per_line;
                uint8_t* dst = rgba.data() + static_cast<size_t>(y) * w * 4;
                for (uint32_t x = 0; x < w; ++x) {
                    dst[x * 4 + 0] = src[x * 4 + 2];
                    dst[x * 4 + 1] = src[x * 4 + 1];
                    dst[x * 4 + 2] = src[x * 4 + 0];
                    dst[x * 4 + 3] = 255;
                }
            }
            {
                std::lock_guard<std::mutex> lk(m_frameMutex);
                m_latestFrame.width = w;
                m_latestFrame.height = h;
                m_latestFrame.rgba = std::move(rgba);
                m_latestFrame.sequence = ++m_seqCounter;
            }
            if (needDestroy) XDestroyImage(captured);
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }

    cleanupShm();
    XCloseDisplay(dpy);
}

bool X11Capture::acquireLatestFrame(CapturedFrame& out, uint64_t& lastSeq) {
    std::lock_guard<std::mutex> lk(m_frameMutex);
    if (m_latestFrame.sequence == 0 || m_latestFrame.sequence == lastSeq) return false;
    out = m_latestFrame;
    lastSeq = m_latestFrame.sequence;
    return true;
}

} // namespace ls
