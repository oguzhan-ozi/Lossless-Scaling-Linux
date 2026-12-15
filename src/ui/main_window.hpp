#pragma once

#include "core/config.hpp"
#include "engine/scaling_session.hpp"
#include "input/global_hotkey.hpp"
#include "ui/manual_page.hpp"
#include "ui/profile_page.hpp"
#include "ui/settings_page.hpp"

#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTimer>

namespace ls {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void startCountdownOrStop();
    void toggleScalingImmediate();
    void showPage(int pageIdx);
    void applyLanguageOverride(const QString& lang);

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;

private slots:
    void onProfileSelected(int row);
    void onAddProfile();
    void onEditProfile();
    void onDeleteProfile();
    void onScaleButtonClicked();
    void onCountdownTick();
    void onProfileModified(const Profile& updated);
    void onConfigChanged(const AppConfig& newCfg);
    void onSyncLsfgVk();

private:
    void buildUi();
    void setupTray();
    void populateProfilesList();
    void refreshThemeAndIcons();
    void retranslateUi();
    void updateReadyStatus();
    void startScalingSession();
    void stopScalingSession();
    Profile activeProfile() const;

    AppConfig m_cfg;
    int m_shaderCount = 0;
    QString m_shaderErr;

    QLabel* m_sidebarTitle = nullptr;
    QListWidget* m_profileList = nullptr;
    QPushButton* m_addBtn = nullptr;
    QPushButton* m_editBtn = nullptr;
    QPushButton* m_delBtn = nullptr;
    QPushButton* m_manualBtn = nullptr;
    QPushButton* m_settingsBtn = nullptr;
    QPushButton* m_scaleBtn = nullptr;
    QLabel* m_statusLabel = nullptr;

    QStackedWidget* m_stack = nullptr;
    ProfilePage* m_profilePage = nullptr;
    ManualPage* m_manualPage = nullptr;
    SettingsPage* m_settingsPage = nullptr;

    QTimer* m_countdownTimer = nullptr;
    int m_countdownRemaining = 0;

    GlobalHotkey m_hotkey;
    ScalingSession m_session;
    QSystemTrayIcon* m_tray = nullptr;
    bool m_forceExit = false;
};

} // namespace ls
