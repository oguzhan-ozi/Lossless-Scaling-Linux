#include "ui/fluent_widgets.hpp"

#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>

namespace ls {

namespace Icons {

static QPixmap makePixmap(int size, const std::function<void(QPainter&, qreal)>& drawFn) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    drawFn(p, static_cast<qreal>(size));
    return pm;
}

QIcon plusIcon(const QColor& color) {
    return QIcon(makePixmap(32, [&](QPainter& p, qreal s) {
        p.setPen(QPen(color, 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(s * 0.5, s * 0.25), QPointF(s * 0.5, s * 0.75));
        p.drawLine(QPointF(s * 0.25, s * 0.5), QPointF(s * 0.75, s * 0.5));
    }));
}

QIcon editIcon(const QColor& color) {
    return QIcon(makePixmap(32, [&](QPainter& p, qreal s) {
        p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath path;
        path.moveTo(s * 0.25, s * 0.75);
        path.lineTo(s * 0.29, s * 0.59);
        path.lineTo(s * 0.68, s * 0.20);
        path.lineTo(s * 0.80, s * 0.32);
        path.lineTo(s * 0.41, s * 0.71);
        path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(s * 0.60, s * 0.28), QPointF(s * 0.72, s * 0.40));
    }));
}

QIcon trashIcon(const QColor& color) {
    return QIcon(makePixmap(32, [&](QPainter& p, qreal s) {
        p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // Lid
        p.drawLine(QPointF(s * 0.24, s * 0.30), QPointF(s * 0.76, s * 0.30));
        p.drawLine(QPointF(s * 0.41, s * 0.22), QPointF(s * 0.59, s * 0.22));
        // Body
        QPainterPath body;
        body.moveTo(s * 0.30, s * 0.32);
        body.lineTo(s * 0.33, s * 0.78);
        body.lineTo(s * 0.67, s * 0.78);
        body.lineTo(s * 0.70, s * 0.32);
        p.drawPath(body);
        p.drawLine(QPointF(s * 0.43, s * 0.42), QPointF(s * 0.44, s * 0.68));
        p.drawLine(QPointF(s * 0.57, s * 0.42), QPointF(s * 0.56, s * 0.68));
    }));
}

QIcon manualIcon(const QColor& color) {
    return QIcon(makePixmap(32, [&](QPainter& p, qreal s) {
        p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(s * 0.24, s * 0.20, s * 0.52, s * 0.60), 2.5, 2.5);
        p.drawLine(QPointF(s * 0.50, s * 0.20), QPointF(s * 0.50, s * 0.80));
        p.drawLine(QPointF(s * 0.31, s * 0.36), QPointF(s * 0.43, s * 0.36));
        p.drawLine(QPointF(s * 0.31, s * 0.48), QPointF(s * 0.43, s * 0.48));
        p.drawLine(QPointF(s * 0.57, s * 0.36), QPointF(s * 0.69, s * 0.36));
        p.drawLine(QPointF(s * 0.57, s * 0.48), QPointF(s * 0.69, s * 0.48));
    }));
}

QIcon settingsIcon(const QColor& color) {
    return QIcon(makePixmap(32, [&](QPainter& p, qreal s) {
        p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawEllipse(QPointF(s * 0.5, s * 0.5), s * 0.14, s * 0.14);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * 3.14159265 / 4.0;
            const QPointF p1(s * 0.5 + std::cos(a) * s * 0.24, s * 0.5 + std::sin(a) * s * 0.24);
            const QPointF p2(s * 0.5 + std::cos(a) * s * 0.34, s * 0.5 + std::sin(a) * s * 0.34);
            p.drawLine(p1, p2);
        }
        p.drawEllipse(QPointF(s * 0.5, s * 0.5), s * 0.25, s * 0.25);
    }));
}

QIcon cropIcon(const QColor& color) {
    return QIcon(makePixmap(32, [&](QPainter& p, qreal s) {
        p.setPen(QPen(color, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // Top-left L upside-down crop marks matching Fluent crop glyph
        p.drawLine(QPointF(s * 0.28, s * 0.16), QPointF(s * 0.28, s * 0.70));
        p.drawLine(QPointF(s * 0.28, s * 0.70), QPointF(s * 0.84, s * 0.70));
        p.drawLine(QPointF(s * 0.16, s * 0.28), QPointF(s * 0.70, s * 0.28));
        p.drawLine(QPointF(s * 0.70, s * 0.28), QPointF(s * 0.70, s * 0.84));
    }));
}

QIcon appIcon() {
    QIcon embedded(":/resources/icon32.png");
    if (!embedded.isNull()) return embedded;
    return QIcon(makePixmap(32, [&](QPainter& p, qreal s) {
        p.setBrush(QColor("#FFB900"));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRectF(s * 0.15, s * 0.15, s * 0.7, s * 0.7));
    }));
}

} // namespace Icons

