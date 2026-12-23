#include "ui/settings_page.hpp"
#include "core/i18n.hpp"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>

namespace ls {

SettingsPage::SettingsPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* vp = new QWidget(scroll);
    vp->setObjectName("ScrollViewport");
    auto* v = new QVBoxLayout(vp);
    v->setContentsMargins(24, 14, 24, 24);
    v->setSpacing(14);
    v->setAlignment(Qt::AlignTop);

    m_title = new QLabel(vp);
    m_title->setObjectName("PageTitle");
    v->addWidget(m_title);

    // Interface Card
    m_ifaceCard = new FluentCard("", vp);
    m_hotkeyBtn = new HotkeyRecorderButton("Ctrl+Alt+S", m_ifaceCard);
    m_hotkeyRow = new FluentRow("", m_hotkeyBtn, m_ifaceCard);
    m_ifaceCard->addRow(m_hotkeyRow);

    m_langCombo = makeFluentCombo({}, m_ifaceCard);
    m_langCombo->addItem("System", "System");
    m_langCombo->addItem("English", "en");
    m_langCombo->addItem("Türkçe", "tr");
    m_langCombo->addItem("Français", "fr");
    m_langCombo->addItem("Español", "es");
    m_langCombo->addItem("Português", "pt");
    m_langCombo->addItem("Deutsch", "de");
    m_langCombo->addItem("中文", "zh");
    m_langCombo->addItem("日本語", "ja");
    m_langCombo->addItem("हिन्दी", "hi");
    m_langRow = new FluentRow("", m_langCombo, m_ifaceCard);
    m_ifaceCard->addRow(m_langRow);

    m_themeCombo = makeFluentCombo({}, m_ifaceCard);
    m_themeCombo->addItem("Dark", "Dark");
    m_themeCombo->addItem("Light", "Light");
    m_themeCombo->addItem("System", "System");
    m_themeRow = new FluentRow("", m_themeCombo, m_ifaceCard);
    m_ifaceCard->addRow(m_themeRow);
    v->addWidget(m_ifaceCard);

    // Behavior Card
    m_behCard = new FluentCard("", vp);
    m_minTray = new FluentToggleSwitch(m_behCard);
    m_closeTray = new FluentToggleSwitch(m_behCard);
    m_startup = new FluentToggleSwitch(m_behCard);
    m_updates = new FluentToggleSwitch(m_behCard);
    m_minTrayRow = new FluentRow("", m_minTray, m_behCard);
    m_closeTrayRow = new FluentRow("", m_closeTray, m_behCard);
    m_startupRow = new FluentRow("", m_startup, m_behCard);
    m_updatesRow = new FluentRow("", m_updates, m_behCard);
    m_behCard->addRow(m_minTrayRow);
    m_behCard->addRow(m_closeTrayRow);
    m_behCard->addRow(m_startupRow);
    m_behCard->addRow(m_updatesRow);
    v->addWidget(m_behCard);

    // Engine / Lossless.dll Card
    m_engineCard = new FluentCard("LSFG 3.1 / Lossless.dll", vp);
    auto* dllBox = new QWidget(m_engineCard);
    auto* dllLay = new QHBoxLayout(dllBox);
    dllLay->setContentsMargins(0, 0, 0, 0);
    dllLay->setSpacing(6);
    m_dllEdit = new QLineEdit(dllBox);
    m_dllEdit->setFixedWidth(280);
    m_browseBtn = new QPushButton(dllBox);
    m_browseBtn->setObjectName("FluentButton");
    dllLay->addWidget(m_dllEdit);
    dllLay->addWidget(m_browseBtn);
    m_dllRow = new FluentRow("", dllBox, m_engineCard);
    m_engineCard->addRow(m_dllRow);

    m_allowFp16 = new FluentToggleSwitch(m_engineCard);
    m_fp16Row = new FluentRow("", m_allowFp16, m_engineCard);
    m_engineCard->addRow(m_fp16Row);

