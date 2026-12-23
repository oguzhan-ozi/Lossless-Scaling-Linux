#include "ui/main_window.hpp"
#include "capture/display_info.hpp"
#include "core/dll_loader.hpp"
#include "core/i18n.hpp"
#include "ui/fluent_theme.hpp"
#include "ui/fluent_widgets.hpp"
#include "ui/profile_dialog.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QFile>
#include <QHBoxLayout>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QVBoxLayout>

namespace ls {

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    m_cfg = ConfigManager::load();
    I18n::setLanguage(m_cfg.language);

    setWindowTitle("Lossless Scaling " APP_VERSION);
    setWindowIcon(Icons::appIcon());
    resize(1040, 790);
    setMinimumSize(820, 620);

    // Check shaders availability once for status reporting
    if (!m_cfg.dllPath.isEmpty()) {
        const DllShaders dll = DllLoader::loadFromFile(m_cfg.dllPath.toStdString());
        if (dll.valid) {
            m_shaderCount = dll.spirvCount;
        } else {
            m_shaderErr = QString::fromStdString(dll.error);
        }
    }

    buildUi();
    setupTray();
    refreshThemeAndIcons();
    populateProfilesList();

    // Enumerate Vulkan GPUs and displays
    const auto gpus = DisplayInfo::enumerateGpus();
    const auto monitors = DisplayInfo::enumerateMonitors();
    std::vector<std::string> dispDescs;
    dispDescs.reserve(monitors.size());
    for (const auto& m : monitors) dispDescs.push_back(m.description);
    m_profilePage->refreshDevices(gpus, dispDescs);

    if (!m_cfg.profiles.empty()) {
        const int idx = std::clamp(m_cfg.selectedProfileIndex, 0, static_cast<int>(m_cfg.profiles.size()) - 1);
        m_profileList->setCurrentRow(idx);
        m_profilePage->loadProfile(m_cfg.profiles[idx]);
    }
    m_settingsPage->loadConfig(m_cfg);

    m_countdownTimer = new QTimer(this);
    m_countdownTimer->setInterval(1000);
    connect(m_countdownTimer, &QTimer::timeout, this, &MainWindow::onCountdownTick);

    connect(&m_hotkey, &GlobalHotkey::hotkeyTriggered, this, &MainWindow::toggleScalingImmediate, Qt::QueuedConnection);
    m_hotkey.setHotkey(m_cfg.scaleHotkey);
    m_hotkey.start();

    connect(&m_session, &ScalingSession::statusUpdated, this, [this](const QString& text) {
        m_statusLabel->setText(text);
    }, Qt::QueuedConnection);
    connect(&m_session, &ScalingSession::sessionStopped, this, [this](const QString& err) {
        if (m_session.isRunning()) return; // queued by an earlier session; a new one has started since
        stopScalingSession();
        if (!err.isEmpty()) notifyProblem(I18n::tr("SessionError").arg(err));
    }, Qt::QueuedConnection);

    GnomeHelper::updateInstalled();
    m_helperState = GnomeHelper::state();

    m_autoTimer = new QTimer(this);
    connect(m_autoTimer, &QTimer::timeout, this, &MainWindow::autoScaleTick);
    m_autoTimer->start(1000);
    if (m_cfg.checkUpdates) checkForUpdate();

    retranslateUi();
    updateReadyStatus();
}

MainWindow::~MainWindow() {
    m_hotkey.stop();
    m_session.stop();
}