FluentToggleSwitch::FluentToggleSwitch(QWidget* parent) : QWidget(parent) {
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void FluentToggleSwitch::setChecked(bool checked, bool animate) {
    if (m_checked == checked) {
        m_thumbPos = checked ? 1.0 : 0.0;
        update();
        return;
    }
    m_checked = checked;
    if (animate) {
        auto* anim = new QPropertyAnimation(this, "thumbPos", this);
        anim->setDuration(130);
        anim->setStartValue(m_thumbPos);
        anim->setEndValue(checked ? 1.0 : 0.0);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        m_thumbPos = checked ? 1.0 : 0.0;
        update();
    }
}

void FluentToggleSwitch::setStateTexts(const QString& onText, const QString& offText) {
    m_onText = onText;
    m_offText = offText;
    updateGeometry();
    update();
}

void FluentToggleSwitch::setLightTheme(bool light) {
    m_light = light;
    update();
}

QSize FluentToggleSwitch::sizeHint() const {
    return QSize(102, 24);
}

void FluentToggleSwitch::setThumbPos(qreal p) {
    m_thumbPos = p;
    update();
}

void FluentToggleSwitch::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal trackW = 40.0;
    const qreal trackH = 20.0;
    const qreal y = (height() - trackH) * 0.5;
    const QRectF track(0.0, y, trackW, trackH);

    if (m_checked) {
        const QColor fill = m_hovered ? QColor("#29A4FF") : QColor("#0091FF");
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(track, trackH * 0.5, trackH * 0.5);
    } else {
        const QColor bg = m_light ? (m_hovered ? QColor("#EAEAEA") : QColor("#F5F5F5"))
                                  : (m_hovered ? QColor("#363636") : QColor("#2B2B2B"));
        const QColor border = m_light ? QColor("#6B6B6B") : QColor("#8E8E8E");
        p.setPen(QPen(border, 1.2));
        p.setBrush(bg);
        p.drawRoundedRect(track.adjusted(0.6, 0.6, -0.6, -0.6), trackH * 0.5, trackH * 0.5);
    }

    const qreal thumbSize = m_hovered ? 13.0 : 12.0;
    const qreal minX = 4.0;
    const qreal maxX = trackW - 4.0 - thumbSize;
    const qreal thumbX = minX + (maxX - minX) * m_thumbPos;
    const qreal thumbY = y + (trackH - thumbSize) * 0.5;

    p.setPen(Qt::NoPen);
    if (m_checked) {
        p.setBrush(m_light ? QColor("#FFFFFF") : QColor("#141414"));
    } else {
        p.setBrush(m_light ? QColor("#555555") : QColor("#CCCCCC"));
    }
    p.drawEllipse(QRectF(thumbX, thumbY, thumbSize, thumbSize));

    const QColor textCol = m_light ? QColor("#1F1F1F") : QColor("#E5E5E5");
    p.setPen(textCol);
    QFont f = font();
    f.setPointSize(10);
    p.setFont(f);
    const QString label = m_checked ? m_onText : m_offText;
    p.drawText(QRectF(trackW + 8.0, 0.0, width() - trackW - 8.0, height()),
               Qt::AlignLeft | Qt::AlignVCenter, label);
}

void FluentToggleSwitch::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        setChecked(!m_checked, true);
        emit toggled(m_checked);
    }
    QWidget::mousePressEvent(event);
}

void FluentToggleSwitch::enterEvent(QEnterEvent* event) {
    m_hovered = true;
    update();
    QWidget::enterEvent(event);
}

void FluentToggleSwitch::leaveEvent(QEvent* event) {
    m_hovered = false;
    update();
    QWidget::leaveEvent(event);
}

FluentSlider::FluentSlider(int minVal, int maxVal, int initialVal, const QString& suffix, QWidget* parent)
    : QWidget(parent), m_suffix(suffix) {
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setRange(minVal, maxVal);
    m_slider->setValue(initialVal);
    m_slider->setCursor(Qt::PointingHandCursor);

    m_valueLabel = new QLabel(QString::number(initialVal) + m_suffix, this);
    m_valueLabel->setObjectName("SliderValue");
    m_valueLabel->setFixedWidth(38);
    m_valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    lay->addWidget(m_slider, 1);
    lay->addWidget(m_valueLabel);

    connect(m_slider, &QSlider::valueChanged, this, [this](int v) {
        m_valueLabel->setText(QString::number(v) + m_suffix);
        emit valueChanged(v);
    });
}