    m_syncBtn = new QPushButton(m_engineCard);
    m_syncBtn->setObjectName("FluentButton");
    m_syncBtn->setFixedWidth(220);
    m_engineCard->addWidget(m_syncBtn);
    v->addWidget(m_engineCard);

    // About Card
    m_aboutCard = new FluentCard("", vp);
    auto* aboutBox = new QWidget(m_aboutCard);
    auto* aboutLay = new QHBoxLayout(aboutBox);
    aboutLay->setContentsMargins(0, 4, 0, 4);
    aboutLay->setSpacing(16);

    auto* iconLbl = new QLabel(aboutBox);
    iconLbl->setPixmap(QPixmap(":/assets/app_icon.png").scaled(56, 56, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    iconLbl->setFixedSize(56, 56);
    aboutLay->addWidget(iconLbl, 0, Qt::AlignTop);

    auto* infoLay = new QVBoxLayout();
    infoLay->setContentsMargins(0, 0, 0, 0);
    infoLay->setSpacing(4);

    m_aboutTitle = new QLabel("Lossless Scaling Linux " APP_VERSION, aboutBox);
    m_aboutTitle->setStyleSheet("font-size: 15px; font-weight: 600;");
    m_aboutDesc = new QLabel(aboutBox);
    m_aboutDesc->setWordWrap(true);
    m_aboutDesc->setStyleSheet("color: #A8A8A8;");
    m_aboutDev = new QLabel(aboutBox);
    m_aboutLinks = new QLabel(aboutBox);
    m_aboutLinks->setOpenExternalLinks(true);
    m_aboutLinks->setTextFormat(Qt::RichText);

    infoLay->addWidget(m_aboutTitle);
    infoLay->addWidget(m_aboutDesc);
    infoLay->addWidget(m_aboutDev);
    infoLay->addWidget(m_aboutLinks);
    aboutLay->addLayout(infoLay, 1);

    m_aboutCard->addWidget(aboutBox);
    v->addWidget(m_aboutCard);
    v->addStretch(1);

    scroll->setWidget(vp);
    root->addWidget(scroll);

    connect(m_hotkeyBtn, &HotkeyRecorderButton::hotkeyChanged, this, [this](const QString&) {
        if (!m_loading) emitChange();
    });
    connect(m_langCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!m_loading) emitChange();
    });
    connect(m_themeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!m_loading) emitChange();
    });
    connect(m_minTray, &FluentToggleSwitch::toggled, this, [this](bool) {
        if (!m_loading) emitChange();
    });
    connect(m_closeTray, &FluentToggleSwitch::toggled, this, [this](bool) {
        if (!m_loading) emitChange();
    });
    connect(m_startup, &FluentToggleSwitch::toggled, this, [this](bool) {
        if (!m_loading) emitChange();
    });
    connect(m_updates, &FluentToggleSwitch::toggled, this, [this](bool) {
        if (!m_loading) emitChange();
    });
    connect(m_allowFp16, &FluentToggleSwitch::toggled, this, [this](bool) {
        if (!m_loading) emitChange();
    });
    connect(m_dllEdit, &QLineEdit::editingFinished, this, [this]() {
        if (!m_loading) emitChange();
    });
    connect(m_browseBtn, &QPushButton::clicked, this, [this]() {
        const QString f = QFileDialog::getOpenFileName(this, "Lossless.dll", m_dllEdit->text(), "DLL (*.dll);;All (*)");
        if (!f.isEmpty()) {
            m_dllEdit->setText(f);
            emitChange();
        }
    });
    connect(m_syncBtn, &QPushButton::clicked, this, &SettingsPage::syncLsfgVkRequested);

    retranslate();
}

