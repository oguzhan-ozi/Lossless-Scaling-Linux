#include "capture/mutter_screencast.hpp"

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/video/type-info.h>
#include <spa/debug/types.h>

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QEventLoop>
#include <QTimer>

#include <sys/mman.h>
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace ls {

namespace {

// Fast cached-RAM visual fingerprint (strided 8x8, skips top 48px HUD strip, masks low 3 noise bits).
// Runs in ~15us on PipeWire's cached buffer so the render thread NEVER reads uncached Vulkan WC memory!
inline uint64_t computeFastFrameHash(const uint8_t* data, uint32_t stride, uint32_t w, uint32_t h) {
    uint64_t h1 = 0xcbf29ce484222325ull;
    const uint32_t yStart = (h > 96u) ? 48u : 0u;
    for (uint32_t y = yStart; y < h; y += 8u) {
        const uint8_t* row = data + static_cast<size_t>(y) * stride;
        for (uint32_t x = 0; x < w; x += 8u) {
            uint32_t px = 0;
            std::memcpy(&px, row + static_cast<size_t>(x) * 4u, 4);
            px &= 0x00F8F8F8u; // ignore alpha and +/-7 LSB dithering/compression noise
            h1 ^= static_cast<uint64_t>(px);
            h1 *= 0x100000001b3ull;
        }
    }
    h1 ^= (static_cast<uint64_t>(w) << 32) | h;
    return h1 ? h1 : 1ull;
}

// Helper to wait for PipeWireStreamAdded signal on our dedicated DBus connection
class StreamSignalWaiter : public QObject {
    Q_OBJECT
public:
    uint32_t nodeId = 0;
    bool received = false;
    QEventLoop* loop = nullptr;

public slots:
    void onPipeWireStreamAdded(uint id) {
        nodeId = id;
        received = true;
        if (loop) loop->quit();
    }
};

} // namespace

struct StreamCallbackCtx {
    MutterScreenCast* owner = nullptr;
    MutterScreenCast::PwState* pw = nullptr;
};

struct MutterScreenCast::PwState {
    pw_thread_loop* threadLoop = nullptr;
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_stream* stream = nullptr;
    spa_hook streamListener{};
    spa_video_info_raw videoInfo{};
    bool hasFormat = false;
    StreamCallbackCtx cbCtx{};
};

namespace {

void cbStateChanged(void* userdata, enum pw_stream_state oldState, enum pw_stream_state state, const char* error) {
    Q_UNUSED(oldState);
    Q_UNUSED(error);
    auto* ctx = static_cast<StreamCallbackCtx*>(userdata);
    if (state == PW_STREAM_STATE_ERROR) {
        ctx->owner->onStreamClosed();
    }
}

void cbParamChanged(void* userdata, uint32_t id, const struct spa_pod* param) {
    auto* ctx = static_cast<StreamCallbackCtx*>(userdata);
    if (!param || id != SPA_PARAM_Format) return;
    struct spa_video_info_raw info{};
    if (spa_format_video_raw_parse(param, &info) < 0) return;
    ctx->pw->videoInfo = info;
    ctx->pw->hasFormat = true;
    ctx->owner->onStreamFormatChanged(info.size.width, info.size.height, info.format);

    // Negotiate buffers: prefer MemPtr / MemFd (fallback DmaBuf)
    uint8_t buf[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    const struct spa_pod* params[1];
    params[0] = static_cast<const struct spa_pod*>(spa_pod_builder_add_object(
        &b,
        SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
        SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(
            (1 << SPA_DATA_MemPtr) | (1 << SPA_DATA_MemFd) | (1 << SPA_DATA_DmaBuf))
    ));
    pw_stream_update_params(ctx->pw->stream, params, 1);
}

void cbProcess(void* userdata) {
    auto* ctx = static_cast<StreamCallbackCtx*>(userdata);
    struct pw_buffer* b = nullptr;
    // Drain queue to get the latest frame (lowest latency)
    struct pw_buffer* latest = nullptr;
    while ((b = pw_stream_dequeue_buffer(ctx->pw->stream)) != nullptr) {
        if (latest) pw_stream_queue_buffer(ctx->pw->stream, latest);
        latest = b;
    }
    if (!latest) return;

    if (ctx->pw->hasFormat && latest->buffer && latest->buffer->n_datas > 0) {
        const struct spa_data& d = latest->buffer->datas[0];
        const uint32_t w = ctx->pw->videoInfo.size.width;
        const uint32_t h = ctx->pw->videoInfo.size.height;
        const uint32_t stride = (d.chunk && d.chunk->stride > 0)
                                    ? static_cast<uint32_t>(d.chunk->stride)
                                    : (w * 4u);
        const uint32_t offset = d.chunk ? d.chunk->offset : 0u;
        const uint32_t size = d.chunk ? d.chunk->size : 0u;

        if (w > 0 && h > 0 && (d.type == SPA_DATA_MemPtr || d.type == SPA_DATA_MemFd || d.type == SPA_DATA_DmaBuf)) {
            const uint8_t* ptr = nullptr;
            void* mapped = nullptr;
            size_t mapLen = 0;

            if (d.data != nullptr) {
                ptr = static_cast<const uint8_t*>(d.data) + offset;
            } else if (d.fd >= 0 && d.maxsize > 0) {
                mapLen = d.maxsize;
                mapped = mmap(nullptr, mapLen, PROT_READ, MAP_SHARED, d.fd, 0);
                if (mapped != MAP_FAILED) {
                    ptr = static_cast<const uint8_t*>(mapped) + offset;
                } else {
                    mapped = nullptr;
                }
            }

            if (ptr && (size == 0 || offset + static_cast<size_t>(stride) * h <= d.maxsize || d.data != nullptr)) {
                ctx->owner->onFrameReceived(ptr, stride, w, h, ctx->pw->videoInfo.format);
            }

            if (mapped) {
                munmap(mapped, mapLen);
            }
        }
    }

    pw_stream_queue_buffer(ctx->pw->stream, latest);
}

const struct pw_stream_events kStreamEvents = {
    PW_VERSION_STREAM_EVENTS,
    nullptr, // destroy
    cbStateChanged,
    nullptr, // control_info
    nullptr, // io_changed
    cbParamChanged,
    nullptr, // add_buffer
    nullptr, // remove_buffer
    cbProcess,
    nullptr, // drained
    nullptr  // command
};

} // namespace

MutterScreenCast::MutterScreenCast() = default;

MutterScreenCast::~MutterScreenCast() {
    stop();
}

void MutterScreenCast::onStreamFormatChanged(uint32_t w, uint32_t h, uint32_t spaFormat) {
    Q_UNUSED(w);
    Q_UNUSED(h);
    Q_UNUSED(spaFormat);
}

void MutterScreenCast::onStreamClosed() {
    m_running.store(false);
}

void MutterScreenCast::setDirectRing(DirectWriteSlot* ringSlots, uint32_t count) {
    std::lock_guard<std::mutex> dlk(m_directCopyMutex);
    std::lock_guard<std::mutex> lk(m_frameMutex);
    m_directSlots = ringSlots;
    m_directCount = count;
    m_directLatest = -1;
    m_directLockedA = -1;
    m_directLockedB = -1;
    m_directLockedC = -1;
    m_directLockedD = -1;
    m_lastContentHash = 0;
    m_lastFrameW = 0;
    m_lastFrameH = 0;
    m_lastUniqueNs = 0;
}

int MutterScreenCast::acquireLatestDirectSlot(uint64_t& lastSeq, int lockedA, int lockedB, int lockedC, int lockedD) {
    std::lock_guard<std::mutex> lk(m_frameMutex);
    m_directLockedA = lockedA;
    m_directLockedB = lockedB;
    m_directLockedC = lockedC;
    m_directLockedD = lockedD;
    if (!m_directSlots || m_directLatest < 0) return -1;
    const uint64_t seq = m_directSlots[m_directLatest].sequence;
    if (seq <= lastSeq || m_directSlots[m_directLatest].width == 0 || m_directSlots[m_directLatest].height == 0) {
        return -1;
    }
    lastSeq = seq;
    return m_directLatest;
}

void MutterScreenCast::onFrameReceived(const uint8_t* data, uint32_t stride, uint32_t w, uint32_t h, uint32_t spaFormat) {
    if (!data || w == 0 || h == 0) return;

    const int64_t nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                              std::chrono::steady_clock::now().time_since_epoch())
                              .count();
    const uint64_t contentHash = computeFastFrameHash(data, stride, w, h);

    // Skip duplicate PipeWire callbacks before copying 8MB into PCIe Write-Combining Vulkan memory!
    if (m_lastContentHash != 0 && contentHash == m_lastContentHash &&
        w == m_lastFrameW && h == m_lastFrameH &&
        (nowNs - m_lastUniqueNs) < 250'000'000LL) {
        return;
    }
    m_lastContentHash = contentHash;
    m_lastFrameW = w;
    m_lastFrameH = h;
    m_lastUniqueNs = nowNs;

    const bool isBgr = (spaFormat == SPA_VIDEO_FORMAT_BGRA || spaFormat == SPA_VIDEO_FORMAT_BGRx);
    const size_t rowBytes = static_cast<size_t>(w) * 4;
    const size_t totalBytes = rowBytes * h;

    // Fast path: write ONCE directly into mapped Vulkan staging buffer (100% write-only WC burst!)
    {
        std::lock_guard<std::mutex> dlk(m_directCopyMutex);
        if (m_directSlots && m_directCount >= 5) {
            int chosen = -1;
            {
                std::lock_guard<std::mutex> lk(m_frameMutex);
                const uint32_t start = (m_directLatest >= 0) ? static_cast<uint32_t>(m_directLatest + 1) % m_directCount : 0u;
                for (uint32_t off = 0; off < m_directCount; ++off) {
                    const int s = static_cast<int>((start + off) % m_directCount);
                    if (s != m_directLatest && s != m_directLockedA && s != m_directLockedB &&
                        s != m_directLockedC && s != m_directLockedD &&
                        m_directSlots[s].mapped && totalBytes <= m_directSlots[s].capacity) {
                        chosen = s;
                        break;
                    }
                }
            }
            if (chosen >= 0) {
                uint8_t* dst = static_cast<uint8_t*>(m_directSlots[chosen].mapped);
                if (stride == rowBytes) {
                    std::memcpy(dst, data, totalBytes);
                } else {
                    for (uint32_t y = 0; y < h; ++y) {
                        std::memcpy(dst + y * rowBytes, data + static_cast<size_t>(y) * stride, rowBytes);
                    }
                }
                std::lock_guard<std::mutex> lk(m_frameMutex);
                m_directSlots[chosen].width = w;
                m_directSlots[chosen].height = h;
                m_directSlots[chosen].isBgr = isBgr;
                m_directSlots[chosen].timestampNs = nowNs;
                m_directSlots[chosen].contentHash = contentHash;
                m_directSlots[chosen].sequence = ++m_seqCounter;
                m_directLatest = chosen;
                return;
            }
        }
    }

    // Fallback path: write into CPU staging vector without holding m_frameMutex
    m_stagingFrame.width = w;
    m_stagingFrame.height = h;
    m_stagingFrame.isBgr = isBgr;
    m_stagingFrame.timestampNs = nowNs;
    m_stagingFrame.contentHash = contentHash;
    m_stagingFrame.rgba.resize(totalBytes);
    if (stride == rowBytes) {
        std::memcpy(m_stagingFrame.rgba.data(), data, totalBytes);
    } else {
        for (uint32_t y = 0; y < h; ++y) {
            std::memcpy(m_stagingFrame.rgba.data() + y * rowBytes,
                        data + static_cast<size_t>(y) * stride, rowBytes);
        }
    }

    std::lock_guard<std::mutex> lk(m_frameMutex);
    std::swap(m_latestFrame, m_stagingFrame);
    m_latestFrame.sequence = ++m_seqCounter;
}

bool MutterScreenCast::acquireLatestFrame(CapturedFrame& out, uint64_t& lastSeq) {
    std::lock_guard<std::mutex> lk(m_frameMutex);
    if (m_latestFrame.sequence <= lastSeq || m_latestFrame.width == 0 ||
        m_latestFrame.height == 0 || m_latestFrame.rgba.empty()) {
        return false;
    }
    lastSeq = m_latestFrame.sequence;
    std::swap(out, m_latestFrame);
    // Mark swapped-out slot consumed (keep rgba capacity for next PipeWire fallback frame)
    m_latestFrame.sequence = 0;
    m_latestFrame.width = 0;
    m_latestFrame.height = 0;
    return true;
}

bool MutterScreenCast::start(bool windowMode, const std::string& monitorConnector, bool includeCursor,
                             int queueTarget, std::string* errOut) {
    stop();
    m_queueTarget = queueTarget;

    static std::atomic<int> s_connCounter{0};
    m_dbusConnName = QString("ls_mutter_sc_%1").arg(++s_connCounter);
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, m_dbusConnName);
    if (!bus.isConnected()) {
        if (errOut) *errOut = "Failed to connect to session D-Bus";
        stop();
        return false;
    }

    QDBusInterface scIface("org.gnome.Mutter.ScreenCast", "/org/gnome/Mutter/ScreenCast",
                           "org.gnome.Mutter.ScreenCast", bus);
    if (!scIface.isValid()) {
        if (errOut) *errOut = "org.gnome.Mutter.ScreenCast D-Bus service unavailable";
        stop();
        return false;
    }

    QDBusReply<QDBusObjectPath> sessReply = scIface.call("CreateSession", QVariantMap{});
    if (!sessReply.isValid()) {
        if (errOut) *errOut = ("Mutter CreateSession failed: " + sessReply.error().message()).toStdString();
        stop();
        return false;
    }
    m_sessionPath = sessReply.value().path();

    QDBusInterface sessIface("org.gnome.Mutter.ScreenCast", m_sessionPath,
                             "org.gnome.Mutter.ScreenCast.Session", bus);
    QVariantMap streamProps;
    streamProps["cursor-mode"] = QVariant::fromValue<uint>(includeCursor ? 1u : 0u);

    QDBusReply<QDBusObjectPath> streamReply;
    if (windowMode) {
        streamReply = sessIface.call("RecordWindow", streamProps);
    } else {
        QString conn = QString::fromStdString(monitorConnector);
        if (conn.isEmpty() || conn == "Auto") conn = "eDP-1";
        streamReply = sessIface.call("RecordMonitor", conn, streamProps);
    }
    if (!streamReply.isValid()) {
        if (errOut) *errOut = ("Mutter Record failed: " + streamReply.error().message()).toStdString();
        stop();
        return false;
    }
    m_streamPath = streamReply.value().path();

    // Listen for PipeWireStreamAdded
    StreamSignalWaiter waiter;
    QEventLoop loop;
    waiter.loop = &loop;
    bus.connect("org.gnome.Mutter.ScreenCast", m_streamPath,
                "org.gnome.Mutter.ScreenCast.Stream", "PipeWireStreamAdded",
                &waiter, SLOT(onPipeWireStreamAdded(uint)));

    QDBusInterface streamIface("org.gnome.Mutter.ScreenCast", m_streamPath,
                               "org.gnome.Mutter.ScreenCast.Stream", bus);
    QDBusMessage startReply = sessIface.call("Start");
    if (startReply.type() == QDBusMessage::ErrorMessage) {
        if (errOut) *errOut = ("Mutter Session.Start failed: " + startReply.errorMessage()).toStdString();
        stop();
        return false;
    }

    if (!waiter.received) {
        QTimer::singleShot(3000, &loop, &QEventLoop::quit);
        loop.exec();
    }

    if (!waiter.received || waiter.nodeId == 0) {
        if (errOut) *errOut = "Timed out waiting for PipeWireStreamAdded from Mutter";
        stop();
        return false;
    }

    // Initialize PipeWire stream
    static std::once_flag pwInitOnce;
    std::call_once(pwInitOnce, []() { pw_init(nullptr, nullptr); });

    m_pw = std::make_unique<PwState>();
    m_pw->threadLoop = pw_thread_loop_new("ls-pw-capture", nullptr);
    if (!m_pw->threadLoop) {
        if (errOut) *errOut = "pw_thread_loop_new failed";
        stop();
        return false;
    }

    m_pw->cbCtx = StreamCallbackCtx{this, m_pw.get()};
    pw_thread_loop_lock(m_pw->threadLoop);
    m_pw->context = pw_context_new(pw_thread_loop_get_loop(m_pw->threadLoop), nullptr, 0);
    m_pw->core = pw_context_connect(m_pw->context, nullptr, 0);
    if (!m_pw->core) {
        pw_thread_loop_unlock(m_pw->threadLoop);
        if (errOut) *errOut = "pw_context_connect failed";
        stop();
        return false;
    }

    pw_properties* props = pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Video",
        PW_KEY_MEDIA_CATEGORY, "Capture",
        PW_KEY_MEDIA_ROLE, "Screen",
        nullptr
    );
    m_pw->stream = pw_stream_new(m_pw->core, "lossless-scaling-capture", props);
    if (!m_pw->stream) {
        pw_thread_loop_unlock(m_pw->threadLoop);
        if (errOut) *errOut = "pw_stream_new failed";
        stop();
        return false;
    }

    pw_stream_add_listener(m_pw->stream, &m_pw->streamListener, &kStreamEvents, &m_pw->cbCtx);

    uint8_t podBuf[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(podBuf, sizeof(podBuf));
    struct spa_rectangle defRect = SPA_RECTANGLE(1920, 1080);
    struct spa_rectangle minRect = SPA_RECTANGLE(1, 1);
    struct spa_rectangle maxRect = SPA_RECTANGLE(8192, 8192);
    struct spa_fraction varFps = SPA_FRACTION(0, 1);
    struct spa_fraction defMaxFps = SPA_FRACTION(144, 1);
    struct spa_fraction minMaxFps = SPA_FRACTION(1, 1);
    struct spa_fraction maxMaxFps = SPA_FRACTION(360, 1);

    const struct spa_pod* params[1];
    params[0] = static_cast<const struct spa_pod*>(spa_pod_builder_add_object(
        &b,
        SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(
            5,
            SPA_VIDEO_FORMAT_BGRA,
            SPA_VIDEO_FORMAT_BGRA,
            SPA_VIDEO_FORMAT_RGBA,
            SPA_VIDEO_FORMAT_BGRx,
            SPA_VIDEO_FORMAT_RGBx),
        SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&defRect, &minRect, &maxRect),
        SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&varFps),
        SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&defMaxFps, &minMaxFps, &maxMaxFps)
    ));

    const int flags = PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS;
    if (pw_stream_connect(m_pw->stream, PW_DIRECTION_INPUT, waiter.nodeId,
                          static_cast<pw_stream_flags>(flags), params, 1) < 0) {
        pw_thread_loop_unlock(m_pw->threadLoop);
        if (errOut) *errOut = "pw_stream_connect failed";
        stop();
        return false;
    }

    pw_thread_loop_unlock(m_pw->threadLoop);
    if (pw_thread_loop_start(m_pw->threadLoop) < 0) {
        if (errOut) *errOut = "pw_thread_loop_start failed";
        stop();
        return false;
    }

    m_running.store(true);
    return true;
}