void FluentSlider::setValue(int v) {
    m_slider->setValue(v);
    m_valueLabel->setText(QString::number(v) + m_suffix);
}

FluentCard::FluentCard(const QString& title, QWidget* parent) : QFrame(parent) {
    setObjectName("FluentCard");
    setFrameShape(QFrame::StyledPanel);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 13, 16, 14);
    outer->setSpacing(10);

    m_titleLabel = new QLabel(title, this);
    m_titleLabel->setObjectName("CardTitle");
    outer->addWidget(m_titleLabel);

    m_bodyLayout = new QVBoxLayout();
    m_bodyLayout->setContentsMargins(0, 2, 0, 0);
    m_bodyLayout->setSpacing(9);
    outer->addLayout(m_bodyLayout);
}

void FluentCard::setTitle(const QString& title) {
    m_titleLabel->setText(title);
}

void FluentCard::addRow(QWidget* row) {
    m_bodyLayout->addWidget(row);
}

void FluentCard::addWidget(QWidget* widget) {
    m_bodyLayout->addWidget(widget);
}

FluentRow::FluentRow(const QString& labelText, QWidget* control, QWidget* parent)
    : QWidget(parent), m_control(control) {
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(12);

    m_label = new QLabel(labelText, this);
    m_label->setObjectName("RowLabel");
    m_label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    lay->addWidget(m_label, 1);
    if (control) {
        control->setParent(this);
        lay->addWidget(control, 0, Qt::AlignRight | Qt::AlignVCenter);
    }
}

void FluentRow::setLabel(const QString& text) {
    m_label->setText(text);
}

CropInputWidget::CropInputWidget(QWidget* parent) : QWidget(parent) {
    auto* grid = new QGridLayout(this);
    grid->setContentsMargins(0, 6, 0, 4);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);

    m_top = makeBox();
    m_left = makeBox();
    m_right = makeBox();
    m_bottom = makeBox();

    m_centerIcon = new QLabel(this);
    m_centerIcon->setFixedSize(32, 32);
    m_centerIcon->setAlignment(Qt::AlignCenter);
    refreshIcon(false);

    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(4, 1);

    grid->addWidget(m_top, 0, 2, Qt::AlignCenter);
    grid->addWidget(m_left, 1, 1, Qt::AlignCenter);
    grid->addWidget(m_centerIcon, 1, 2, Qt::AlignCenter);
    grid->addWidget(m_right, 1, 3, Qt::AlignCenter);
    grid->addWidget(m_bottom, 2, 2, Qt::AlignCenter);
}

QSpinBox* CropInputWidget::makeBox() {
    auto* sb = new QSpinBox(this);
    sb->setObjectName("CropSpin");
    sb->setButtonSymbols(QAbstractSpinBox::NoButtons);
    sb->setRange(0, 4096);
    sb->setAlignment(Qt::AlignCenter);
    sb->setFixedSize(46, 30);
    connect(sb, qOverload<int>(&QSpinBox::valueChanged), this, [this](int) { emit valuesChanged(); });
    return sb;
}

void CropInputWidget::setValues(int top, int left, int right, int bottom) {
    const bool b1 = m_top->blockSignals(true);
    const bool b2 = m_left->blockSignals(true);
    const bool b3 = m_right->blockSignals(true);
    const bool b4 = m_bottom->blockSignals(true);
    m_top->setValue(top);
    m_left->setValue(left);
    m_right->setValue(right);
    m_bottom->setValue(bottom);
    m_top->blockSignals(b1);
    m_left->blockSignals(b2);
    m_right->blockSignals(b3);
    m_bottom->blockSignals(b4);
}

void CropInputWidget::refreshIcon(bool lightTheme) {
    m_centerIcon->setPixmap(Icons::cropIcon(lightTheme ? QColor("#303030") : QColor("#CCCCCC")).pixmap(28, 28));
}

HotkeyRecorderButton::HotkeyRecorderButton(const QString& initialHotkey, QWidget* parent)
    : QPushButton(initialHotkey, parent), m_hotkey(initialHotkey) {
    setObjectName("HotkeyBtn");
    setFixedSize(172, 30);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QPushButton::clicked, this, [this]() {
        m_recording = true;
        setText("Press shortcut...");
    });
}

void HotkeyRecorderButton::setHotkey(const QString& hotkey) {
    m_hotkey = hotkey;
    m_recording = false;
    setText(hotkey);
}

