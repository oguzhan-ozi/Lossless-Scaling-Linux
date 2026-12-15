#include "ui/profile_page.hpp"
#include "core/i18n.hpp"

#include <QHBoxLayout>
#include <QVBoxLayout>

namespace ls {

ProfilePage::ProfilePage(QWidget* parent) : QWidget(parent) {
    buildUi();
    retranslate();
    loadProfile(Profile{});
}

void ProfilePage::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* viewport = new QWidget(scroll);
    viewport->setObjectName("ScrollViewport");
    auto* vlay = new QVBoxLayout(viewport);
    vlay->setContentsMargins(24, 14, 24, 20);
    vlay->setSpacing(14);

    m_headerLabel = new QLabel(viewport);
    m_headerLabel->setObjectName("PageTitle");
    vlay->addWidget(m_headerLabel);

    auto* cols = new QHBoxLayout();
    cols->setSpacing(14);
    cols->setAlignment(Qt::AlignTop);

    auto* leftCol = new QVBoxLayout();
    leftCol->setSpacing(12);
    leftCol->setAlignment(Qt::AlignTop);

    auto* rightCol = new QVBoxLayout();
    rightCol->setSpacing(12);
    rightCol->setAlignment(Qt::AlignTop);

    // --- LEFT: Frame Generation ---
    m_fgCard = new FluentCard("", viewport);
    m_fgType = makeFluentCombo({}, m_fgCard);
    m_fgType->addItem("Off", "Off");
    m_fgType->addItem("LSFG 3.1", "LSFG 3.1");
    m_fgTypeRow = new FluentRow("", m_fgType, m_fgCard);
    m_fgCard->addRow(m_fgTypeRow);

    m_fgMode = makeFluentCombo({}, m_fgCard);
    m_fgMode->addItem("Fixed", "Fixed");
    m_fgMode->addItem("Adaptive", "Adaptive");
    m_fgModeRow = new FluentRow("", m_fgMode, m_fgCard);
    m_fgCard->addRow(m_fgModeRow);

    m_fgMultiplier = makeFluentSpin(2, 20, 2, m_fgCard);
    m_fgMultiplierRow = new FluentRow("", m_fgMultiplier, m_fgCard);
    m_fgCard->addRow(m_fgMultiplierRow);

    m_fgTarget = makeFluentSpin(30, 360, 120, m_fgCard);
    m_fgTargetRow = new FluentRow("", m_fgTarget, m_fgCard);
    m_fgCard->addRow(m_fgTargetRow);

    m_fgFlowScale = new FluentSlider(25, 100, 100, "%", m_fgCard);
    m_fgFlowScale->setFixedWidth(176);
    m_fgFlowRow = new FluentRow("", m_fgFlowScale, m_fgCard);
    m_fgCard->addRow(m_fgFlowRow);

    m_fgPerf = new FluentToggleSwitch(m_fgCard);
    m_fgPerfRow = new FluentRow("", m_fgPerf, m_fgCard);
    m_fgCard->addRow(m_fgPerfRow);
    leftCol->addWidget(m_fgCard);

    // --- LEFT: Capture ---
    m_capCard = new FluentCard("", viewport);
    m_capApi = makeFluentCombo({}, m_capCard);
    m_capApi->addItem("PipeWire", "PipeWire");
    m_capApi->addItem("Portal", "Portal");
    m_capApi->addItem("X11", "X11");
    m_capApiRow = new FluentRow("", m_capApi, m_capCard);
    m_capCard->addRow(m_capApiRow);

    m_capQueue = makeFluentSpin(0, 2, 1, m_capCard);
    m_capQueueRow = new FluentRow("", m_capQueue, m_capCard);
    m_capCard->addRow(m_capQueueRow);
    leftCol->addWidget(m_capCard);

    // --- LEFT: Cursor ---
    m_curCard = new FluentCard("", viewport);
    m_clipCursor = new FluentToggleSwitch(m_curCard);
    m_adjustCursor = new FluentToggleSwitch(m_curCard);
    m_hideCursor = new FluentToggleSwitch(m_curCard);
    m_scaleCursor = new FluentToggleSwitch(m_curCard);
    m_clipRow = new FluentRow("", m_clipCursor, m_curCard);
    m_adjustRow = new FluentRow("", m_adjustCursor, m_curCard);
    m_hideRow = new FluentRow("", m_hideCursor, m_curCard);
    m_scaleCurRow = new FluentRow("", m_scaleCursor, m_curCard);
    m_curCard->addRow(m_clipRow);
    m_curCard->addRow(m_adjustRow);
    m_curCard->addRow(m_hideRow);
    m_curCard->addRow(m_scaleCurRow);
    leftCol->addWidget(m_curCard);