void MainWindow::buildUi() {
    auto* root = new QWidget(this);
    root->setObjectName("RootWidget");
    setCentralWidget(root);

    auto* outer = new QVBoxLayout(root);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // Top Header Bar
    auto* topBar = new QWidget(root);
    topBar->setObjectName("TopHeaderBar");
    topBar->setFixedHeight(46);
    auto* topLay = new QHBoxLayout(topBar);
    topLay->setContentsMargins(18, 8, 16, 4);
    topLay->setSpacing(12);

    m_sidebarTitle = new QLabel(I18n::tr("GameProfiles"), topBar);
    m_sidebarTitle->setObjectName("SidebarTitle");
    topLay->addWidget(m_sidebarTitle);
    topLay->addStretch(1);

    m_scaleBtn = new QPushButton(I18n::tr("Scale"), topBar);
    m_scaleBtn->setObjectName("AccentButton");
    m_scaleBtn->setFixedSize(92, 30);
    m_scaleBtn->setCursor(Qt::PointingHandCursor);
    connect(m_scaleBtn, &QPushButton::clicked, this, &MainWindow::onScaleButtonClicked);
    topLay->addWidget(m_scaleBtn);

    outer->addWidget(topBar);

    // Middle Split: Left Sidebar + Right Stacked Content
    auto* midLay = new QHBoxLayout();
    midLay->setContentsMargins(0, 0, 0, 0);
    midLay->setSpacing(0);

    auto* sidebar = new QWidget(root);
    sidebar->setObjectName("Sidebar");
    sidebar->setFixedWidth(214);
    auto* sideLay = new QVBoxLayout(sidebar);
    sideLay->setContentsMargins(12, 4, 8, 12);
    sideLay->setSpacing(8);

    m_profileList = new QListWidget(sidebar);
    m_profileList->setObjectName("ProfileList");
    m_profileList->setMinimumHeight(340);
    connect(m_profileList, &QListWidget::currentRowChanged, this, &MainWindow::onProfileSelected);
    sideLay->addWidget(m_profileList, 1);

    auto* toolRow = new QHBoxLayout();
    toolRow->setSpacing(6);
    m_addBtn = new QPushButton(sidebar);
    m_addBtn->setObjectName("AccentButton");
    m_addBtn->setFixedHeight(30);
    m_addBtn->setCursor(Qt::PointingHandCursor);
    connect(m_addBtn, &QPushButton::clicked, this, &MainWindow::onAddProfile);

    m_editBtn = new QPushButton(sidebar);
    m_editBtn->setObjectName("IconToolButton");
    m_editBtn->setFixedSize(34, 30);
    m_editBtn->setCursor(Qt::PointingHandCursor);
    connect(m_editBtn, &QPushButton::clicked, this, &MainWindow::onEditProfile);

    m_delBtn = new QPushButton(sidebar);
    m_delBtn->setObjectName("IconToolButton");
    m_delBtn->setFixedSize(34, 30);
    m_delBtn->setCursor(Qt::PointingHandCursor);
    connect(m_delBtn, &QPushButton::clicked, this, &MainWindow::onDeleteProfile);

    toolRow->addWidget(m_addBtn, 1);
    toolRow->addWidget(m_editBtn);
    toolRow->addWidget(m_delBtn);
    sideLay->addLayout(toolRow);

    sideLay->addSpacing(12);

    m_manualBtn = new QPushButton(sidebar);
    m_manualBtn->setObjectName("SidebarNavButton");
    m_manualBtn->setIconSize(QSize(16, 16));
    m_manualBtn->setCursor(Qt::PointingHandCursor);
    connect(m_manualBtn, &QPushButton::clicked, this, [this]() {
        m_stack->setCurrentWidget(m_manualPage);
        m_manualBtn->setProperty("active", true);
        m_settingsBtn->setProperty("active", false);
        m_manualBtn->style()->polish(m_manualBtn);
        m_settingsBtn->style()->polish(m_settingsBtn);
    });

    m_settingsBtn = new QPushButton(sidebar);
    m_settingsBtn->setObjectName("SidebarNavButton");
    m_settingsBtn->setIconSize(QSize(16, 16));
    m_settingsBtn->setCursor(Qt::PointingHandCursor);
    connect(m_settingsBtn, &QPushButton::clicked, this, [this]() {
        m_stack->setCurrentWidget(m_settingsPage);
        m_manualBtn->setProperty("active", false);
        m_settingsBtn->setProperty("active", true);
        m_manualBtn->style()->polish(m_manualBtn);
        m_settingsBtn->style()->polish(m_settingsBtn);
    });

    sideLay->addWidget(m_manualBtn);
    sideLay->addWidget(m_settingsBtn);
    midLay->addWidget(sidebar);

    m_stack = new QStackedWidget(root);
    m_profilePage = new ProfilePage(m_stack);
    m_manualPage = new ManualPage(m_stack);
    m_settingsPage = new SettingsPage(m_stack);
    m_stack->addWidget(m_profilePage);
    m_stack->addWidget(m_manualPage);
    m_stack->addWidget(m_settingsPage);
    midLay->addWidget(m_stack, 1);

    outer->addLayout(midLay, 1);

    // Subtle footer status bar
    auto* footer = new QWidget(root);
    footer->setFixedHeight(26);
    auto* footLay = new QHBoxLayout(footer);
    footLay->setContentsMargins(14, 0, 16, 4);
    m_statusLabel = new QLabel(footer);
    m_statusLabel->setObjectName("StatusLabel");
    m_statusLabel->setMinimumWidth(1); // long status texts must not widen the window
    footLay->addWidget(m_statusLabel, 1);
    m_helperLabel = new QLabel(footer);
    m_helperLabel->setObjectName("StatusLabel");
    m_helperLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    connect(m_helperLabel, &QLabel::linkActivated, this, &MainWindow::installGnomeHelper);
    footLay->addWidget(m_helperLabel);
    footLay->addSpacing(12);
    m_updateLabel = new QLabel(footer);
    m_updateLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_updateLabel->setOpenExternalLinks(true);
    footLay->addWidget(m_updateLabel);
    outer->addWidget(footer);

    connect(m_profilePage, &ProfilePage::profileModified, this, &MainWindow::onProfileModified);
    connect(m_settingsPage, &SettingsPage::configChanged, this, &MainWindow::onConfigChanged);
    connect(m_settingsPage, &SettingsPage::syncLsfgVkRequested, this, &MainWindow::onSyncLsfgVk);
}

