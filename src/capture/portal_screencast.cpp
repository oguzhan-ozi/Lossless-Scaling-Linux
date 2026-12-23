#include "capture/portal_screencast.hpp"

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QEventLoop>
#include <QTimer>
#include <QUuid>

#include <sys/mman.h>
#include <unistd.h>
#include <cstring>
#include <utility>

namespace ls {

namespace {

class PortalResponseWaiter : public QObject {
    Q_OBJECT
public:
    uint response = 999;
    QVariantMap results;
    bool received = false;
    QEventLoop* loop = nullptr;

public slots:
    void onResponse(uint code, const QVariantMap& res) {
        response = code;
        results = res;
        received = true;
        if (loop) loop->quit();
    }
};

struct PortalStreamCtx {
    PortalScreenCast* owner = nullptr;
    PortalScreenCast::PwState* pw = nullptr;
};

} // namespace

struct PortalScreenCast::PwState {
    pw_thread_loop* threadLoop = nullptr;
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_stream* stream = nullptr;
    spa_hook streamListener{};
    spa_video_info_raw videoInfo{};
    bool hasFormat = false;
    PortalStreamCtx cbCtx{};
};

namespace {

void pCbStateChanged(void* userdata, enum pw_stream_state oldState, enum pw_stream_state state, const char* error) {
    Q_UNUSED(oldState);
    Q_UNUSED(error);
    auto* ctx = static_cast<PortalStreamCtx*>(userdata);
    if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) ctx->owner->onStreamClosed();
}

void pCbParamChanged(void* userdata, uint32_t id, const struct spa_pod* param) {
    auto* ctx = static_cast<PortalStreamCtx*>(userdata);
    if (!param || id != SPA_PARAM_Format) return;
    struct spa_video_info_raw info{};
    if (spa_format_video_raw_parse(param, &info) < 0) return;
    ctx->pw->videoInfo = info;
    ctx->pw->hasFormat = true;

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

void pCbProcess(void* userdata) {
    auto* ctx = static_cast<PortalStreamCtx*>(userdata);
    struct pw_buffer* b = nullptr;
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
        const uint32_t stride = (d.chunk && d.chunk->stride > 0) ? static_cast<uint32_t>(d.chunk->stride) : (w * 4u);
        const uint32_t offset = d.chunk ? d.chunk->offset : 0u;
        if (w > 0 && h > 0) {
            const uint8_t* ptr = nullptr;
            void* mapped = nullptr;
            size_t mapLen = 0;
            if (d.data != nullptr) {
                ptr = static_cast<const uint8_t*>(d.data) + offset;
            } else if (d.fd >= 0 && d.maxsize > 0) {
                mapLen = d.maxsize;
                mapped = mmap(nullptr, mapLen, PROT_READ, MAP_SHARED, d.fd, 0);
                if (mapped != MAP_FAILED) ptr = static_cast<const uint8_t*>(mapped) + offset;
                else mapped = nullptr;
            }
            if (ptr) ctx->owner->onFrameReceived(ptr, stride, w, h, ctx->pw->videoInfo.format);
            if (mapped) munmap(mapped, mapLen);
        }
    }
    pw_stream_queue_buffer(ctx->pw->stream, latest);
}

const struct pw_stream_events kPortalStreamEvents = {
    PW_VERSION_STREAM_EVENTS,
    nullptr, pCbStateChanged, nullptr, nullptr, pCbParamChanged, nullptr, nullptr, pCbProcess, nullptr, nullptr
};

bool callPortal(QDBusConnection& bus, QDBusInterface& iface, const QString& method,
                const QList<QVariant>& args, const QString& token,
                QVariantMap& outResults, std::string* errOut, int timeoutMs = 15000) {
    QString sender = bus.baseService().mid(1).replace('.', '_');
    QString reqPath = QString("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);

    PortalResponseWaiter waiter;
    QEventLoop loop;
    waiter.loop = &loop;
    bus.connect("org.freedesktop.portal.Desktop", reqPath,
                "org.freedesktop.portal.Request", "Response",
                &waiter, SLOT(onResponse(uint, QVariantMap)));

    QDBusMessage reply = iface.callWithArgumentList(QDBus::Block, method, args);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        if (errOut) *errOut = reply.errorMessage().toStdString();
        return false;
    }

    if (!waiter.received) {
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        loop.exec();
    }
    if (!waiter.received || waiter.response != 0) {
        if (errOut) *errOut = (waiter.response == 1) ? PortalScreenCast::kCancelled : "Portal request failed or timed out";
        return false;
    }
    outResults = waiter.results;
    return true;
}

} // namespace

