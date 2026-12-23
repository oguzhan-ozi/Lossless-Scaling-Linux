#include "ui/fluent_theme.hpp"

#include <QPalette>
#include <QStyleHints>

namespace ls {

bool FluentTheme::isDark(const QString& themeSetting) {
    if (themeSetting == "Light") return false;
    if (themeSetting == "Dark") return true;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light;
#else
    return true; // shortcut: Qt 6.4 (Ubuntu 24.04) cannot report the system theme, drop once 6.5 is the minimum
#endif
}

void FluentTheme::apply(QApplication& app, const QString& themeSetting) {
    const bool dark = isDark(themeSetting);

    QPalette pal;
    if (dark) {
        pal.setColor(QPalette::Window, QColor("#202020"));
        pal.setColor(QPalette::WindowText, QColor("#F3F3F3"));
        pal.setColor(QPalette::Base, QColor("#1E1E1E"));
        pal.setColor(QPalette::AlternateBase, QColor("#2B2B2B"));
        pal.setColor(QPalette::Text, QColor("#F3F3F3"));
        pal.setColor(QPalette::Button, QColor("#323232"));
        pal.setColor(QPalette::ButtonText, QColor("#F3F3F3"));
        pal.setColor(QPalette::Highlight, QColor("#0078D4"));
        pal.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    } else {
        pal.setColor(QPalette::Window, QColor("#F3F3F3"));
        pal.setColor(QPalette::WindowText, QColor("#1A1A1A"));
        pal.setColor(QPalette::Base, QColor("#FFFFFF"));
        pal.setColor(QPalette::AlternateBase, QColor("#EAEAEA"));
        pal.setColor(QPalette::Text, QColor("#1A1A1A"));
        pal.setColor(QPalette::Button, QColor("#FFFFFF"));
        pal.setColor(QPalette::ButtonText, QColor("#1A1A1A"));
        pal.setColor(QPalette::Highlight, QColor("#0078D4"));
        pal.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    }
    app.setPalette(pal);

    const QString bg = dark ? "#202020" : "#F3F3F3";
    const QString sidebarBg = dark ? "#202020" : "#F0F0F0";
    const QString listBg = dark ? "#202020" : "#FFFFFF";
    const QString cardBg = dark ? "#2B2B2B" : "#FFFFFF";
    const QString cardBorder = dark ? "#353535" : "#E0E0E0";
    const QString ctrlBg = dark ? "#333333" : "#FFFFFF";
    const QString ctrlHover = dark ? "#3C3C3C" : "#F7F7F7";
    const QString ctrlBorder = dark ? "#424242" : "#CCCCCC";
    const QString textPrimary = dark ? "#F3F3F3" : "#1A1A1A";
    const QString textSecondary = dark ? "#D6D6D6" : "#444444";
    const QString textMuted = dark ? "#A0A0A0" : "#666666";
    const QString selItemBg = dark ? "#2E2E2E" : "#EAEAEA";
    const QString dialogBg = dark ? "#242424" : "#F9F9F9";

    const QString qss = QString(R"(
        QMainWindow, QWidget#RootWidget, QWidget#MainContent, QScrollArea, QWidget#ScrollViewport {
            background-color: %1;
            color: %7;
            font-family: "Inter", "Segoe UI", "Noto Sans", sans-serif;
            font-size: 13px;
        }
        QDialog {
            background-color: %12;
            color: %7;
        }
        QWidget#TopHeaderBar, QWidget#Sidebar {
            background-color: %2;
        }
        QLabel#TopBrandTitle {
            font-size: 13px;
            font-weight: 500;
            color: %7;
        }
        QLabel#PageTitle {
            font-size: 22px;
            font-weight: 600;
            color: %7;
        }
        QLabel#SidebarTitle {
            font-size: 13px;
            font-weight: 500;
            color: %7;
        }
        QLabel#CardTitle {
            font-size: 14px;
            font-weight: 600;
            color: %7;
        }
        QLabel#RowLabel {
            font-size: 13px;
            color: %8;
        }
        QLabel#SliderValue, QLabel#StatusLabel {
            font-size: 12px;
            color: %9;
        }
        QFrame#FluentCard {
            background-color: %4;
            border: 1px solid %5;
            border-radius: 7px;
        }
        QListWidget#ProfileList {
            background-color: %3;
            border: 1px solid %5;
            border-radius: 6px;
            padding: 4px;
            outline: 0;
        }
        QListWidget#ProfileList::item {
            padding: 7px 10px;
            border-radius: 4px;
            color: %7;
        }
        QListWidget#ProfileList::item:hover {
            background-color: %11;
        }
        QListWidget#ProfileList::item:selected {
            background-color: %11;
            color: %7;
            border-left: 3px solid #0091FF;
            padding-left: 7px;
        }
        QPushButton#AccentButton {
            background-color: #008CFF;
            color: #0B0B0B;
            border: none;
            border-radius: 5px;
            font-size: 13px;
            font-weight: 600;
            padding: 5px 14px;
        }
        QPushButton#AccentButton:hover {
            background-color: #219BFF;
        }
        QPushButton#AccentButton:pressed {
            background-color: #0074D9;
        }
        QPushButton#AccentActiveButton {
            background-color: #C42B1C;
            color: #FFFFFF;
            border: none;
            border-radius: 5px;
            font-size: 13px;
            font-weight: 600;
            padding: 5px 14px;
        }
        QPushButton#AccentActiveButton:hover {
            background-color: #D83B2B;
        }
        QPushButton#IconToolButton, QPushButton#FluentButton, QPushButton#HotkeyBtn {
            background-color: %6;
            color: %7;
            border: 1px solid %10;
            border-radius: 5px;
            padding: 4px 10px;
        }
        QPushButton#IconToolButton:hover, QPushButton#FluentButton:hover, QPushButton#HotkeyBtn:hover {
            background-color: %13;
        }
        QPushButton#SidebarNavButton {
            background-color: transparent;
            color: %7;
            border: none;
            border-radius: 5px;
            text-align: left;
            padding: 7px 10px;
            font-size: 13px;
        }
        QPushButton#SidebarNavButton:hover {
            background-color: %11;
        }
        QPushButton#SidebarNavButton[active="true"] {
            background-color: %11;
            border-left: 3px solid #0091FF;
            padding-left: 7px;
        }
        QComboBox#FluentCombo, QSpinBox#FluentSpin, QDoubleSpinBox#FluentSpin, QSpinBox#CropSpin, QLineEdit {
            background-color: %6;
            color: %7;
            border: 1px solid %10;
            border-radius: 5px;
            padding: 3px 8px;
        }
        QComboBox#FluentCombo:hover, QSpinBox#FluentSpin:hover, QDoubleSpinBox#FluentSpin:hover, QSpinBox#CropSpin:hover, QLineEdit:hover {
            background-color: %13;
        }
        QComboBox#FluentCombo::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 24px;
            border: none;
        }
        QComboBox#FluentCombo::down-arrow {
            image: none;
            width: 0px;
            height: 0px;
        }
        QComboBox#FluentCombo QAbstractItemView {
            background-color: %4;
            color: %7;
            border: 1px solid %10;
            selection-background-color: #0078D4;
            selection-color: #FFFFFF;
            outline: 0;
        }
        QSpinBox#FluentSpin::up-button, QDoubleSpinBox#FluentSpin::up-button {
            subcontrol-origin: border;
            subcontrol-position: top right;
            width: 22px;
            border: none;
            background: transparent;
        }
        QSpinBox#FluentSpin::down-button, QDoubleSpinBox#FluentSpin::down-button {
            subcontrol-origin: border;
            subcontrol-position: bottom right;
            width: 22px;
            border: none;
            background: transparent;
        }
        QSpinBox#FluentSpin::up-arrow, QSpinBox#FluentSpin::down-arrow,
        QDoubleSpinBox#FluentSpin::up-arrow, QDoubleSpinBox#FluentSpin::down-arrow {
            image: none;
            width: 0px;
            height: 0px;
        }
        QSlider::groove:horizontal {
            height: 4px;
            background: %10;
            border-radius: 2px;
        }
        QSlider::sub-page:horizontal {
            background: #0091FF;
            border-radius: 2px;
        }
        QSlider::handle:horizontal {
            background: #0091FF;
            border: 3px solid %4;
            width: 12px;
            height: 12px;
            margin: -7px 0;
            border-radius: 9px;
        }
        QSlider::handle:horizontal:hover {
            background: #33A6FF;
        }
        QScrollBar:vertical {
            background: transparent;
            width: 6px;
            margin: 2px;
        }
        QScrollBar::handle:vertical {
            background: %10;
            border-radius: 3px;
            min-height: 24px;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
    )").arg(bg, sidebarBg, listBg, cardBg, cardBorder, ctrlBg, textPrimary, textSecondary, textMuted, ctrlBorder, selItemBg, dialogBg, ctrlHover);

    app.setStyleSheet(qss);
}

} // namespace ls