void MainWindow::setupTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    m_tray = new QSystemTrayIcon(Icons::appIcon(), this);
    m_tray->setToolTip("Lossless Scaling Linux");

    auto* menu = new QMenu(this);
    auto* toggleAct = menu->addAction(I18n::tr("Scale"));
    connect(toggleAct, &QAction::triggered, this, &MainWindow::toggleScalingImmediate);
    auto* showAct = menu->addAction(I18n::tr("Show"));
    connect(showAct, &QAction::triggered, this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    menu->addSeparator();
    auto* exitAct = menu->addAction(I18n::tr("Exit"));
    connect(exitAct, &QAction::triggered, this, [this]() {
        m_forceExit = true;
        close();
    });
    m_tray->setContextMenu(menu);
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            if (isVisible()) hide();
            else { showNormal(); raise(); activateWindow(); }
        }
    });
    m_tray->show();
}

void MainWindow::populateProfilesList() {
    const bool blocked = m_profileList->blockSignals(true);
    m_profileList->clear();
    for (const auto& p : m_cfg.profiles) {
        m_profileList->addItem(p.name);
    }
    m_profileList->blockSignals(blocked);
}

void MainWindow::refreshThemeAndIcons() {
    FluentTheme::apply(*qApp, m_cfg.theme);
    const bool light = !FluentTheme::isDark(m_cfg.theme);
    const QColor iconCol = light ? QColor("#222222") : QColor("#E0E0E0");
    m_addBtn->setIcon(Icons::plusIcon(QColor("#0B0B0B")));
    m_editBtn->setIcon(Icons::editIcon(iconCol));
    m_delBtn->setIcon(Icons::trashIcon(iconCol));
    m_manualBtn->setIcon(Icons::manualIcon(iconCol));
    m_settingsBtn->setIcon(Icons::settingsIcon(iconCol));
    m_profilePage->setLightTheme(light);
    m_settingsPage->setLightTheme(light);
}