void MutterScreenCast::stop() {
    m_running.store(false);

    if (m_pw) {
        if (m_pw->threadLoop) {
            pw_thread_loop_stop(m_pw->threadLoop);
            if (m_pw->stream) {
                pw_stream_destroy(m_pw->stream);
                m_pw->stream = nullptr;
            }
            if (m_pw->core) {
                pw_core_disconnect(m_pw->core);
                m_pw->core = nullptr;
            }
            if (m_pw->context) {
                pw_context_destroy(m_pw->context);
                m_pw->context = nullptr;
            }
            pw_thread_loop_destroy(m_pw->threadLoop);
            m_pw->threadLoop = nullptr;
        }
        m_pw.reset();
    }

    if (!m_dbusConnName.isEmpty()) {
        {
            QDBusConnection bus(m_dbusConnName);
            if (bus.isConnected() && !m_sessionPath.isEmpty()) {
                QDBusInterface sessIface("org.gnome.Mutter.ScreenCast", m_sessionPath,
                                         "org.gnome.Mutter.ScreenCast.Session", bus);
                sessIface.call("Stop");
            }
        }
        QDBusConnection::disconnectFromBus(m_dbusConnName);
        m_dbusConnName.clear();
    }
    m_sessionPath.clear();
    m_streamPath.clear();
}

} // namespace ls

#include "mutter_screencast.moc"
