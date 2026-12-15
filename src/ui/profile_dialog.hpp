#pragma once

#include "core/config.hpp"
#include "ui/fluent_widgets.hpp"

#include <QDialog>
#include <QLineEdit>
#include <QSpinBox>

namespace ls {

class ProfileDialog : public QDialog {
    Q_OBJECT
public:
    ProfileDialog(const Profile& initial, bool editMode, QWidget* parent = nullptr);

    Profile resultProfile() const;

private:
    Profile m_base;
    QLineEdit* m_titleEdit = nullptr;
    QLineEdit* m_filtersEdit = nullptr;
    FluentToggleSwitch* m_autoScale = nullptr;
    QSpinBox* m_delaySpin = nullptr;
};

} // namespace ls