void MainWindow::retranslateUi() {
    m_sidebarTitle->setText(I18n::tr("GameProfiles"));
    m_manualBtn->setText("  " + I18n::tr("Manual"));
    m_settingsBtn->setText("  " + I18n::tr("Settings"));
    if (m_session.isRunning()) {
        m_scaleBtn->setText(I18n::tr("Unscale"));
    } else if (m_countdownRemaining > 0) {
        m_scaleBtn->setText(QString::number(m_countdownRemaining));
    } else {
        m_scaleBtn->setText(I18n::tr("Scale"));
    }
    if (m_helperState == GnomeHelper::State::Missing) {
        m_helperLabel->setText(QString("<a href=\"install\" style=\"color:#38BDF8;\">%1</a>").arg(I18n::tr("HelperInstall")));
    } else if (m_helperState == GnomeHelper::State::NeedsRelogin) {
        m_helperLabel->setText(I18n::tr("HelperRelogin"));
    }
    if (!m_updateVersion.isEmpty()) {
        m_updateLabel->setText(QString("<a href=\"https://github.com/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest\" "
                                       "style=\"color:#38BDF8;\">%1</a>").arg(I18n::tr("UpdateAvailable").arg(m_updateVersion)));
    }
    m_profilePage->retranslate();
    m_manualPage->retranslate();
    m_settingsPage->retranslate();
}

void MainWindow::updateReadyStatus() {
    const QString shaderStr = (m_shaderCount > 0)
        ? QString("LSFG 3.1 (%1 SPIR-V)").arg(m_shaderCount)
        : (m_shaderErr.isEmpty() ? QString("Lossless.dll missing") : m_shaderErr);
    m_statusLabel->setText(I18n::tr("StatusReady").arg(m_cfg.scaleHotkey, shaderStr));
}

Profile MainWindow::activeProfile() const {
    if (m_cfg.profiles.empty()) return Profile{};
    const int idx = std::clamp(m_cfg.selectedProfileIndex, 0, static_cast<int>(m_cfg.profiles.size()) - 1);
    return m_cfg.profiles[idx];
}

void MainWindow::onProfileSelected(int row) {
    if (row < 0 || row >= static_cast<int>(m_cfg.profiles.size())) return;
    m_cfg.selectedProfileIndex = row;
    m_profilePage->loadProfile(m_cfg.profiles[row]);
    m_stack->setCurrentWidget(m_profilePage);
    m_manualBtn->setProperty("active", false);
    m_settingsBtn->setProperty("active", false);
    m_manualBtn->style()->polish(m_manualBtn);
    m_settingsBtn->style()->polish(m_settingsBtn);
    ConfigManager::save(m_cfg);
}

void MainWindow::onAddProfile() {
    Profile base = activeProfile();
    base.name = "New Game";
    ProfileDialog dlg(base, false, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_cfg.profiles.push_back(dlg.resultProfile());
        m_cfg.selectedProfileIndex = static_cast<int>(m_cfg.profiles.size()) - 1;
        populateProfilesList();
        m_profileList->setCurrentRow(m_cfg.selectedProfileIndex);
        ConfigManager::save(m_cfg);
    }
}

void MainWindow::onEditProfile() {
    const int idx = m_profileList->currentRow();
    if (idx < 0 || idx >= static_cast<int>(m_cfg.profiles.size())) return;
    ProfileDialog dlg(m_cfg.profiles[idx], true, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_cfg.profiles[idx] = dlg.resultProfile();
        populateProfilesList();
        m_profileList->setCurrentRow(idx);
        m_profilePage->loadProfile(m_cfg.profiles[idx]);
        ConfigManager::save(m_cfg);
    }
}

