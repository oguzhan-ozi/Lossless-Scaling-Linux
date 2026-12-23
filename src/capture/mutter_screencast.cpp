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

#include <linux/dma-buf.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace ls {

namespace {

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
    bool dmabuf = false;       // negotiated format carries a modifier -> buffers are DMA-BUFs
    bool dmabufFailed = false; // CPU mapping failed or too slow -> renegotiated to shared memory
    int slowDmabufFrames = 0;
    StreamCallbackCtx cbCtx{};
};

namespace {

// EnumFormat for the capture stream. linearDmabuf adds a mandatory LINEAR modifier so Mutter hands over
// GPU buffers instead of reading every frame back into shared memory; LINEAR rows can be memcpy'd as-is.
const spa_pod* buildFormat(spa_pod_builder* b, bool linearDmabuf) {
    spa_rectangle defRect = SPA_RECTANGLE(1920, 1080);
    spa_rectangle minRect = SPA_RECTANGLE(1, 1);
    spa_rectangle maxRect = SPA_RECTANGLE(8192, 8192);
    spa_fraction varFps = SPA_FRACTION(0, 1);
    spa_fraction defMaxFps = SPA_FRACTION(144, 1);
    spa_fraction minMaxFps = SPA_FRACTION(1, 1);
    spa_fraction maxMaxFps = SPA_FRACTION(360, 1);
    spa_pod_frame f[2];
    spa_pod_builder_push_object(b, &f[0], SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
    spa_pod_builder_add(b,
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
        SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&defMaxFps, &minMaxFps, &maxMaxFps),
        0);
    if (linearDmabuf) {
        constexpr int64_t kModLinear = 0; // DRM_FORMAT_MOD_LINEAR
        spa_pod_builder_prop(b, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY | SPA_POD_PROP_FLAG_DONT_FIXATE);
        spa_pod_builder_push_choice(b, &f[1], SPA_CHOICE_Enum, 0);
        spa_pod_builder_long(b, kModLinear); // first entry = preferred value
        spa_pod_builder_long(b, kModLinear);
        spa_pod_builder_pop(b, &f[1]);
    }
    return static_cast<const spa_pod*>(spa_pod_builder_pop(b, &f[0]));
}

void cbStateChanged(void* userdata, enum pw_stream_state oldState, enum pw_stream_state state, const char* error) {
    Q_UNUSED(oldState);
    Q_UNUSED(error);
    auto* ctx = static_cast<StreamCallbackCtx*>(userdata);
    if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) {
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
    ctx->pw->dmabuf = spa_pod_find_prop(param, nullptr, SPA_FORMAT_VIDEO_modifier) != nullptr;
    ctx->owner->onStreamFormatChanged(info.size.width, info.size.height, info.format);

    // A modifier in the format means DMA-BUF buffers; otherwise shared memory
    uint8_t buf[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    const struct spa_pod* params[1];
    params[0] = static_cast<const struct spa_pod*>(spa_pod_builder_add_object(
        &b,
        SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
        SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(
            ctx->pw->dmabuf ? (1 << SPA_DATA_DmaBuf) : ((1 << SPA_DATA_MemPtr) | (1 << SPA_DATA_MemFd)))
    ));
    pw_stream_update_params(ctx->pw->stream, params, 1);
}

// Renegotiates the stream to shared memory for good (DMA-BUF unusable from the CPU on this driver)
void fallBackToShm(MutterScreenCast::PwState* pw) {
    if (pw->dmabufFailed) return;
    pw->dmabufFailed = true;
    uint8_t buf[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    const struct spa_pod* shm = buildFormat(&b, false);
    pw_stream_update_params(pw->stream, &shm, 1);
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
            const bool isDmabuf = (d.type == SPA_DATA_DmaBuf);
            const uint8_t* ptr = nullptr;
            if (d.data != nullptr) {
                ptr = static_cast<const uint8_t*>(d.data) + offset;
            } else if (latest->user_data != nullptr) {
                ptr = static_cast<const uint8_t*>(latest->user_data) + d.mapoffset + offset;
            }

            if (!ptr && isDmabuf) fallBackToShm(ctx->pw); // driver cannot CPU-map this DMA-BUF

            // Waits for Mutter's GPU blit (implicit fence) and keeps CPU caches coherent while reading
            struct dma_buf_sync sync{DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
            if (ptr && isDmabuf) ioctl(static_cast<int>(d.fd), DMA_BUF_IOCTL_SYNC, &sync);

            if (ptr && (size == 0 || offset + static_cast<size_t>(stride) * h <= d.maxsize || d.data != nullptr)) {
                const auto readStart = std::chrono::steady_clock::now();
                ctx->owner->onFrameReceived(ptr, stride, w, h, ctx->pw->videoInfo.format);
                if (isDmabuf) {
                    // Some drivers map DMA-BUFs uncached (e.g. VRAM through the PCIe BAR); reading those is far
                    // slower than shared memory. Under 1 GB/s for 3 frames in a row -> shared memory.
                    const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - readStart).count();
                    ctx->pw->slowDmabufFrames = (ns > static_cast<double>(stride) * h) ? ctx->pw->slowDmabufFrames + 1 : 0;
                    if (ctx->pw->slowDmabufFrames >= 3) fallBackToShm(ctx->pw);
                }
            }

            if (ptr && isDmabuf) {
                sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
                ioctl(static_cast<int>(d.fd), DMA_BUF_IOCTL_SYNC, &sync);
            }
        }
    }

    pw_stream_queue_buffer(ctx->pw->stream, latest);
}

// Buffers PipeWire did not map itself (Mutter's DMA-BUFs) are mapped once here instead of per frame,
// which would page-fault the whole 8 MB frame every time.
void cbAddBuffer(void* userdata, struct pw_buffer* b) {
    Q_UNUSED(userdata);
    if (!b->buffer || b->buffer->n_datas == 0) return;
    const struct spa_data& d = b->buffer->datas[0];
    if (d.data != nullptr || d.fd < 0 || d.maxsize == 0) return;
    void* p = mmap(nullptr, d.mapoffset + d.maxsize, PROT_READ, MAP_SHARED, static_cast<int>(d.fd), 0);
    if (p != MAP_FAILED) b->user_data = p;
}

void cbRemoveBuffer(void* userdata, struct pw_buffer* b) {
    Q_UNUSED(userdata);
    if (!b->user_data) return;
    const struct spa_data& d = b->buffer->datas[0];
    munmap(b->user_data, d.mapoffset + d.maxsize);
    b->user_data = nullptr;
}

const struct pw_stream_events kStreamEvents = {
    PW_VERSION_STREAM_EVENTS,
    nullptr, // destroy
    cbStateChanged,
    nullptr, // control_info
    nullptr, // io_changed
    cbParamChanged,
    cbAddBuffer,
    cbRemoveBuffer,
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
                {
                    std::lock_guard<std::mutex> lk(m_frameMutex);
                    m_directSlots[chosen].width = w;
                    m_directSlots[chosen].height = h;
                    m_directSlots[chosen].isBgr = isBgr;
                    m_directSlots[chosen].timestampNs = nowNs;
                    m_directSlots[chosen].contentHash = contentHash;
                    m_directSlots[chosen].sequence = ++m_seqCounter;
                    m_directLatest = chosen;
                }
                m_frameCv.notify_one();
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

    {
        std::lock_guard<std::mutex> lk(m_frameMutex);
        std::swap(m_latestFrame, m_stagingFrame);
        m_latestFrame.sequence = ++m_seqCounter;
    }
    m_frameCv.notify_one();
}

void MutterScreenCast::waitForFrame(uint64_t lastSeq, std::chrono::steady_clock::time_point deadline) {
    std::unique_lock<std::mutex> lk(m_frameMutex);
    m_frameCv.wait_until(lk, deadline, [&] { return m_seqCounter > lastSeq; });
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
    bus.connect("org.gnome.Mutter.ScreenCast", m_sessionPath, "org.gnome.Mutter.ScreenCast.Session", "Closed",
                &m_closedRelay, SLOT(onClosed()));
    QVariantMap streamProps;
    streamProps["cursor-mode"] = QVariant::fromValue<uint>(includeCursor ? 1u : 0u);

    QDBusReply<QDBusObjectPath> streamReply;
    if (windowMode) {
        if (m_windowId) streamProps["window-id"] = QVariant::fromValue<qulonglong>(m_windowId);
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

    // DMA-BUF first (no per-frame GPU readback inside gnome-shell), shared memory as fallback
    uint8_t podBuf[2048];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(podBuf, sizeof(podBuf));
    const struct spa_pod* params[2] = {buildFormat(&b, true), buildFormat(&b, false)};

    const int flags = PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS;
    if (pw_stream_connect(m_pw->stream, PW_DIRECTION_INPUT, waiter.nodeId,
                          static_cast<pw_stream_flags>(flags), params, 2) < 0) {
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
