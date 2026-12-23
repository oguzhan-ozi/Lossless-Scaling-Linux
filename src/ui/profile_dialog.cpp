#include "ui/profile_dialog.hpp"
#include "core/i18n.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace ls {

ProfileDialog::ProfileDialog(const Profile& initial, bool editMode, QWidget* parent)
    : QDialog(parent), m_base(initial) {
    setWindowTitle(editMode ? I18n::tr("EditProfile") : I18n::tr("NewProfile"));
    setModal(true);
    setFixedWidth(400);

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(20, 18, 20, 18);
    v->setSpacing(12);

    auto* titleLbl = new QLabel(editMode ? I18n::tr("EditProfile") : I18n::tr("NewProfile"), this);
    titleLbl->setObjectName("PageTitle");
    v->addWidget(titleLbl);

    auto* nameLbl = new QLabel(I18n::tr("Title"), this);
    m_titleEdit = new QLineEdit(initial.name, this);
    v->addWidget(nameLbl);
    v->addWidget(m_titleEdit);

    auto* filtLbl = new QLabel(I18n::tr("Filters"), this);
    m_filtersEdit = new QLineEdit(initial.filters, this);
    m_filtersEdit->setPlaceholderText("eldenring, cyberpunk2077");
    v->addWidget(filtLbl);
    v->addWidget(m_filtersEdit);

    m_autoScale = new FluentToggleSwitch(this);
    m_autoScale->setStateTexts(I18n::tr("On"), I18n::tr("Off"));
    m_autoScale->setChecked(initial.autoScale, false);
    v->addWidget(new FluentRow(I18n::tr("AutoScale"), m_autoScale, this));

    auto* hint = new QLabel(I18n::tr("AutoScaleHint"), this);
    hint->setObjectName("StatusLabel");
    hint->setWordWrap(true);
    v->addWidget(hint);

    m_delaySpin = makeFluentSpin(0, 30, initial.delaySeconds, this);
    v->addWidget(new FluentRow(I18n::tr("Delay"), m_delaySpin, this));

    auto* btns = new QHBoxLayout();
    btns->setSpacing(10);
    btns->addStretch(1);

    auto* cancelBtn = new QPushButton(I18n::tr("Cancel"), this);
    cancelBtn->setObjectName("FluentButton");
    auto* okBtn = new QPushButton(editMode ? I18n::tr("Save") : I18n::tr("Add"), this);
    okBtn->setObjectName("AccentButton");

    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(okBtn, &QPushButton::clicked, this, [this]() {
        if (!m_titleEdit->text().trimmed().isEmpty()) {
            accept();
        }
    });

    btns->addWidget(cancelBtn);
    btns->addWidget(okBtn);
    v->addLayout(btns);
}

Profile ProfileDialog::resultProfile() const {
    Profile p = m_base;
    p.name = m_titleEdit->text().trimmed();
    p.filters = m_filtersEdit->text().trimmed();
    p.autoScale = m_autoScale->isChecked();
    p.delaySeconds = m_delaySpin->value();
    return p;
}

} // namespace ls
