#pragma once

#include "core/config.hpp"
#include "ui/fluent_widgets.hpp"

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QWidget>

namespace ls {

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget* parent = nullptr);

    void loadConfig(const AppConfig& cfg);
    void retranslate();
    void setLightTheme(bool light);

signals:
    void configChanged(const AppConfig& cfg);
    void syncLsfgVkRequested();

private:
    void emitChange();

    AppConfig m_cfg;
    bool m_loading = false;

    QLabel* m_title = nullptr;
    FluentCard* m_ifaceCard = nullptr;
    FluentRow* m_hotkeyRow = nullptr;
    FluentRow* m_langRow = nullptr;
    FluentRow* m_themeRow = nullptr;
    HotkeyRecorderButton* m_hotkeyBtn = nullptr;
    QComboBox* m_langCombo = nullptr;
    QComboBox* m_themeCombo = nullptr;

    FluentCard* m_behCard = nullptr;
    FluentRow* m_minTrayRow = nullptr;
    FluentRow* m_closeTrayRow = nullptr;
    FluentRow* m_startupRow = nullptr;
    FluentRow* m_updatesRow = nullptr;
    FluentToggleSwitch* m_minTray = nullptr;
    FluentToggleSwitch* m_closeTray = nullptr;
    FluentToggleSwitch* m_startup = nullptr;
    FluentToggleSwitch* m_updates = nullptr;

    FluentCard* m_engineCard = nullptr;
    FluentRow* m_dllRow = nullptr;
    FluentRow* m_fp16Row = nullptr;
    QLineEdit* m_dllEdit = nullptr;
    QPushButton* m_browseBtn = nullptr;
    FluentToggleSwitch* m_allowFp16 = nullptr;
    QPushButton* m_syncBtn = nullptr;

    FluentCard* m_aboutCard = nullptr;
    QLabel* m_aboutTitle = nullptr;
    QLabel* m_aboutDesc = nullptr;
    QLabel* m_aboutDev = nullptr;
    QLabel* m_aboutLinks = nullptr;
};

} // namespace ls