    // --- LEFT: Crop Input ---
    m_cropCard = new FluentCard("", viewport);
    m_cropWidget = new CropInputWidget(m_cropCard);
    m_cropCard->addWidget(m_cropWidget);
    leftCol->addWidget(m_cropCard);
    leftCol->addStretch(1);

    // --- RIGHT: Scaling ---
    m_scCard = new FluentCard("", viewport);
    m_scType = makeFluentCombo({}, m_scCard);
    for (const char* name : {"Off", "LS1", "FSR", "NIS", "SGSR", "BCAS", "Anime4K", "xBR", "Sharp Bilinear", "Integer", "Nearest Neighbor"}) {
        m_scType->addItem(name, name);
    }
    m_scTypeRow = new FluentRow("", m_scType, m_scCard);
    m_scCard->addRow(m_scTypeRow);

    m_scSharpness = new FluentSlider(0, 10, 5, "", m_scCard);
    m_scSharpness->setFixedWidth(176);
    m_scSharpRow = new FluentRow("", m_scSharpness, m_scCard);
    m_scCard->addRow(m_scSharpRow);

    m_scLs1Perf = new FluentToggleSwitch(m_scCard);
    m_scLs1PerfRow = new FluentRow("", m_scLs1Perf, m_scCard);
    m_scCard->addRow(m_scLs1PerfRow);

    m_scFsrOpt = new FluentToggleSwitch(m_scCard);
    m_scFsrOptRow = new FluentRow("", m_scFsrOpt, m_scCard);
    m_scCard->addRow(m_scFsrOptRow);

    m_scAnimeSize = makeFluentCombo({"Small", "Medium", "Large", "Very Large", "Ultra Large"}, m_scCard);
    for (int i = 0; i < m_scAnimeSize->count(); ++i) m_scAnimeSize->setItemData(i, m_scAnimeSize->itemText(i));
    m_scAnimeSizeRow = new FluentRow("", m_scAnimeSize, m_scCard);
    m_scCard->addRow(m_scAnimeSizeRow);

    m_scVrs = new FluentToggleSwitch(m_scCard);
    m_scVrsRow = new FluentRow("", m_scVrs, m_scCard);
    m_scCard->addRow(m_scVrsRow);

    m_scMode = makeFluentCombo({}, m_scCard);
    m_scMode->addItem("Auto", "Auto");
    m_scMode->addItem("Custom", "Custom");
    m_scModeRow = new FluentRow("", m_scMode, m_scCard);
    m_scCard->addRow(m_scModeRow);

    m_scFit = makeFluentCombo({}, m_scCard);
    m_scFit->addItem("Aspect ratio", "Aspect ratio");
    m_scFit->addItem("Fullscreen", "Fullscreen");
    m_scFitRow = new FluentRow("", m_scFit, m_scCard);
    m_scCard->addRow(m_scFitRow);

    m_scFactor = makeFluentDoubleSpin(1.0, 10.0, 0.25, 2.0, m_scCard);
    m_scFactorRow = new FluentRow("", m_scFactor, m_scCard);
    m_scCard->addRow(m_scFactorRow);

    m_scResizeBefore = new FluentToggleSwitch(m_scCard);
    m_scResizeRow = new FluentRow("", m_scResizeBefore, m_scCard);
    m_scCard->addRow(m_scResizeRow);
    rightCol->addWidget(m_scCard);

    // --- RIGHT: Rendering ---
    m_renCard = new FluentCard("", viewport);
    m_syncMode = makeFluentCombo({}, m_renCard);
    m_syncMode->addItem("Default", "Default");
    m_syncMode->addItem("Off (Allow tearing)", "Off (Allow tearing)");
    m_syncMode->addItem("Vsync", "Vsync");
    m_syncMode->addItem("Vsync ½", "Vsync 1/2");
    m_syncMode->addItem("Vsync ⅓", "Vsync 1/3");
    m_syncRow = new FluentRow("", m_syncMode, m_renCard);
    m_renCard->addRow(m_syncRow);