void MainWindow::onDeleteProfile() {
    const int idx = m_profileList->currentRow();
    if (idx <= 0 || idx >= static_cast<int>(m_cfg.profiles.size())) return; // keep Default
    const QString name = m_cfg.profiles[idx].name;
    if (QMessageBox::question(this, I18n::tr("EditProfile"), I18n::tr("RemoveConfirm").arg(name)) != QMessageBox::Yes) {
        return;
    }
    m_cfg.profiles.erase(m_cfg.profiles.begin() + idx);
    m_cfg.selectedProfileIndex = std::max(0, idx - 1);
    populateProfilesList();
    m_profileList->setCurrentRow(m_cfg.selectedProfileIndex);
    ConfigManager::save(m_cfg);
}

void MainWindow::onProfileModified(const Profile& updated) {
    const int idx = m_profileList->currentRow();
    if (idx >= 0 && idx < static_cast<int>(m_cfg.profiles.size())) {
        m_cfg.profiles[idx] = updated;
        ConfigManager::save(m_cfg);
    }
}

void MainWindow::onConfigChanged(const AppConfig& newCfg) {
    const bool langChanged = (newCfg.language != m_cfg.language);
    const bool themeChanged = (newCfg.theme != m_cfg.theme);
    const bool hotkeyChanged = (newCfg.scaleHotkey != m_cfg.scaleHotkey);
    const bool dllChanged = (newCfg.dllPath != m_cfg.dllPath);
    const bool startupChanged = (newCfg.startAtStartup != m_cfg.startAtStartup);

    // The settings page holds a copy from startup; these are changed elsewhere since
    AppConfig merged = newCfg;
    merged.profiles = m_cfg.profiles;
    merged.selectedProfileIndex = m_cfg.selectedProfileIndex;
    merged.notifiedVersion = m_cfg.notifiedVersion;
    merged.helperOffered = m_cfg.helperOffered;
    m_cfg = merged;
    ConfigManager::save(m_cfg);

    if (startupChanged) ConfigManager::updateAutostartDesktop(m_cfg.startAtStartup);
    if (hotkeyChanged) m_hotkey.setHotkey(m_cfg.scaleHotkey);
    if (dllChanged) {
        const DllShaders dll = DllLoader::loadFromFile(m_cfg.dllPath.toStdString());
        m_shaderCount = dll.valid ? dll.spirvCount : 0;
        m_shaderErr = QString::fromStdString(dll.error);
    }
    if (langChanged) {
        I18n::setLanguage(m_cfg.language);
        retranslateUi();
    }
    if (themeChanged) {
        refreshThemeAndIcons();
    }
    updateReadyStatus();
}

void MainWindow::onSyncLsfgVk() {
    const bool ok = ConfigManager::exportToLsfgVkToml(m_cfg, activeProfile());
    m_statusLabel->setText(ok ? "Exported active profile to ~/.config/lsfg-vk/conf.toml"
                              : "Failed to write ~/.config/lsfg-vk/conf.toml");
}

void MainWindow::onScaleButtonClicked() {
    startCountdownOrStop();
}

void MainWindow::startCountdownOrStop() {
    if (m_starting) return;
    if (m_session.isRunning()) {
        stopScalingSession();
        return;
    }
    if (m_countdownRemaining > 0) {
        m_countdownTimer->stop();
        m_countdownRemaining = 0;
        m_scaleBtn->setObjectName("AccentButton");
        m_scaleBtn->setText(I18n::tr("Scale"));
        m_scaleBtn->style()->polish(m_scaleBtn);
        updateReadyStatus();
        return;
    }
    m_countdownRemaining = 5;
    m_scaleBtn->setObjectName("AccentButton");
    m_scaleBtn->setText("5");
    m_scaleBtn->style()->polish(m_scaleBtn);
    m_statusLabel->setText(I18n::tr("StatusCountdown").arg(m_countdownRemaining));
    m_countdownTimer->start();
}

