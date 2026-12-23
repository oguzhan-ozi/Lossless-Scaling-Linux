#pragma once

#include "core/config.hpp"
#include "core/gnome_helper.hpp"
#include "engine/scaling_session.hpp"
#include "input/global_hotkey.hpp"
#include "ui/manual_page.hpp"
#include "ui/profile_page.hpp"
#include "ui/settings_page.hpp"

#include <QElapsedTimer>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTimer>

#include <utility>

namespace ls {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void startCountdownOrStop();
    void toggleScalingImmediate();
    void showPage(int pageIdx);
    void offerGnomeHelper();
    void applyLanguageOverride(const QString& lang);

public slots:
    // Called over D-Bus by a second copy that is being started: returns our version, and shows the window if asked to
    Q_SCRIPTABLE QString present(bool show);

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
    void autoScaleTick();
    void notifyProblem(const QString& text);
    void sendNotification(const QString& text);
    void checkForUpdate();
    void installGnomeHelper();
    void onUpdateReply(const QByteArray& body);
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
    QLabel* m_updateLabel = nullptr;
    QLabel* m_helperLabel = nullptr;
    GnomeHelper::State m_helperState = GnomeHelper::State::NotNeeded;
    bool m_helperHinted = false;
    QString m_updateVersion;

    QStackedWidget* m_stack = nullptr;
    ProfilePage* m_profilePage = nullptr;
    ManualPage* m_manualPage = nullptr;
    SettingsPage* m_settingsPage = nullptr;

    QTimer* m_countdownTimer = nullptr;
    int m_countdownRemaining = 0;

    // Auto scale: a window is identified by id + pid, since X11 reuses ids after a game restarts
    using WindowKey = std::pair<unsigned long, int>;
    QTimer* m_autoTimer = nullptr;
    WindowKey m_autoPending{};
    WindowKey m_autoDone{}; // last window scaled; not scaled again by itself after the user stops it
    QElapsedTimer m_autoSince;
    bool m_starting = false;

    GlobalHotkey m_hotkey;
    ScalingSession m_session;
    QSystemTrayIcon* m_tray = nullptr;
    bool m_forceExit = false;
};

} // namespace ls