    m_maxLatency = makeFluentSpin(1, 10, 2, m_renCard);
    m_latRow = new FluentRow("", m_maxLatency, m_renCard);
    m_renCard->addRow(m_latRow);

    m_hdr = new FluentToggleSwitch(m_renCard);
    m_gsync = new FluentToggleSwitch(m_renCard);
    m_drawFps = new FluentToggleSwitch(m_renCard);
    m_hdrRow = new FluentRow("", m_hdr, m_renCard);
    m_gsyncRow = new FluentRow("", m_gsync, m_renCard);
    m_fpsRow = new FluentRow("", m_drawFps, m_renCard);
    m_renCard->addRow(m_hdrRow);
    m_renCard->addRow(m_gsyncRow);
    m_renCard->addRow(m_fpsRow);
    rightCol->addWidget(m_renCard);

    // --- RIGHT: GPU & Display ---
    m_gpuCard = new FluentCard("", viewport);
    m_gpuCombo = makeFluentCombo({}, m_gpuCard);
    m_gpuCombo->addItem("Auto", "Auto");
    m_gpuRow = new FluentRow("", m_gpuCombo, m_gpuCard);
    m_gpuCard->addRow(m_gpuRow);

    m_dispCombo = makeFluentCombo({}, m_gpuCard);
    m_dispCombo->addItem("Auto", "Auto");
    m_dispRow = new FluentRow("", m_dispCombo, m_gpuCard);
    m_gpuCard->addRow(m_dispRow);
    rightCol->addWidget(m_gpuCard);

    // --- RIGHT: Behavior ---
    m_behCard = new FluentCard("", viewport);
    m_multiDisp = new FluentToggleSwitch(m_behCard);
    m_multiDispRow = new FluentRow("", m_multiDisp, m_behCard);
    m_behCard->addRow(m_multiDispRow);
    rightCol->addWidget(m_behCard);
    rightCol->addStretch(1);

    cols->addLayout(leftCol, 1);
    cols->addLayout(rightCol, 1);
    vlay->addLayout(cols, 1);

    scroll->setWidget(viewport);
    root->addWidget(scroll);

    auto bindCombo = [this](QComboBox* cb) {
        connect(cb, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
            if (!m_loading) {
                updateVisibility();
                emitChange();
            }
        });
    };
    auto bindSpin = [this](QSpinBox* sb) {
        connect(sb, qOverload<int>(&QSpinBox::valueChanged), this, [this](int) {
            if (!m_loading) emitChange();
        });
    };
    auto bindDoubleSpin = [this](QDoubleSpinBox* sb) {
        connect(sb, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
            if (!m_loading) emitChange();
        });
    };
    auto bindToggle = [this](FluentToggleSwitch* sw) {
        connect(sw, &FluentToggleSwitch::toggled, this, [this](bool) {
            if (!m_loading) emitChange();
        });
    };

    bindCombo(m_fgType);
    bindCombo(m_fgMode);
    bindSpin(m_fgMultiplier);
    bindSpin(m_fgTarget);
    connect(m_fgFlowScale, &FluentSlider::valueChanged, this, [this](int) {
        if (!m_loading) emitChange();
    });
    bindToggle(m_fgPerf);

    bindCombo(m_capApi);
    bindSpin(m_capQueue);

    bindToggle(m_clipCursor);
    bindToggle(m_adjustCursor);
    bindToggle(m_hideCursor);
    bindToggle(m_scaleCursor);

    connect(m_cropWidget, &CropInputWidget::valuesChanged, this, [this]() {
        if (!m_loading) emitChange();
    });

    bindCombo(m_scType);
    connect(m_scSharpness, &FluentSlider::valueChanged, this, [this](int) {
        if (!m_loading) emitChange();
    });
    bindToggle(m_scLs1Perf);
    bindToggle(m_scFsrOpt);
    bindCombo(m_scAnimeSize);
    bindToggle(m_scVrs);
    bindCombo(m_scMode);
    bindCombo(m_scFit);
    bindDoubleSpin(m_scFactor);
    bindToggle(m_scResizeBefore);

    bindCombo(m_syncMode);
    bindSpin(m_maxLatency);
    bindToggle(m_hdr);
    bindToggle(m_gsync);
    bindToggle(m_drawFps);

    bindCombo(m_gpuCombo);
    bindCombo(m_dispCombo);

    bindToggle(m_multiDisp);
}