void MainWindow::onCountdownTick() {
    --m_countdownRemaining;
    if (m_countdownRemaining > 0) {
        m_scaleBtn->setText(QString::number(m_countdownRemaining));
        m_statusLabel->setText(I18n::tr("StatusCountdown").arg(m_countdownRemaining));
    } else {
        m_countdownTimer->stop();
        startScalingSession();
    }
}

void MainWindow::showPage(int pageIdx) {
    if (m_stack && pageIdx >= 0 && pageIdx < m_stack->count()) {
        m_stack->setCurrentIndex(pageIdx);
    }
}

void MainWindow::applyLanguageOverride(const QString& lang) {
    if (lang.isEmpty()) return;
    I18n::setLanguage(lang);
    retranslateUi();
    updateReadyStatus();
}

void MainWindow::toggleScalingImmediate() {
    if (m_starting) return;
    if (m_countdownRemaining > 0) {
        m_countdownTimer->stop();
        m_countdownRemaining = 0;
    }
    if (m_session.isRunning()) {
        stopScalingSession();
    } else {
        startScalingSession();
    }
}

// Shown in the status bar, and as a desktop notification when the user is not looking at this window
void MainWindow::notifyProblem(const QString& text) {
    m_statusLabel->setText(text);
    if (!isActiveWindow()) sendNotification(text);
}

void MainWindow::offerGnomeHelper() {
    if (m_helperState != GnomeHelper::State::Missing || m_cfg.helperOffered) return;
    m_cfg.helperOffered = true;
    ConfigManager::save(m_cfg);
    installGnomeHelper();
}

void MainWindow::installGnomeHelper() {
    if (QMessageBox::question(this, I18n::tr("HelperInstall"), I18n::tr("HelperConfirm")) != QMessageBox::Yes) return;
    if (!GnomeHelper::install()) {
        m_statusLabel->setText(I18n::tr("HelperFailed"));
        return;
    }
    m_helperState = GnomeHelper::State::NeedsRelogin;
    retranslateUi();
    QMessageBox::information(this, windowTitle(), I18n::tr("HelperRelogin"));
}

void MainWindow::checkForUpdate() {
    auto* net = new QNetworkAccessManager(this);
    QNetworkRequest req(QUrl("https://api.github.com/repos/oguzhan-ozi/Lossless-Scaling-Linux/releases/latest"));
    req.setTransferTimeout(10000);
    QNetworkReply* reply = net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, net, reply]() {
        // Offline or rate limited: stay silent, the next start tries again
        if (reply->error() == QNetworkReply::NoError) onUpdateReply(reply->readAll());
        net->deleteLater();
    });
}

void MainWindow::onUpdateReply(const QByteArray& body) {
    m_updateVersion = newerReleaseVersion(body, APP_VERSION);
    if (m_updateVersion.isEmpty()) return;
    retranslateUi();
    if (m_cfg.notifiedVersion == m_updateVersion) return;
    m_cfg.notifiedVersion = m_updateVersion;
    ConfigManager::save(m_cfg);
    sendNotification(I18n::tr("UpdateAvailable").arg(m_updateVersion) +
                     "\ngithub.com/oguzhan-ozi/Lossless-Scaling-Linux/releases");
}

