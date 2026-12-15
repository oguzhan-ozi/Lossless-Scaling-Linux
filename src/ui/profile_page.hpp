#pragma once

#include "core/config.hpp"
#include "ui/fluent_widgets.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QScrollArea>
#include <QSpinBox>
#include <QWidget>

namespace ls {

class ProfilePage : public QWidget {
    Q_OBJECT
public:
    explicit ProfilePage(QWidget* parent = nullptr);

    void loadProfile(const Profile& p);
    Profile currentProfile() const { return m_profile; }
    void refreshDevices(const std::vector<std::string>& gpus, const std::vector<std::string>& displays);
    void retranslate();
    void setLightTheme(bool light);

signals:
    void profileModified(const Profile& updated);

private:
    void buildUi();
    void updateVisibility();
    void emitChange();
    static void setComboByData(QComboBox* cb, const QString& data, const QString& fallback = QString());

    Profile m_profile;
    bool m_loading = false;
    bool m_light = false;

    QLabel* m_headerLabel = nullptr;

    // Frame Generation
    FluentCard* m_fgCard = nullptr;
    FluentRow* m_fgTypeRow = nullptr;
    FluentRow* m_fgModeRow = nullptr;
    FluentRow* m_fgMultiplierRow = nullptr;
    FluentRow* m_fgTargetRow = nullptr;
    FluentRow* m_fgFlowRow = nullptr;
    FluentRow* m_fgPerfRow = nullptr;
    QComboBox* m_fgType = nullptr;
    QComboBox* m_fgMode = nullptr;
    QSpinBox* m_fgMultiplier = nullptr;
    QSpinBox* m_fgTarget = nullptr;
    FluentSlider* m_fgFlowScale = nullptr;
    FluentToggleSwitch* m_fgPerf = nullptr;

    // Capture
    FluentCard* m_capCard = nullptr;
    FluentRow* m_capApiRow = nullptr;
    FluentRow* m_capQueueRow = nullptr;
    QComboBox* m_capApi = nullptr;
    QSpinBox* m_capQueue = nullptr;

    // Cursor
    FluentCard* m_curCard = nullptr;
    FluentRow* m_clipRow = nullptr;
    FluentRow* m_adjustRow = nullptr;
    FluentRow* m_hideRow = nullptr;
    FluentRow* m_scaleCurRow = nullptr;
    FluentToggleSwitch* m_clipCursor = nullptr;
    FluentToggleSwitch* m_adjustCursor = nullptr;
    FluentToggleSwitch* m_hideCursor = nullptr;
    FluentToggleSwitch* m_scaleCursor = nullptr;

    // Crop
    FluentCard* m_cropCard = nullptr;
    CropInputWidget* m_cropWidget = nullptr;

    // Scaling
    FluentCard* m_scCard = nullptr;
    FluentRow* m_scTypeRow = nullptr;
    FluentRow* m_scSharpRow = nullptr;
    FluentRow* m_scLs1PerfRow = nullptr;
    FluentRow* m_scFsrOptRow = nullptr;
    FluentRow* m_scAnimeSizeRow = nullptr;
    FluentRow* m_scVrsRow = nullptr;
    FluentRow* m_scModeRow = nullptr;
    FluentRow* m_scFitRow = nullptr;
    FluentRow* m_scFactorRow = nullptr;
    FluentRow* m_scResizeRow = nullptr;
    QComboBox* m_scType = nullptr;
    FluentSlider* m_scSharpness = nullptr;
    FluentToggleSwitch* m_scLs1Perf = nullptr;
    FluentToggleSwitch* m_scFsrOpt = nullptr;
    QComboBox* m_scAnimeSize = nullptr;
    FluentToggleSwitch* m_scVrs = nullptr;
    QComboBox* m_scMode = nullptr;
    QComboBox* m_scFit = nullptr;
    QDoubleSpinBox* m_scFactor = nullptr;
    FluentToggleSwitch* m_scResizeBefore = nullptr;

    // Rendering
    FluentCard* m_renCard = nullptr;
    FluentRow* m_syncRow = nullptr;
    FluentRow* m_latRow = nullptr;
    FluentRow* m_hdrRow = nullptr;
    FluentRow* m_gsyncRow = nullptr;
    FluentRow* m_fpsRow = nullptr;
    QComboBox* m_syncMode = nullptr;
    QSpinBox* m_maxLatency = nullptr;
    FluentToggleSwitch* m_hdr = nullptr;
    FluentToggleSwitch* m_gsync = nullptr;
    FluentToggleSwitch* m_drawFps = nullptr;

    // GPU & Display
    FluentCard* m_gpuCard = nullptr;
    FluentRow* m_gpuRow = nullptr;
    FluentRow* m_dispRow = nullptr;
    QComboBox* m_gpuCombo = nullptr;
    QComboBox* m_dispCombo = nullptr;

    // Behavior
    FluentCard* m_behCard = nullptr;
    FluentRow* m_multiDispRow = nullptr;
    FluentToggleSwitch* m_multiDisp = nullptr;
};

} // namespace ls