PortalScreenCast::PortalScreenCast() = default;
PortalScreenCast::~PortalScreenCast() { stop(); }

void PortalScreenCast::onStreamClosed() { m_running.store(false); }

void PortalScreenCast::onFrameReceived(const uint8_t* data, uint32_t stride, uint32_t w, uint32_t h, uint32_t spaFormat) {
    if (!data || w == 0 || h == 0) return;
    const bool isBgr = (spaFormat == SPA_VIDEO_FORMAT_BGRA || spaFormat == SPA_VIDEO_FORMAT_BGRx);
    const size_t rowBytes = static_cast<size_t>(w) * 4;
    const size_t totalBytes = rowBytes * h;

    m_stagingFrame.timestampNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                     std::chrono::steady_clock::now().time_since_epoch()).count();
    m_stagingFrame.contentHash = computeFastFrameHash(data, stride, w, h);
    m_stagingFrame.width = w;
    m_stagingFrame.height = h;
    m_stagingFrame.isBgr = isBgr;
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

void PortalScreenCast::waitForFrame(uint64_t lastSeq, std::chrono::steady_clock::time_point deadline) {
    std::unique_lock<std::mutex> lk(m_frameMutex);
    m_frameCv.wait_until(lk, deadline, [&] { return m_seqCounter > lastSeq; });
}

bool PortalScreenCast::acquireLatestFrame(CapturedFrame& out, uint64_t& lastSeq) {
    std::lock_guard<std::mutex> lk(m_frameMutex);
    if (m_latestFrame.sequence == 0 || m_latestFrame.sequence == lastSeq) return false;
    lastSeq = m_latestFrame.sequence;
    std::swap(out, m_latestFrame);
    m_latestFrame.sequence = lastSeq;
    return true;
}