void MainWindow::sendNotification(const QString& text) {
    QDBusMessage msg = QDBusMessage::createMethodCall("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                                      "org.freedesktop.Notifications", "Notify");
    msg << "Lossless Scaling" << 0u << "lossless-scaling-linux" << "Lossless Scaling" << text
        << QStringList{} << QVariantMap{} << -1;
    QDBusConnection::sessionBus().asyncCall(msg);
}

// shortcut: only sees X11/XWayland windows (most Proton games); GNOME offers apps no way to query the focused
// native Wayland window, add a backend per compositor if that is needed.
void MainWindow::autoScaleTick() {
    if (m_starting || m_session.isRunning() || m_countdownRemaining > 0) return;
    if (std::none_of(m_cfg.profiles.begin(), m_cfg.profiles.end(),
                     [](const Profile& p) { return p.autoScale && !p.filters.isEmpty(); })) return;

    const ActiveWindowInfo win = DisplayInfo::queryActiveX11Window();
    const WindowKey key{win.x11Window, win.pid};
    if (win.x11Window == 0 || win.pid == QCoreApplication::applicationPid() || key == m_autoDone) {
        m_autoPending = {};
        return;
    }
    QFile cmdline(QString("/proc/%1/cmdline").arg(win.pid));
    QString process;
    if (cmdline.open(QIODevice::ReadOnly)) {
        const QString exe = QString::fromLocal8Bit(cmdline.readAll().split('\0').first());
        process = exe.mid(std::max(exe.lastIndexOf('/'), exe.lastIndexOf('\\')) + 1); // Wine reports Z:\...\game.exe
    }
    const int idx = findAutoScaleProfile(
        m_cfg.profiles, {QString::fromStdString(win.title), QString::fromStdString(win.wmClass), process});
    if (idx < 0) {
        m_autoPending = {};
        return;
    }
    if (key != m_autoPending) {
        m_autoPending = key;
        m_autoSince.start();
    }
    if (m_autoSince.elapsed() < m_cfg.profiles[idx].delaySeconds * 1000LL) return;
    m_profileList->setCurrentRow(idx);
    startScalingSession();
}

void MainWindow::startScalingSession() {
    if (m_starting) return; // the portal's window picker runs an event loop inside start()
    const ActiveWindowInfo win = DisplayInfo::queryActiveX11Window();
    m_autoDone = {win.x11Window, win.pid};
    std::string err;
    const Profile prof = activeProfile();
    m_starting = true;
    const bool started = m_session.start(m_cfg, prof, &err);
    m_starting = false;
    if (!started) {
        m_scaleBtn->setObjectName("AccentButton");
        m_scaleBtn->setText(I18n::tr("Scale"));
        m_scaleBtn->style()->polish(m_scaleBtn);
        notifyProblem(I18n::tr("StartFailed").arg(QString::fromStdString(err)));
        return;
    }
    m_scaleBtn->setObjectName("AccentActiveButton");
    m_scaleBtn->setText(I18n::tr("Unscale"));
    m_scaleBtn->style()->polish(m_scaleBtn);
    m_statusLabel->setText(I18n::tr("StatusScaling").arg(prof.fgType, m_cfg.scaleHotkey));
    if (!m_helperHinted && (m_helperState == GnomeHelper::State::Missing || m_helperState == GnomeHelper::State::NeedsRelogin)) {
        m_helperHinted = true; // once per run: without the helper, menus stay hidden and moved windows are not followed
        sendNotification(I18n::tr(m_helperState == GnomeHelper::State::Missing ? "HelperInstall" : "HelperRelogin"));
    }
}

void MainWindow::stopScalingSession() {
    m_session.stop(); // also after a failed session, whose overlay and threads are still around
    m_scaleBtn->setObjectName("AccentButton");
    m_scaleBtn->setText(I18n::tr("Scale"));
    m_scaleBtn->style()->polish(m_scaleBtn);
    updateReadyStatus();
}

QString MainWindow::present(bool show) {
    if (show) {
        hide(); // Wayland apps cannot bring back a minimized window, but a newly shown one appears on top
        showNormal();
        raise();
        activateWindow();
    }
    return QCoreApplication::applicationVersion();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!m_forceExit && m_cfg.closeToTray && m_tray && m_tray->isVisible()) {
        hide();
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::WindowStateChange && isMinimized() && m_cfg.minimizeToTray && m_tray && m_tray->isVisible()) {
        QTimer::singleShot(0, this, &QWidget::hide);
    }
    QMainWindow::changeEvent(event);
}

} // namespace ls