void ProfilePage::setComboByData(QComboBox* cb, const QString& data, const QString& fallback) {
    int idx = cb->findData(data);
    if (idx < 0 && !fallback.isEmpty()) idx = cb->findData(fallback);
    if (idx >= 0) cb->setCurrentIndex(idx);
}

void ProfilePage::loadProfile(const Profile& p) {
    m_loading = true;
    m_profile = p;

    m_headerLabel->setText(I18n::tr("ProfileHeader").arg(p.name));

    setComboByData(m_fgType, p.fgType == "LSFG 3.0" ? QString("LSFG 3.1") : p.fgType, "LSFG 3.1");
    setComboByData(m_fgMode, p.fgMode, "Fixed");
    m_fgMultiplier->setValue(p.fgMultiplier);
    m_fgTarget->setValue(p.fgTargetFps);
    m_fgFlowScale->setValue(static_cast<int>(std::round(p.fgFlowScale * 100.0)));
    m_fgPerf->setChecked(p.fgPerformance, false);

    setComboByData(m_capApi, p.captureApi, "PipeWire");
    m_capQueue->setValue(p.queueTarget);

    m_clipCursor->setChecked(p.clipCursor, false);
    m_adjustCursor->setChecked(p.adjustCursorSpeed, false);
    m_hideCursor->setChecked(p.hideCursor, false);
    m_scaleCursor->setChecked(p.scaleCursor, false);

    m_cropWidget->setValues(p.cropTop, p.cropLeft, p.cropRight, p.cropBottom);

    setComboByData(m_scType, p.scalingType, "Off");
    m_scSharpness->setValue(p.sharpness);
    m_scLs1Perf->setChecked(p.ls1Performance, false);
    m_scFsrOpt->setChecked(p.fsrOptimized, false);
    setComboByData(m_scAnimeSize, p.anime4kSize, "Medium");
    m_scVrs->setChecked(p.vrs, false);
    setComboByData(m_scMode, p.scalingMode, "Auto");
    setComboByData(m_scFit, p.scalingFitMode, "Aspect ratio");
    m_scFactor->setValue(p.scaleFactor);
    m_scResizeBefore->setChecked(p.resizeBeforeScaling, false);

    setComboByData(m_syncMode, p.syncMode, "Vsync");
    m_maxLatency->setValue(p.maxFrameLatency);
    m_hdr->setChecked(p.hdrSupport, false);
    m_gsync->setChecked(p.gsyncSupport, false);
    m_drawFps->setChecked(p.drawFps, false);

    setComboByData(m_gpuCombo, p.preferredGpu, "Auto");
    setComboByData(m_dispCombo, p.outputDisplay, "Auto");

    m_multiDisp->setChecked(p.multiDisplayMode, false);

    m_loading = false;
    updateVisibility();
}

void ProfilePage::refreshDevices(const std::vector<std::string>& gpus, const std::vector<std::string>& displays) {
    const bool prevLoad = m_loading;
    m_loading = true;

    const QString curGpu = m_profile.preferredGpu;
    const QString curDisp = m_profile.outputDisplay;

    m_gpuCombo->clear();
    m_gpuCombo->addItem(I18n::tr("Auto"), "Auto");
    for (const auto& g : gpus) {
        const QString qs = QString::fromStdString(g);
        m_gpuCombo->addItem(qs, qs);
    }
    setComboByData(m_gpuCombo, curGpu, "Auto");

    m_dispCombo->clear();
    m_dispCombo->addItem(I18n::tr("Auto"), "Auto");
    for (const auto& d : displays) {
        const QString qs = QString::fromStdString(d);
        const QString connector = qs.section(' ', 0, 0);
        m_dispCombo->addItem(qs, connector);
    }
    setComboByData(m_dispCombo, curDisp, "Auto");

    m_loading = prevLoad;
}