void HotkeyRecorderButton::keyPressEvent(QKeyEvent* event) {
    if (!m_recording) {
        QPushButton::keyPressEvent(event);
        return;
    }
    const int k = event->key();
    if (k == Qt::Key_Control || k == Qt::Key_Alt || k == Qt::Key_Shift || k == Qt::Key_Meta || k == Qt::Key_Super_L || k == Qt::Key_Super_R) {
        return;
    }
    if (k == Qt::Key_Escape) {
        m_recording = false;
        setText(m_hotkey);
        return;
    }

    QStringList parts;
    const auto mods = event->modifiers();
    if (mods & Qt::ControlModifier) parts << "Ctrl";
    if (mods & Qt::AltModifier) parts << "Alt";
    if (mods & Qt::ShiftModifier) parts << "Shift";
    if (mods & Qt::MetaModifier) parts << "Super";

    QString keyText = QKeySequence(k).toString(QKeySequence::PortableText);
    if (keyText.isEmpty()) return;
    parts << keyText;

    m_hotkey = parts.join("+");
    m_recording = false;
    setText(m_hotkey);
    emit hotkeyChanged(m_hotkey);
}

void HotkeyRecorderButton::focusOutEvent(QFocusEvent* event) {
    if (m_recording) {
        m_recording = false;
        setText(m_hotkey);
    }
    QPushButton::focusOutEvent(event);
}

FluentComboBox::FluentComboBox(QWidget* parent) : QComboBox(parent) {
    setObjectName("FluentCombo");
    setFixedSize(176, 30);
}

void FluentComboBox::paintEvent(QPaintEvent* event) {
    QComboBox::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor col = m_light ? QColor("#555555") : QColor("#C8C8C8");
    p.setPen(QPen(col, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal cx = width() - 14.0;
    const qreal cy = height() * 0.5 + 1.0;
    QPainterPath path;
    path.moveTo(cx - 4.0, cy - 2.5);
    path.lineTo(cx, cy + 2.0);
    path.lineTo(cx + 4.0, cy - 2.5);
    p.drawPath(path);
}

FluentSpinBox::FluentSpinBox(QWidget* parent) : QSpinBox(parent) {
    setObjectName("FluentSpin");
    setFixedSize(176, 30);
}

void FluentSpinBox::paintEvent(QPaintEvent* event) {
    QSpinBox::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor col = m_light ? QColor("#555555") : QColor("#C8C8C8");
    p.setPen(QPen(col, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal cx = width() - 13.0;
    const qreal cyUp = height() * 0.34;
    const qreal cyDn = height() * 0.66;
    QPainterPath up, dn;
    up.moveTo(cx - 3.2, cyUp + 1.6);
    up.lineTo(cx, cyUp - 1.8);
    up.lineTo(cx + 3.2, cyUp + 1.6);
    dn.moveTo(cx - 3.2, cyDn - 1.6);
    dn.lineTo(cx, cyDn + 1.8);
    dn.lineTo(cx + 3.2, cyDn - 1.6);
    p.drawPath(up);
    p.drawPath(dn);
}

FluentDoubleSpinBox::FluentDoubleSpinBox(QWidget* parent) : QDoubleSpinBox(parent) {
    setObjectName("FluentSpin");
    setFixedSize(176, 30);
}

void FluentDoubleSpinBox::paintEvent(QPaintEvent* event) {
    QDoubleSpinBox::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor col = m_light ? QColor("#555555") : QColor("#C8C8C8");
    p.setPen(QPen(col, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal cx = width() - 13.0;
    const qreal cyUp = height() * 0.34;
    const qreal cyDn = height() * 0.66;
    QPainterPath up, dn;
    up.moveTo(cx - 3.2, cyUp + 1.6);
    up.lineTo(cx, cyUp - 1.8);
    up.lineTo(cx + 3.2, cyUp + 1.6);
    dn.moveTo(cx - 3.2, cyDn - 1.6);
    dn.lineTo(cx, cyDn + 1.8);
    dn.lineTo(cx + 3.2, cyDn - 1.6);
    p.drawPath(up);
    p.drawPath(dn);
}

QComboBox* makeFluentCombo(const QStringList& items, QWidget* parent) {
    auto* cb = new FluentComboBox(parent);
    cb->addItems(items);
    return cb;
}

QSpinBox* makeFluentSpin(int minVal, int maxVal, int val, QWidget* parent) {
    auto* sb = new FluentSpinBox(parent);
    sb->setRange(minVal, maxVal);
    sb->setValue(val);
    return sb;
}

QDoubleSpinBox* makeFluentDoubleSpin(double minVal, double maxVal, double step, double val, QWidget* parent) {
    auto* sb = new FluentDoubleSpinBox(parent);
    sb->setRange(minVal, maxVal);
    sb->setSingleStep(step);
    sb->setDecimals(2);
    sb->setValue(val);
    return sb;
}

} // namespace ls