void SettingsPage::loadConfig(const AppConfig& cfg) {
    m_loading = true;
    m_cfg = cfg;
    m_hotkeyBtn->setHotkey(cfg.scaleHotkey);
    int li = m_langCombo->findData(cfg.language);
    if (li >= 0) m_langCombo->setCurrentIndex(li);
    int ti = m_themeCombo->findData(cfg.theme);
    if (ti >= 0) m_themeCombo->setCurrentIndex(ti);
    m_minTray->setChecked(cfg.minimizeToTray, false);
    m_closeTray->setChecked(cfg.closeToTray, false);
    m_startup->setChecked(cfg.startAtStartup, false);
    m_updates->setChecked(cfg.checkUpdates, false);
    m_dllEdit->setText(cfg.dllPath);
    m_allowFp16->setChecked(cfg.allowFp16, false);
    m_loading = false;
}

void SettingsPage::emitChange() {
    m_cfg.scaleHotkey = m_hotkeyBtn->hotkey();
    m_cfg.language = m_langCombo->currentData().toString();
    m_cfg.theme = m_themeCombo->currentData().toString();
    m_cfg.minimizeToTray = m_minTray->isChecked();
    m_cfg.closeToTray = m_closeTray->isChecked();
    m_cfg.startAtStartup = m_startup->isChecked();
    m_cfg.checkUpdates = m_updates->isChecked();
    m_cfg.dllPath = m_dllEdit->text().trimmed();
    m_cfg.allowFp16 = m_allowFp16->isChecked();
    emit configChanged(m_cfg);
}

void SettingsPage::retranslate() {
    m_loading = true;
    m_title->setText(I18n::tr("Settings"));
    m_ifaceCard->setTitle(I18n::tr("SettingsInterface"));
    m_hotkeyRow->setLabel(I18n::tr("ScaleHotkey"));
    m_langRow->setLabel(I18n::tr("Language"));
    m_themeRow->setLabel(I18n::tr("Theme"));
    m_langCombo->setItemText(0, I18n::tr("LanguageSystem"));
    m_themeCombo->setItemText(0, I18n::tr("ThemeDark"));
    m_themeCombo->setItemText(1, I18n::tr("ThemeLight"));
    m_themeCombo->setItemText(2, I18n::tr("LanguageSystem"));

    m_behCard->setTitle(I18n::tr("SettingsBehavior"));
    m_minTrayRow->setLabel(I18n::tr("MinimizeToTray"));
    m_closeTrayRow->setLabel(I18n::tr("CloseToTray"));
    m_startupRow->setLabel(I18n::tr("StartAtStartup"));
    m_updatesRow->setLabel(I18n::tr("CheckUpdates"));

    m_dllRow->setLabel(I18n::tr("LosslessDll"));
    m_browseBtn->setText(I18n::tr("Browse"));
    m_fp16Row->setLabel(I18n::tr("AllowFp16"));
    m_syncBtn->setText(I18n::tr("SyncLsfgVk"));

    m_aboutCard->setTitle(I18n::tr("About"));
    m_aboutDesc->setText(I18n::tr("AboutDesc"));
    m_aboutDev->setText(QString("%1: <b>Oğuzhan Arslan</b>").arg(I18n::tr("Developer")));
    m_aboutLinks->setText(QString(
        "<a href=\"https://github.com/oguzhan-ozi\" style=\"color:#38BDF8; text-decoration:none;\">github.com/oguzhan-ozi</a>"
        " &nbsp;•&nbsp; "
        "<a href=\"https://github.com/oguzhan-ozi/Lossless-Scaling-Linux\" style=\"color:#38BDF8; text-decoration:none;\">Lossless-Scaling-Linux</a>"
        " &nbsp;•&nbsp; MIT License"
    ));

    const QString onT = I18n::tr("On");
    const QString offT = I18n::tr("Off");
    for (FluentToggleSwitch* sw : {m_minTray, m_closeTray, m_startup, m_updates, m_allowFp16}) {
        sw->setStateTexts(onT, offT);
    }
    m_loading = false;
}

void SettingsPage::setLightTheme(bool light) {
    for (FluentToggleSwitch* sw : {m_minTray, m_closeTray, m_startup, m_updates, m_allowFp16}) {
        sw->setLightTheme(light);
    }
}

} // namespace ls