void ProfilePage::updateVisibility() {
    const QString fgType = m_fgType->currentData().toString();
    const bool fgOn = (fgType != "Off");
    const QString fgMode = m_fgMode->currentData().toString();
    const bool isAdaptive = (fgMode == "Adaptive");

    m_fgModeRow->setVisible(fgOn);
    m_fgMultiplierRow->setVisible(fgOn && !isAdaptive);
    m_fgTargetRow->setVisible(fgOn && isAdaptive);
    m_fgFlowRow->setVisible(fgOn);
    m_fgPerfRow->setVisible(fgOn);

    const QString scType = m_scType->currentData().toString();
    const bool hasSharpness = (scType == "LS1" || scType == "FSR" || scType == "NIS" || scType == "SGSR" || scType == "BCAS");
    m_scSharpRow->setVisible(hasSharpness);
    m_scLs1PerfRow->setVisible(scType == "LS1");
    m_scFsrOptRow->setVisible(scType == "FSR");
    m_scAnimeSizeRow->setVisible(scType == "Anime4K");
    m_scVrsRow->setVisible(scType == "Anime4K");

    const QString scMode = m_scMode->currentData().toString();
    const bool isCustom = (scMode == "Custom");
    m_scFitRow->setVisible(!isCustom);
    m_scFactorRow->setVisible(isCustom);
    m_scResizeRow->setVisible(isCustom);
}

void ProfilePage::emitChange() {
    m_profile.fgType = m_fgType->currentData().toString();
    m_profile.fgMode = m_fgMode->currentData().toString();
    m_profile.fgMultiplier = m_fgMultiplier->value();
    m_profile.fgTargetFps = m_fgTarget->value();
    m_profile.fgFlowScale = static_cast<double>(m_fgFlowScale->value()) / 100.0;
    m_profile.fgPerformance = m_fgPerf->isChecked();

    m_profile.captureApi = m_capApi->currentData().toString();
    m_profile.queueTarget = m_capQueue->value();

    m_profile.clipCursor = m_clipCursor->isChecked();
    m_profile.adjustCursorSpeed = m_adjustCursor->isChecked();
    m_profile.hideCursor = m_hideCursor->isChecked();
    m_profile.scaleCursor = m_scaleCursor->isChecked();

    m_profile.cropTop = m_cropWidget->topValue();
    m_profile.cropLeft = m_cropWidget->leftValue();
    m_profile.cropRight = m_cropWidget->rightValue();
    m_profile.cropBottom = m_cropWidget->bottomValue();

    m_profile.scalingType = m_scType->currentData().toString();
    m_profile.sharpness = m_scSharpness->value();
    m_profile.ls1Performance = m_scLs1Perf->isChecked();
    m_profile.fsrOptimized = m_scFsrOpt->isChecked();
    m_profile.anime4kSize = m_scAnimeSize->currentData().toString();
    m_profile.vrs = m_scVrs->isChecked();
    m_profile.scalingMode = m_scMode->currentData().toString();
    m_profile.scalingFitMode = m_scFit->currentData().toString();
    m_profile.scaleFactor = m_scFactor->value();
    m_profile.resizeBeforeScaling = m_scResizeBefore->isChecked();

    m_profile.syncMode = m_syncMode->currentData().toString();
    m_profile.maxFrameLatency = m_maxLatency->value();
    m_profile.hdrSupport = m_hdr->isChecked();
    m_profile.gsyncSupport = m_gsync->isChecked();
    m_profile.drawFps = m_drawFps->isChecked();

    m_profile.preferredGpu = m_gpuCombo->currentData().toString();
    m_profile.outputDisplay = m_dispCombo->currentData().toString();
    m_profile.multiDisplayMode = m_multiDisp->isChecked();

    emit profileModified(m_profile);
}

