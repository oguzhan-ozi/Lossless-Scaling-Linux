#pragma once

#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

namespace ls {

namespace Icons {
QIcon plusIcon(const QColor& color);
QIcon editIcon(const QColor& color);
QIcon trashIcon(const QColor& color);
QIcon manualIcon(const QColor& color);
QIcon settingsIcon(const QColor& color);
QIcon cropIcon(const QColor& color);
QIcon appIcon();
} // namespace Icons

class FluentToggleSwitch : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal thumbPos READ thumbPos WRITE setThumbPos)
public:
    explicit FluentToggleSwitch(QWidget* parent = nullptr);

    bool isChecked() const { return m_checked; }
    void setChecked(bool checked, bool animate = false);
    void setStateTexts(const QString& onText, const QString& offText);
    void setLightTheme(bool light);

    QSize sizeHint() const override;

    qreal thumbPos() const { return m_thumbPos; }
    void setThumbPos(qreal p);

signals:
    void toggled(bool checked);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    bool m_checked = false;
    bool m_hovered = false;
    bool m_light = false;
    qreal m_thumbPos = 0.0;
    QString m_onText = "On";
    QString m_offText = "Off";
};

class FluentSlider : public QWidget {
    Q_OBJECT
public:
    explicit FluentSlider(int minVal, int maxVal, int initialVal, const QString& suffix = "%", QWidget* parent = nullptr);

    int value() const { return m_slider->value(); }
    void setValue(int v);
    QSlider* slider() const { return m_slider; }

signals:
    void valueChanged(int v);

private:
    QSlider* m_slider = nullptr;
    QLabel* m_valueLabel = nullptr;
    QString m_suffix;
};

class FluentCard : public QFrame {
    Q_OBJECT
public:
    explicit FluentCard(const QString& title, QWidget* parent = nullptr);

    void setTitle(const QString& title);
    void addRow(QWidget* row);
    void addWidget(QWidget* widget);
    QVBoxLayout* bodyLayout() const { return m_bodyLayout; }

private:
    QLabel* m_titleLabel = nullptr;
    QVBoxLayout* m_bodyLayout = nullptr;
};

class FluentRow : public QWidget {
    Q_OBJECT
public:
    explicit FluentRow(const QString& labelText, QWidget* control, QWidget* parent = nullptr);

    void setLabel(const QString& text);
    QWidget* control() const { return m_control; }

private:
    QLabel* m_label = nullptr;
    QWidget* m_control = nullptr;
};

class CropInputWidget : public QWidget {
    Q_OBJECT
public:
    explicit CropInputWidget(QWidget* parent = nullptr);

    void setValues(int top, int left, int right, int bottom);
    int topValue() const { return m_top->value(); }
    int leftValue() const { return m_left->value(); }
    int rightValue() const { return m_right->value(); }
    int bottomValue() const { return m_bottom->value(); }
    void refreshIcon(bool lightTheme);

signals:
    void valuesChanged();

private:
    QSpinBox* makeBox();

    QSpinBox* m_top = nullptr;
    QSpinBox* m_left = nullptr;
    QSpinBox* m_right = nullptr;
    QSpinBox* m_bottom = nullptr;
    QLabel* m_centerIcon = nullptr;
};

class HotkeyRecorderButton : public QPushButton {
    Q_OBJECT
public:
    explicit HotkeyRecorderButton(const QString& initialHotkey, QWidget* parent = nullptr);

    QString hotkey() const { return m_hotkey; }
    void setHotkey(const QString& hotkey);

signals:
    void hotkeyChanged(const QString& hotkey);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    QString m_hotkey;
    bool m_recording = false;
};

class FluentComboBox : public QComboBox {
    Q_OBJECT
public:
    explicit FluentComboBox(QWidget* parent = nullptr);
    void setLightTheme(bool light) { m_light = light; update(); }
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    bool m_light = false;
};

class FluentSpinBox : public QSpinBox {
    Q_OBJECT
public:
    explicit FluentSpinBox(QWidget* parent = nullptr);
    void setLightTheme(bool light) { m_light = light; update(); }
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    bool m_light = false;
};

class FluentDoubleSpinBox : public QDoubleSpinBox {
    Q_OBJECT
public:
    explicit FluentDoubleSpinBox(QWidget* parent = nullptr);
    void setLightTheme(bool light) { m_light = light; update(); }
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    bool m_light = false;
};

// Utility to style combo boxes & spin boxes consistently on Linux Qt6
QComboBox* makeFluentCombo(const QStringList& items = {}, QWidget* parent = nullptr);
QSpinBox* makeFluentSpin(int minVal, int maxVal, int val, QWidget* parent = nullptr);
QDoubleSpinBox* makeFluentDoubleSpin(double minVal, double maxVal, double step, double val, QWidget* parent = nullptr);

} // namespace ls