bool PortalScreenCast::start(bool windowMode, const std::string& monitorConnector, bool includeCursor,
                             int queueTarget, std::string* errOut) {
    Q_UNUSED(monitorConnector);
    Q_UNUSED(queueTarget);
    stop();

    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusInterface portal("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                          "org.freedesktop.portal.ScreenCast", bus);
    if (!portal.isValid()) {
        if (errOut) *errOut = "org.freedesktop.portal.ScreenCast unavailable";
        return false;
    }

    auto mkToken = []() { return QString("ls_%1").arg(QUuid::createUuid().toString(QUuid::Id128)); };

    QVariantMap res;
    QString t1 = mkToken(), s1 = mkToken();
    QVariantMap createOpts;
    createOpts["handle_token"] = t1;
    createOpts["session_handle_token"] = s1;
    if (!callPortal(bus, portal, "CreateSession", {createOpts}, t1, res, errOut)) return false;
    m_sessionHandle = res.value("session_handle").toString();
    bus.connect("org.freedesktop.portal.Desktop", m_sessionHandle, "org.freedesktop.portal.Session", "Closed",
                &m_closedRelay, SLOT(onClosed()));

    QString t2 = mkToken();
    QVariantMap selOpts;
    selOpts["handle_token"] = t2;
    selOpts["types"] = QVariant::fromValue<uint>(windowMode ? 2u : 1u); // 1=Monitor, 2=Window
    selOpts["multiple"] = false;
    selOpts["cursor_mode"] = QVariant::fromValue<uint>(includeCursor ? 2u : 1u);
    selOpts["persist_mode"] = QVariant::fromValue<uint>(2u);
    if (!s_restoreToken.isEmpty()) selOpts["restore_token"] = std::exchange(s_restoreToken, {}); // single-use
    if (!callPortal(bus, portal, "SelectSources", {QVariant::fromValue(QDBusObjectPath(m_sessionHandle)), selOpts}, t2, res, errOut)) {
        stop();
        return false;
    }

    QString t3 = mkToken();
    QVariantMap startOpts;
    startOpts["handle_token"] = t3;
    if (!callPortal(bus, portal, "Start", {QVariant::fromValue(QDBusObjectPath(m_sessionHandle)), QString(""), startOpts}, t3, res, errOut, 60000)) {
        stop();
        return false;
    }

    s_restoreToken = res.value("restore_token").toString();

    // Parse streams[0].node_id
    uint32_t nodeId = 0;
    const QDBusArgument streamsArg = res.value("streams").value<QDBusArgument>();
    streamsArg.beginArray();
    if (!streamsArg.atEnd()) {
        streamsArg.beginStructure();
        uint nid = 0;
        QVariantMap props;
        streamsArg >> nid >> props;
        streamsArg.endStructure();
        nodeId = nid;
    }
    streamsArg.endArray();

    if (nodeId == 0) {
        if (errOut) *errOut = "Portal returned no PipeWire streams";
        stop();
        return false;
    }

    QDBusReply<QDBusUnixFileDescriptor> fdReply =
        portal.call("OpenPipeWireRemote", QVariant::fromValue(QDBusObjectPath(m_sessionHandle)), QVariantMap{});
    if (!fdReply.isValid()) {
        if (errOut) *errOut = "OpenPipeWireRemote failed";
        stop();
        return false;
    }
    int dupFd = dup(fdReply.value().fileDescriptor());

    static std::once_flag pwInitOnce;
    std::call_once(pwInitOnce, []() { pw_init(nullptr, nullptr); });

    m_pw = std::make_unique<PwState>();
    m_pw->threadLoop = pw_thread_loop_new("ls-portal-pw", nullptr);
    m_pw->cbCtx = PortalStreamCtx{this, m_pw.get()};

    pw_thread_loop_lock(m_pw->threadLoop);
    m_pw->context = pw_context_new(pw_thread_loop_get_loop(m_pw->threadLoop), nullptr, 0);
    m_pw->core = pw_context_connect_fd(m_pw->context, dupFd, nullptr, 0);
    if (!m_pw->core) {
        ::close(dupFd);
        pw_thread_loop_unlock(m_pw->threadLoop);
        stop();
        return false;
    }

    pw_properties* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", nullptr);
    m_pw->stream = pw_stream_new(m_pw->core, "lossless-portal-capture", props);
    pw_stream_add_listener(m_pw->stream, &m_pw->streamListener, &kPortalStreamEvents, &m_pw->cbCtx);

    uint8_t podBuf[512];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(podBuf, sizeof(podBuf));
    struct spa_fraction varFps = SPA_FRACTION(0, 1);
    struct spa_fraction defMaxFps = SPA_FRACTION(144, 1);
    struct spa_fraction minMaxFps = SPA_FRACTION(1, 1);
    struct spa_fraction maxMaxFps = SPA_FRACTION(360, 1);
    const struct spa_pod* params[1];
    params[0] = static_cast<const struct spa_pod*>(spa_pod_builder_add_object(
        &b, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(
            5, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBA,
            SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_RGBx),
        SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&varFps),
        SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&defMaxFps, &minMaxFps, &maxMaxFps)
    ));
    pw_stream_connect(m_pw->stream, PW_DIRECTION_INPUT, nodeId,
                      static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS),
                      params, 1);
    pw_thread_loop_unlock(m_pw->threadLoop);
    pw_thread_loop_start(m_pw->threadLoop);
    m_running.store(true);
    return true;
}

void PortalScreenCast::stop() {
    const bool wasRunning = m_running.exchange(false);
    if (m_pw) {
        if (!wasRunning) s_restoreToken.clear(); // stream closed on its own: ask for a window next time
        if (m_pw->threadLoop) {
            pw_thread_loop_stop(m_pw->threadLoop);
            if (m_pw->stream) pw_stream_destroy(m_pw->stream);
            if (m_pw->core) pw_core_disconnect(m_pw->core);
            if (m_pw->context) pw_context_destroy(m_pw->context);
            pw_thread_loop_destroy(m_pw->threadLoop);
        }
        m_pw.reset();
    }
    if (!m_sessionHandle.isEmpty()) {
        QDBusInterface sess("org.freedesktop.portal.Desktop", m_sessionHandle,
                            "org.freedesktop.portal.Session", QDBusConnection::sessionBus());
        sess.call("Close");
        m_sessionHandle.clear();
    }
}

} // namespace ls

#include "portal_screencast.moc"