void ProfilePage::retranslate() {
    m_loading = true;
    m_headerLabel->setText(I18n::tr("ProfileHeader").arg(m_profile.name));

    m_fgCard->setTitle(I18n::tr("FrameGeneration"));
    m_fgTypeRow->setLabel(I18n::tr("Type"));
    m_fgModeRow->setLabel(I18n::tr("Mode"));
    m_fgMultiplierRow->setLabel(I18n::tr("Multiplier"));
    m_fgTargetRow->setLabel(I18n::tr("Target"));
    m_fgFlowRow->setLabel(I18n::tr("FlowScale"));
    m_fgPerfRow->setLabel(I18n::tr("Performance"));
    m_fgType->setItemText(0, I18n::tr("Off"));
    m_fgMode->setItemText(0, I18n::tr("Fixed"));
    m_fgMode->setItemText(1, I18n::tr("Adaptive"));

    m_capCard->setTitle(I18n::tr("Capture"));
    m_capApiRow->setLabel(I18n::tr("CaptureAPI"));
    m_capQueueRow->setLabel(I18n::tr("QueueTarget"));

    m_curCard->setTitle(I18n::tr("Cursor"));
    m_clipRow->setLabel(I18n::tr("ClipCursor"));
    m_adjustRow->setLabel(I18n::tr("AdjustCursorSpeed"));
    m_hideRow->setLabel(I18n::tr("HideCursor"));
    m_scaleCurRow->setLabel(I18n::tr("ScaleCursor"));

    m_cropCard->setTitle(I18n::tr("CropInput"));

    m_scCard->setTitle(I18n::tr("Scaling"));
    m_scTypeRow->setLabel(I18n::tr("Type"));
    m_scSharpRow->setLabel(I18n::tr("Sharpness"));
    m_scLs1PerfRow->setLabel(I18n::tr("Performance"));
    m_scFsrOptRow->setLabel(I18n::tr("OptimizedVersion"));
    m_scAnimeSizeRow->setLabel(I18n::tr("Size"));
    m_scVrsRow->setLabel(I18n::tr("VRS"));
    m_scModeRow->setLabel(I18n::tr("Mode"));
    m_scFitRow->setLabel("");
    m_scFactorRow->setLabel(I18n::tr("Factor"));
    m_scResizeRow->setLabel(I18n::tr("ResizeBeforeScaling"));
    m_scType->setItemText(0, I18n::tr("Off"));
    m_scMode->setItemText(0, I18n::tr("Auto"));
    m_scMode->setItemText(1, I18n::tr("Custom"));
    m_scFit->setItemText(0, I18n::tr("AspectRatio"));
    m_scFit->setItemText(1, I18n::tr("Fullscreen"));

    m_renCard->setTitle(I18n::tr("Rendering"));
    m_syncRow->setLabel(I18n::tr("SyncMode"));
    m_latRow->setLabel(I18n::tr("MaxFrameLatency"));
    m_hdrRow->setLabel(I18n::tr("HdrSupport"));
    m_gsyncRow->setLabel(I18n::tr("GsyncSupport"));
    m_fpsRow->setLabel(I18n::tr("DrawFps"));
    m_syncMode->setItemText(0, I18n::tr("SyncDefault"));
    m_syncMode->setItemText(1, I18n::tr("SyncOff"));
    m_syncMode->setItemText(2, I18n::tr("SyncVsync"));
    m_syncMode->setItemText(3, I18n::tr("SyncVsync2"));
    m_syncMode->setItemText(4, I18n::tr("SyncVsync3"));

    m_gpuCard->setTitle(I18n::tr("GpuDisplay"));
    m_gpuRow->setLabel(I18n::tr("PreferredGpu"));
    m_dispRow->setLabel(I18n::tr("OutputDisplay"));
    if (m_gpuCombo->count() > 0) m_gpuCombo->setItemText(0, I18n::tr("Auto"));
    if (m_dispCombo->count() > 0) m_dispCombo->setItemText(0, I18n::tr("Auto"));

    m_behCard->setTitle(I18n::tr("Behavior"));
    m_multiDispRow->setLabel(I18n::tr("MultiDisplayMode"));

    const QString onT = I18n::tr("On");
    const QString offT = I18n::tr("Off");
    for (FluentToggleSwitch* sw : {m_fgPerf, m_clipCursor, m_adjustCursor, m_hideCursor, m_scaleCursor,
                                   m_scLs1Perf, m_scFsrOpt, m_scVrs, m_scResizeBefore,
                                   m_hdr, m_gsync, m_drawFps, m_multiDisp}) {
        sw->setStateTexts(onT, offT);
    }

    m_loading = false;
}

void ProfilePage::setLightTheme(bool light) {
    m_light = light;
    for (FluentToggleSwitch* sw : {m_fgPerf, m_clipCursor, m_adjustCursor, m_hideCursor, m_scaleCursor,
                                   m_scLs1Perf, m_scFsrOpt, m_scVrs, m_scResizeBefore,
                                   m_hdr, m_gsync, m_drawFps, m_multiDisp}) {
        sw->setLightTheme(light);
    }
    m_cropWidget->refreshIcon(light);
}

} // namespace ls
