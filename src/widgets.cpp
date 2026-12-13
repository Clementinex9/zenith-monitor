#include "widgets.h"
#include "formatters.h"

#include <QConicalGradient>
#include <QEasingCurve>
#include <QEnterEvent>
#include <QFontMetricsF>
#include <QGridLayout>
#include <QHelpEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QToolTip>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace zenith {

namespace {
}  // namespace

QLabel* makeLabel(
    const QString& text,
    int size,
    QFont::Weight weight,
    const QString& tone,
    bool tabular,
    bool display) {
    auto* label = new QLabel(text);
    label->setFont(theme::font(size, weight, tabular, display));
    if (!tone.isEmpty()) {
        label->setProperty("tone", tone);
    }
    return label;
}

void setTextIfChanged(QLabel* label, const QString& text) {
    if (label && label->text() != text) {
        label->setText(text);
    }
}

QPainterPath smoothPath(const QVector<QPointF>& points, double top, double bottom) {
    QPainterPath path(points[0]);
    for (int i = 0; i < points.size() - 1; ++i) {
        const QPointF p0 = (i > 0) ? points[i - 1] : points[i];
        const QPointF p1 = points[i];
        const QPointF p2 = points[i + 1];
        const QPointF p3 = (i + 2 < points.size()) ? points[i + 2] : p2;
        const QPointF c1(
            p1.x() + (p2.x() - p0.x()) / 6.0,
            std::min(bottom, std::max(top, p1.y() + (p2.y() - p0.y()) / 6.0)));
        const QPointF c2(
            p2.x() - (p3.x() - p1.x()) / 6.0,
            std::min(bottom, std::max(top, p2.y() - (p3.y() - p1.y()) / 6.0)));
        path.cubicTo(c1, c2, p2);
    }
    return path;
}

double niceCeiling(double value) {
    const double v = std::max(value, 32.0 * 1024.0);
    return std::pow(2.0, std::ceil(std::log2(v)));
}

double nicePowerCeiling(double value) {
    static constexpr double kSteps[] = {15.0, 25.0, 35.0, 50.0, 65.0, 90.0, 120.0, 160.0, 240.0};
    for (double s : kSteps) {
        if (value <= s) {
            return s;
        }
    }
    return std::ceil(value / 40.0) * 40.0;
}

// --- Hairline ---

Hairline::Hairline(QWidget* parent) : QWidget(parent) {
    setFixedHeight(1);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void Hairline::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), theme::palette().hairline);
}

// --- Card ---

Card::Card(QWidget* parent) : QFrame(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void Card::setClickable(bool clickable) {
    m_clickable = clickable;
    setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void Card::enterEvent(QEnterEvent* event) {
    if (m_clickable) {
        m_hovered = true;
        update();
    }
    QFrame::enterEvent(event);
}

void Card::leaveEvent(QEvent* event) {
    if (m_hovered || m_pressed) {
        m_hovered = false;
        m_pressed = false;
        update();
    }
    QFrame::leaveEvent(event);
}

void Card::mousePressEvent(QMouseEvent* event) {
    if (m_clickable && event->button() == Qt::LeftButton) {
        m_pressed = true;
        update();
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void Card::mouseReleaseEvent(QMouseEvent* event) {
    if (m_clickable && event->button() == Qt::LeftButton) {
        const bool wasPressed = m_pressed;
        m_pressed = false;
        update();
        if (wasPressed && rect().contains(event->position().toPoint())) {
            emit clicked();
        }
        event->accept();
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

void Card::paintEvent(QPaintEvent* event) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF body = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -3.5);

    // Layered ambient shadow
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::withAlpha(p.shadow, p.shadow.alpha() / 5));
    painter.drawRoundedRect(body.translated(0.0, 2.5), kRadius, kRadius);
    painter.setBrush(theme::withAlpha(p.shadow, p.shadow.alpha() / 3));
    painter.drawRoundedRect(body.translated(0.0, 1.2), kRadius, kRadius);

    // Translucent card surface
    const QColor surface = (m_clickable && m_hovered && !m_pressed) ? p.cardHover : p.card;
    painter.setBrush(surface);
    painter.setPen(QPen(p.cardBorder, 1.0));
    painter.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), kRadius, kRadius);

    // Top 1px specular rim for Apple depth
    painter.save();
    QPainterPath clipPath;
    clipPath.addRoundedRect(body.adjusted(1.0, 1.0, -1.0, -1.0), kRadius - 1.0, kRadius - 1.0);
    painter.setClipRect(QRectF(body.left(), body.top(), body.width(), kRadius * 0.9));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(p.cardHighlight, 1.0));
    painter.drawPath(clipPath);
    painter.restore();

    painter.end();
    QFrame::paintEvent(event);
}

// --- Dot ---

Dot::Dot(const QString& role, double diameter, QWidget* parent)
    : QWidget(parent), m_role(role), m_diameter(diameter) {
    const int side = static_cast<int>(std::ceil(diameter)) + 2;
    setFixedSize(side, side);
}

void Dot::setRole(const QString& role) {
    if (role != m_role) {
        m_role = role;
        update();
    }
}

void Dot::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::roleColor(m_role));
    const double r = m_diameter / 2.0;
    painter.drawEllipse(QPointF(width() / 2.0, height() / 2.0), r, r);
}

// --- GlyphBadge ---

GlyphBadge::GlyphBadge(icons::IconKind kind, const QString& role, int side, QWidget* parent)
    : QWidget(parent), m_kind(kind), m_role(role) {
    setFixedSize(side, side);
}

void GlyphBadge::setKind(icons::IconKind kind) {
    if (m_kind != kind) {
        m_kind = kind;
        update();
    }
}

void GlyphBadge::setRole(const QString& role) {
    if (m_role != role) {
        m_role = role;
        update();
    }
}

void GlyphBadge::setCustomColor(const QColor& color) {
    m_customColor = color;
    update();
}

void GlyphBadge::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QColor accent = m_customColor.has_value() ? *m_customColor : theme::roleColor(m_role);
    const QRectF r(rect());
    const double rad = std::max(5.0, width() * 0.28);

    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::withAlpha(accent, theme::palette().dark ? 44 : 30));
    painter.drawRoundedRect(r, rad, rad);

    const double pad = width() * 0.22;
    icons::drawIcon(painter, r.adjusted(pad, pad, -pad, -pad), m_kind, accent, 1.5);
}

// --- IconView ---

IconView::IconView(int side, QWidget* parent)
    : QWidget(parent), m_icon(QStringLiteral(":/assets/icon.svg")) {
    setFixedSize(side, side);
}

void IconView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    m_icon.paint(&painter, rect());
}

// --- ElidedLabel ---

ElidedLabel::ElidedLabel(int size, QFont::Weight weight, const QString& tone, Qt::Alignment align, QWidget* parent)
    : QWidget(parent), m_tone(tone), m_align(align | Qt::AlignVCenter) {
    setFont(theme::font(size, weight));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ElidedLabel::setText(const QString& text) {
    if (text != m_text) {
        m_text = text;
        setToolTip(text);
        updateGeometry();
        update();
    }
}

void ElidedLabel::setTone(const QString& tone) {
    if (tone != m_tone) {
        m_tone = tone;
        update();
    }
}

QSize ElidedLabel::sizeHint() const {
    const QFontMetrics fm = fontMetrics();
    return {fm.horizontalAdvance(m_text) + 2, fm.height()};
}

QSize ElidedLabel::minimumSizeHint() const {
    return {24, fontMetrics().height()};
}

void ElidedLabel::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setPen(theme::roleColor(m_tone));
    const QString elided = fontMetrics().elidedText(m_text, Qt::ElideRight, width());
    painter.drawText(rect(), m_align, elided);
}

// --- SegmentedControl ---

SegmentedControl::SegmentedControl(const QStringList& items, QWidget* parent)
    : QWidget(parent), m_items(items) {
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setFont(theme::font(12, QFont::DemiBold));
    setFixedHeight(30);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    m_anim = new QVariantAnimation(this);
    m_anim->setDuration(200);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_thumbPos = v.toDouble();
        update();
    });
}

void SegmentedControl::setItems(const QStringList& items) {
    if (items == m_items) {
        return;
    }
    m_items = items;
    m_index = std::min(m_index, std::max(0, static_cast<int>(items.size()) - 1));
    m_thumbPos = static_cast<double>(m_index);
    updateGeometry();
    update();
}

void SegmentedControl::setSilentIndex(int index, bool animate) {
    if (index < 0 || index >= m_items.size()) {
        return;
    }
    if (index == m_index && std::abs(m_thumbPos - index) < 0.01) {
        return;
    }
    m_index = index;
    m_anim->stop();
    if (animate && isVisible()) {
        m_anim->setStartValue(m_thumbPos);
        m_anim->setEndValue(static_cast<double>(index));
        m_anim->start();
    } else {
        m_thumbPos = static_cast<double>(index);
        update();
    }
}

void SegmentedControl::setCurrentIndex(int index, bool animate) {
    if (index < 0 || index >= m_items.size() || index == m_index) {
        return;
    }
    setSilentIndex(index, animate);
    emit currentIndexChanged(m_index);
}

QSize SegmentedControl::sizeHint() const {
    const QFontMetrics fm = fontMetrics();
    int maxW = 64;
    for (const QString& item : m_items) {
        maxW = std::max(maxW, fm.horizontalAdvance(item) + 26);
    }
    return {static_cast<int>(maxW * std::max<qsizetype>(1, m_items.size())) + 6, 30};
}

int SegmentedControl::indexAt(const QPointF& pos) const {
    if (m_items.isEmpty()) {
        return -1;
    }
    const double segW = static_cast<double>(width() - 4) / m_items.size();
    const int idx = static_cast<int>((pos.x() - 2.0) / segW);
    return std::clamp(idx, 0, static_cast<int>(m_items.size()) - 1);
}

void SegmentedControl::mousePressEvent(QMouseEvent* event) {
    if (isEnabled() && event->button() == Qt::LeftButton) {
        const int idx = indexAt(event->position());
        if (idx >= 0) {
            setCurrentIndex(idx, true);
        }
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SegmentedControl::mouseMoveEvent(QMouseEvent* event) {
    const int idx = indexAt(event->position());
    if (idx != m_hoverIndex) {
        m_hoverIndex = idx;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void SegmentedControl::leaveEvent(QEvent*) {
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        update();
    }
}

void SegmentedControl::paintEvent(QPaintEvent*) {
    if (m_items.isEmpty()) {
        return;
    }
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF track = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    painter.setPen(QPen(p.cardBorder, 0.8));
    painter.setBrush(p.segmentBg);
    painter.drawRoundedRect(track, track.height() / 2.0, track.height() / 2.0);

    const double pad = 2.5;
    const double segW = (width() - pad * 2.0) / m_items.size();
    const double segH = height() - pad * 2.0;

    // Sliding active pill
    const QRectF thumb(pad + m_thumbPos * segW, pad, segW, segH);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::withAlpha(p.shadow, p.dark ? 90 : 28));
    painter.drawRoundedRect(thumb.translated(0.0, 0.8), segH / 2.0, segH / 2.0);
    painter.setBrush(p.segmentActive);
    painter.drawRoundedRect(thumb, segH / 2.0, segH / 2.0);

    // Subtle divider lines between inactive segments
    painter.setPen(QPen(p.hairline, 1.0));
    for (int i = 1; i < m_items.size(); ++i) {
        if (std::abs(m_thumbPos - (i - 1)) < 0.5 || std::abs(m_thumbPos - i) < 0.5) {
            continue;
        }
        const double x = pad + i * segW;
        painter.drawLine(QPointF(x, 7.0), QPointF(x, height() - 7.0));
    }

    painter.setFont(font());
    const bool enabled = isEnabled();
    for (int i = 0; i < m_items.size(); ++i) {
        const QRectF cell(pad + i * segW, pad, segW, segH);
        const bool active = (i == m_index);
        const bool hovered = (i == m_hoverIndex);
        QColor textColor = active ? p.text : (hovered && enabled ? p.text : p.secondary);
        if (!enabled) {
            textColor = theme::withAlpha(textColor, 130);
        }
        painter.setPen(textColor);
        painter.drawText(cell, Qt::AlignCenter, m_items[i]);
    }
}

// --- AppleSwitch ---

AppleSwitch::AppleSwitch(QWidget* parent) : QAbstractButton(parent) {
    setFixedSize(44, 24);
    setCursor(Qt::PointingHandCursor);

    m_anim = new QVariantAnimation(this);
    m_anim->setDuration(180);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_pos = v.toDouble();
        update();
    });
}

void AppleSwitch::setCheckedSilent(bool checked, bool animate) {
    if (checked == m_checked && std::abs(m_pos - (checked ? 1.0 : 0.0)) < 0.01) {
        return;
    }
    m_checked = checked;
    const double target = checked ? 1.0 : 0.0;
    m_anim->stop();
    if (animate && isVisible()) {
        m_anim->setStartValue(m_pos);
        m_anim->setEndValue(target);
        m_anim->start();
    } else {
        m_pos = target;
        update();
    }
}

void AppleSwitch::mouseReleaseEvent(QMouseEvent* event) {
    if (isEnabled() && event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
        const bool next = !m_checked;
        setCheckedSilent(next, true);
        emit toggledByUser(next);
        event->accept();
        return;
    }
    QAbstractButton::mouseReleaseEvent(event);
}

void AppleSwitch::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const double radius = r.height() / 2.0;

    // Interpolate track color between track and battery green
    const QColor offTrack = p.track;
    const QColor onTrack = p.battery;
    QColor trackColor(
        qRound(offTrack.red() + (onTrack.red() - offTrack.red()) * m_pos),
        qRound(offTrack.green() + (onTrack.green() - offTrack.green()) * m_pos),
        qRound(offTrack.blue() + (onTrack.blue() - offTrack.blue()) * m_pos),
        qRound(offTrack.alpha() + (onTrack.alpha() - offTrack.alpha()) * m_pos));

    if (!isEnabled()) {
        trackColor = theme::withAlpha(trackColor, 120);
    }

    painter.setPen(QPen(p.cardBorder, 0.6));
    painter.setBrush(trackColor);
    painter.drawRoundedRect(r, radius, radius);

    // Knob
    const double pad = 2.5;
    const double knobD = r.height() - pad * 2.0;
    const double travel = r.width() - pad * 2.0 - knobD;
    const QRectF knob(r.left() + pad + m_pos * travel, r.top() + pad, knobD, knobD);

    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::withAlpha(p.shadow, p.dark ? 110 : 40));
    painter.drawEllipse(knob.translated(0.0, 0.9));
    painter.setBrush(QColor(255, 255, 255, isEnabled() ? 255 : 210));
    painter.drawEllipse(knob);
}

// --- AppearanceToggle ---

AppearanceToggle::AppearanceToggle(QWidget* parent) : QAbstractButton(parent) {
    setFixedSize(28, 28);
    setCursor(Qt::PointingHandCursor);
    syncTooltip();
}

void AppearanceToggle::syncTooltip() {
    switch (theme::appearanceMode()) {
        case theme::AppearanceMode::System:
            setToolTip(QStringLiteral("外观：跟随系统（点击切换为浅色）"));
            break;
        case theme::AppearanceMode::Light:
            setToolTip(QStringLiteral("外观：浅色模式（点击切换为深色）"));
            break;
        case theme::AppearanceMode::Dark:
            setToolTip(QStringLiteral("外观：深色模式（点击切换为跟随系统）"));
            break;
    }
}

void AppearanceToggle::enterEvent(QEnterEvent* event) {
    m_hovered = true;
    update();
    QAbstractButton::enterEvent(event);
}

void AppearanceToggle::leaveEvent(QEvent* event) {
    m_hovered = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void AppearanceToggle::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r(rect());

    painter.setPen(QPen(p.cardBorder, 0.8));
    painter.setBrush(m_hovered || isDown() ? p.segmentBg : p.inset);
    painter.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 14.0, 14.0);

    icons::IconKind kind = icons::IconKind::AutoTheme;
    if (theme::appearanceMode() == theme::AppearanceMode::Light) {
        kind = icons::IconKind::Sun;
    } else if (theme::appearanceMode() == theme::AppearanceMode::Dark) {
        kind = icons::IconKind::Moon;
    }
    icons::drawIcon(painter, r.adjusted(6.0, 6.0, -6.0, -6.0), kind, m_hovered ? p.text : p.secondary, 1.5);
}

// --- BatteryPillButton ---

BatteryPillButton::BatteryPillButton(QWidget* parent) : QAbstractButton(parent) {
    setFixedHeight(26);
    setFont(theme::font(11, QFont::DemiBold, true));
    setCursor(Qt::PointingHandCursor);
    setToolTip(QStringLiteral("查看电池与电源详情"));
    setVisible(false);
}

void BatteryPillButton::setBatteryState(bool present, std::optional<double> percent, bool charging, bool acOnline) {
    setVisible(present);
    if (!present) {
        return;
    }
    m_percent = percent;
    m_charging = charging;
    m_acOnline = acOnline;
    updateGeometry();
    update();
}

QSize BatteryPillButton::sizeHint() const {
    const QString label = fmt::formatPercent(m_percent);
    return {30 + fontMetrics().horizontalAdvance(label) + 14, 26};
}

void BatteryPillButton::enterEvent(QEnterEvent* event) {
    m_hovered = true;
    update();
    QAbstractButton::enterEvent(event);
}

void BatteryPillButton::leaveEvent(QEvent* event) {
    m_hovered = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void BatteryPillButton::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    painter.setPen(QPen(m_hovered ? p.glassBorder : p.cardBorder, 0.8));
    painter.setBrush(m_hovered || isDown() ? p.segmentBg : p.inset);
    painter.drawRoundedRect(r, r.height() / 2.0, r.height() / 2.0);

    const QColor fillColor = theme::batteryColor(m_percent, m_charging);
    icons::drawBatteryGlyph(
        painter,
        QRectF(9.0, (height() - 12.0) / 2.0, 22.0, 12.0),
        m_percent,
        m_charging,
        m_acOnline,
        p.secondary,
        fillColor);

    painter.setFont(font());
    painter.setPen(p.text);
    painter.drawText(
        r.adjusted(33.0, 0.0, -9.0, 0.0),
        Qt::AlignLeft | Qt::AlignVCenter,
        fmt::formatPercent(m_percent));
}

// --- RingGauge ---

RingGauge::RingGauge(const QString& role, int diameter, QWidget* parent)
    : QWidget(parent), m_role(role) {
    setFixedSize(diameter, diameter);
    setAccessibleName(QStringLiteral("环形利用率仪表"));

    m_animation = new QVariantAnimation(this);
    m_animation->setDuration(420);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_shown = v.toDouble();
        update();
    });
}

void RingGauge::setCustomAccent(const QColor& startColor, const QColor& endColor) {
    m_customStart = startColor;
    m_customEnd = endColor;
    update();
}

void RingGauge::clearCustomAccent() {
    m_customStart.reset();
    m_customEnd.reset();
    update();
}

void RingGauge::setUseLoadThresholds(bool useThresholds) {
    m_useLoadThresholds = useThresholds;
}

void RingGauge::setValue(std::optional<double> value, const QString& caption) {
    m_caption = caption;
    m_value = value.has_value() ? std::optional<double>(fmt::clamp(*value)) : std::nullopt;
    m_animation->stop();
    const double target = m_value.value_or(0.0);
    if (!isVisible() || std::abs(target - m_shown) < 0.3) {
        m_shown = target;
        update();
    } else {
        m_animation->setStartValue(m_shown);
        m_animation->setEndValue(target);
        m_animation->start();
    }
    setAccessibleDescription(
        m_value.has_value()
            ? QStringLiteral("%1 %2%").arg(caption).arg(qRound(*m_value))
            : QStringLiteral("不可用"));
}

void RingGauge::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double side = static_cast<double>(width());
    const double stroke = std::max(6.5, side * 0.088);
    const QRectF ring = QRectF(rect()).adjusted(
        stroke / 2.0 + 1.5, stroke / 2.0 + 1.5, -stroke / 2.0 - 1.5, -stroke / 2.0 - 1.5);

    painter.setPen(QPen(p.track, stroke, Qt::SolidLine, Qt::FlatCap));
    painter.drawArc(ring, 0, 360 * 16);

    if (m_value.has_value() && m_shown >= 0.5) {
        QColor startC = m_customStart.value_or(theme::roleColor(m_role));
        QColor endC = m_customEnd.value_or(theme::roleEndColor(m_role));
        if (m_useLoadThresholds && m_shown >= 85.0) {
            startC = theme::loadColor(startC, m_shown);
            endC = startC;
        }

        // Subtle luminous halo under the arc
        painter.setPen(QPen(theme::withAlpha(startC, p.dark ? 45 : 32), stroke + 3.0, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(ring, 90 * 16, -static_cast<int>(std::lround(360.0 * 16.0 * m_shown / 100.0)));

        QConicalGradient grad(ring.center(), 90.0);
        grad.setColorAt(0.0, startC);
        grad.setColorAt(std::max(0.05, 1.0 - m_shown / 100.0), endC);
        grad.setColorAt(1.0, startC);

        painter.setPen(QPen(QBrush(grad), stroke, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(ring, 90 * 16, -static_cast<int>(std::lround(360.0 * 16.0 * m_shown / 100.0)));
    }

    const QString number = m_value.has_value() ? QString::number(qRound(m_shown)) : QStringLiteral("--");
    const QString suffix = m_value.has_value() ? QStringLiteral("%") : QString();
    const QFont big = theme::font(static_cast<int>(std::lround(side * 0.25)), QFont::DemiBold, true, true);
    const QFont small = theme::font(static_cast<int>(std::lround(side * 0.13)), QFont::Medium);
    const QFontMetricsF bigMetrics(big);
    const QFontMetricsF smallMetrics(small);

    const double numWidth = bigMetrics.horizontalAdvance(number);
    const double total = numWidth + smallMetrics.horizontalAdvance(suffix);
    const double x = (side - total) / 2.0;
    const double baseline = side / 2.0 + bigMetrics.capHeight() / 2.0 - (side * 0.07);

    painter.setFont(big);
    painter.setPen(p.text);
    painter.drawText(QPointF(x, baseline), number);

    painter.setFont(small);
    painter.setPen(p.secondary);
    painter.drawText(QPointF(x + numWidth - 0.5, baseline), suffix);

    if (!m_caption.isEmpty()) {
        const QFont captionFont = theme::font(std::max(9, static_cast<int>(std::lround(side * 0.112))), QFont::Medium);
        painter.setFont(captionFont);
        const QRectF captionRect(0.0, baseline + side * 0.06, side, side * 0.18);
        painter.drawText(captionRect, Qt::AlignHCenter | Qt::AlignTop, m_caption);
    }
}

// --- TimeSeriesChart ---

TimeSeriesChart::TimeSeriesChart(int seriesCount, int maxPoints, QWidget* parent)
    : QWidget(parent), m_series(static_cast<size_t>(seriesCount)), m_maxPoints(std::max(2, maxPoints)) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_slide = new QVariantAnimation(this);
    m_slide->setDuration(520);
    m_slide->setEasingCurve(QEasingCurve::OutCubic);
    m_slide->setStartValue(1.0);
    m_slide->setEndValue(0.0);
    connect(m_slide, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_shift = v.toDouble();
        update();
    });
}

void TimeSeriesChart::push(const QVector<double>& values) {
    const size_t n = std::min(m_series.size(), static_cast<size_t>(values.size()));
    for (size_t i = 0; i < n; ++i) {
        auto& dq = m_series[i];
        dq.push_back(std::max(0.0, values[static_cast<int>(i)]));
        while (static_cast<int>(dq.size()) > m_maxPoints) {
            dq.pop_front();
        }
    }
    m_slide->stop();
    if (isVisible() && !m_series.empty() && m_series[0].size() > 2) {
        m_slide->start();
    } else {
        m_shift = 0.0;
    }
    update();
}

QVector<QPointF> TimeSeriesChart::pointsFor(const std::deque<double>& values, const QRectF& rect, double ceiling) const {
    QVector<QPointF> pts;
    pts.reserve(static_cast<int>(values.size()));
    const double step = rect.width() / static_cast<double>(m_maxPoints - 1);
    const int count = static_cast<int>(values.size());
    const double safeCeil = std::max(1e-6, ceiling);
    for (int i = 0; i < count; ++i) {
        const double x = rect.right() - (count - 1 - i - m_shift) * step;
        const double y = rect.bottom() - rect.height() * std::min(1.0, values[static_cast<size_t>(i)] / safeCeil);
        pts.append(QPointF(x, y));
    }
    return pts;
}

void TimeSeriesChart::drawSeries(
    QPainter& painter,
    const std::deque<double>& values,
    const QRectF& rect,
    double ceiling,
    const QColor& color,
    int fillAlpha) const {
    if (values.size() < 2) {
        return;
    }
    const QVector<QPointF> points = pointsFor(values, rect, ceiling);
    const QPainterPath line = smoothPath(points, rect.top(), rect.bottom());

    QPainterPath area(line);
    area.lineTo(points.last().x(), rect.bottom());
    area.lineTo(points.first().x(), rect.bottom());
    area.closeSubpath();

    QLinearGradient gradient(0.0, rect.top(), 0.0, rect.bottom());
    gradient.setColorAt(0.0, theme::withAlpha(color, fillAlpha));
    gradient.setColorAt(0.75, theme::withAlpha(color, fillAlpha / 4));
    gradient.setColorAt(1.0, theme::withAlpha(color, 0));
    painter.fillPath(area, gradient);

    painter.setPen(QPen(color, 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(line);

    const QPointF newest = points.last();
    if (newest.x() <= rect.right() + 0.5) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(theme::withAlpha(color, 58));
        painter.drawEllipse(newest, 4.8, 4.8);
        painter.setBrush(color);
        painter.drawEllipse(newest, 2.3, 2.3);
    }
}

int TimeSeriesChart::nearestIndexAtX(double x, const QRectF& rect, int count) const {
    if (count < 2) {
        return -1;
    }
    const double step = rect.width() / static_cast<double>(m_maxPoints - 1);
    const double distFromRight = (rect.right() - x) / step;
    const int idx = static_cast<int>(std::lround((count - 1 - m_shift) - distFromRight));
    if (idx < 0 || idx >= count) {
        return -1;
    }
    return idx;
}

QString TimeSeriesChart::hoverLabelForIndex(int) const {
    return QString();
}

QColor TimeSeriesChart::hoverColor() const {
    return theme::palette().cpu;
}

double TimeSeriesChart::hoverCeiling() const {
    return 100.0;
}

void TimeSeriesChart::drawHoverCallout(
    QPainter& painter,
    const QRectF& rect,
    const QPointF& anchor,
    const QColor& dotColor,
    const QString& label) const {
    if (label.isEmpty()) {
        return;
    }
    const auto& p = theme::palette();
    painter.save();
    painter.setClipping(false);

    // 1px dashed vertical guide
    QPen guidePen(p.tertiary, 1.0, Qt::DashLine);
    painter.setPen(guidePen);
    painter.drawLine(QPointF(anchor.x(), rect.top()), QPointF(anchor.x(), rect.bottom()));

    // Hover point ring
    painter.setPen(QPen(p.card, 1.8));
    painter.setBrush(dotColor);
    painter.drawEllipse(anchor, 4.0, 4.0);

    // Frosted Apple pill callout
    const QFont pillFont = theme::font(10, QFont::DemiBold, true);
    painter.setFont(pillFont);
    const QFontMetricsF fm(pillFont);
    const double pillW = fm.horizontalAdvance(label) + 16.0;
    const double pillH = 22.0;

    double px = anchor.x() - pillW / 2.0;
    px = std::max(rect.left() + 2.0, std::min(rect.right() - pillW - 2.0, px));
    double py = anchor.y() - pillH - 8.0;
    if (py < 2.0) {
        py = std::min(rect.bottom() - pillH - 2.0, anchor.y() + 8.0);
    }

    const QRectF pill(px, py, pillW, pillH);
    painter.setPen(QPen(p.glassBorder, 0.8));
    painter.setBrush(p.tooltip);
    painter.drawRoundedRect(pill, 7.0, 7.0);
    painter.setPen(p.text);
    painter.drawText(pill, Qt::AlignCenter, label);
    painter.restore();
}

void TimeSeriesChart::mouseMoveEvent(QMouseEvent* event) {
    m_hoverPos = event->position();
    if (!m_series.empty() && m_series[0].size() >= 2) {
        const QRectF pr = plotRect();
        if (pr.contains(m_hoverPos)) {
            m_hoverIndex = nearestIndexAtX(m_hoverPos.x(), pr, static_cast<int>(m_series[0].size()));
        } else {
            m_hoverIndex = -1;
        }
    } else {
        m_hoverIndex = -1;
    }
    update();
    QWidget::mouseMoveEvent(event);
}

void TimeSeriesChart::leaveEvent(QEvent*) {
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        update();
    }
}

// --- Sparkline ---

Sparkline::Sparkline(const QString& role, QWidget* parent)
    : TimeSeriesChart(1, kChartSeconds, parent), m_role(role) {
    setMinimumHeight(40);
    setAccessibleName(QStringLiteral("最近一分钟趋势"));
}

void Sparkline::addValue(std::optional<double> value) {
    push({value.has_value() ? std::max(0.0, *value) : 0.0});
}

void Sparkline::setCustomColor(const QColor& color) {
    m_customColor = color;
    update();
}

void Sparkline::setCeiling(double ceiling) {
    m_ceiling = std::max(1.0, ceiling);
    update();
}

void Sparkline::setUnitSuffix(const QString& suffix) {
    m_unitSuffix = suffix;
}

QRectF Sparkline::plotRect() const {
    return QRectF(rect()).adjusted(1.0, 7.0, -6.0, -1.0);
}

QColor Sparkline::hoverColor() const {
    return m_customColor.has_value() ? *m_customColor : theme::roleColor(m_role);
}

QString Sparkline::hoverLabelForIndex(int index) const {
    if (m_series.empty() || index < 0 || index >= static_cast<int>(m_series[0].size())) {
        return QString();
    }
    const double val = m_series[0][static_cast<size_t>(index)];
    const int ago = static_cast<int>(m_series[0].size()) - 1 - index;
    const QString timeStr = (ago == 0) ? QStringLiteral("刚刚") : QStringLiteral("%1秒前").arg(ago);
    return QStringLiteral("%1%2 · %3").arg(val, 0, 'f', 1).arg(m_unitSuffix, timeStr);
}

void Sparkline::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = plotRect();
    painter.setPen(QPen(p.grid, 1.0));
    painter.drawLine(r.bottomLeft(), r.bottomRight());

    const auto& values = m_series[0];
    if (values.size() < 2) {
        return;
    }

    painter.save();
    painter.setClipRect(r.adjusted(-1.0, -6.0, 6.0, 1.0));
    const QColor color = hoverColor();
    drawSeries(painter, values, r, m_ceiling, color, p.dark ? 66 : 52);
    painter.restore();

    if (m_hoverIndex >= 0 && m_hoverIndex < static_cast<int>(values.size())) {
        const auto pts = pointsFor(values, r, m_ceiling);
        drawHoverCallout(painter, r, pts[m_hoverIndex], color, hoverLabelForIndex(m_hoverIndex));
    }
}

// --- NetworkChart ---

NetworkChart::NetworkChart(QWidget* parent) : TimeSeriesChart(2, kChartSeconds, parent) {
    setMinimumHeight(74);
    setAccessibleName(QStringLiteral("网络收发趋势"));
}

void NetworkChart::pushRates(double rx, double tx) {
    const double shown = currentCeiling();
    push({rx, tx});
    double peakVal = 0.0;
    for (const auto& s : m_series) {
        for (double v : s) {
            peakVal = std::max(peakVal, v);
        }
    }
    m_ceilingFrom = shown;
    m_ceilingTo = niceCeiling(peakVal * 1.08);
}

double NetworkChart::currentCeiling() const {
    return m_ceilingTo + (m_ceilingFrom - m_ceilingTo) * m_shift;
}

double NetworkChart::peak() const {
    if (m_series.empty() || m_series[0].empty()) {
        return 0.0;
    }
    return *std::max_element(m_series[0].begin(), m_series[0].end());
}

QRectF NetworkChart::plotRect() const {
    const QFont labelFont = theme::font(10, QFont::Medium, true);
    const double labelH = QFontMetricsF(labelFont).height();
    return QRectF(rect()).adjusted(1.0, labelH + 3.0, -6.0, -1.0);
}

QColor NetworkChart::hoverColor() const {
    return theme::palette().rx;
}

QString NetworkChart::hoverLabelForIndex(int index) const {
    if (m_series.size() < 2 || index < 0 || index >= static_cast<int>(m_series[0].size())) {
        return QString();
    }
    const double rx = m_series[0][static_cast<size_t>(index)];
    const double tx = m_series[1][static_cast<size_t>(index)];
    return QStringLiteral("↓ %1  ↑ %2").arg(fmt::formatRateCompact(rx), fmt::formatRateCompact(tx));
}

void NetworkChart::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QFont labelFont = theme::font(10, QFont::Medium, true);
    const QRectF r = plotRect();
    const double ceiling = currentCeiling();

    painter.setFont(labelFont);
    for (double fraction : {1.0, 0.5, 0.0}) {
        const double y = r.bottom() - r.height() * fraction;
        painter.setPen(QPen(p.grid, 1.0));
        painter.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        if (fraction > 0.0) {
            painter.setPen(p.tertiary);
            painter.drawText(QPointF(r.left() + 2.0, y - 4.0), fmt::formatRateAxis(ceiling * fraction));
        }
    }

    if (m_series[0].size() < 2) {
        return;
    }

    painter.save();
    painter.setClipRect(r.adjusted(-1.0, -6.0, 6.0, 1.0));
    const int txAlpha = p.dark ? 34 : 22;
    const int rxAlpha = p.dark ? 62 : 44;
    drawSeries(painter, m_series[1], r, ceiling, p.tx, txAlpha);
    drawSeries(painter, m_series[0], r, ceiling, p.rx, rxAlpha);
    painter.restore();

    if (m_hoverIndex >= 0 && m_hoverIndex < static_cast<int>(m_series[0].size())) {
        const auto pts = pointsFor(m_series[0], r, ceiling);
        drawHoverCallout(painter, r, pts[m_hoverIndex], p.rx, hoverLabelForIndex(m_hoverIndex));
    }
}

// --- PowerChart ---

PowerChart::PowerChart(QWidget* parent) : TimeSeriesChart(1, kPowerHistoryPoints, parent) {
    setMinimumHeight(132);
    setAccessibleName(QStringLiteral("近5分钟电池功率趋势"));
}

void PowerChart::pushWatts(double watts, bool charging) {
    m_charging = charging;
    const double shown = currentCeiling();
    push({std::abs(watts)});
    double peak = 0.0;
    for (double v : m_series[0]) {
        peak = std::max(peak, v);
    }
    m_ceilingFrom = shown;
    m_ceilingTo = nicePowerCeiling(peak * 1.15);
}

double PowerChart::currentCeiling() const {
    return m_ceilingTo + (m_ceilingFrom - m_ceilingTo) * m_shift;
}

double PowerChart::peakWatts() const {
    if (m_series[0].empty()) return 0.0;
    return *std::max_element(m_series[0].begin(), m_series[0].end());
}

double PowerChart::minWatts() const {
    if (m_series[0].empty()) return 0.0;
    return *std::min_element(m_series[0].begin(), m_series[0].end());
}

double PowerChart::avgWatts() const {
    if (m_series[0].empty()) return 0.0;
    const double sum = std::accumulate(m_series[0].begin(), m_series[0].end(), 0.0);
    return sum / static_cast<double>(m_series[0].size());
}

QRectF PowerChart::plotRect() const {
    const QFont labelFont = theme::font(10, QFont::Medium, true);
    const double labelH = QFontMetricsF(labelFont).height();
    return QRectF(rect()).adjusted(1.0, labelH + 4.0, -6.0, -1.0);
}

QColor PowerChart::hoverColor() const {
    const auto& p = theme::palette();
    return m_charging ? p.battery : p.swap;
}

QString PowerChart::hoverLabelForIndex(int index) const {
    if (m_series[0].empty() || index < 0 || index >= static_cast<int>(m_series[0].size())) {
        return QString();
    }
    const double w = m_series[0][static_cast<size_t>(index)];
    const int ago = static_cast<int>(m_series[0].size()) - 1 - index;
    const QString t = (ago == 0) ? QStringLiteral("刚刚") : QStringLiteral("%1秒前").arg(ago);
    return QStringLiteral("%1 W · %2").arg(w, 0, 'f', 1).arg(t);
}

void PowerChart::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QFont labelFont = theme::font(10, QFont::Medium, true);
    const QRectF r = plotRect();
    const double ceiling = currentCeiling();

    painter.setFont(labelFont);
    for (double fraction : {1.0, 0.5, 0.0}) {
        const double y = r.bottom() - r.height() * fraction;
        painter.setPen(QPen(p.grid, 1.0));
        painter.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        if (fraction > 0.0) {
            painter.setPen(p.tertiary);
            painter.drawText(QPointF(r.left() + 2.0, y - 4.0), QStringLiteral("%1 W").arg(ceiling * fraction, 0, 'f', 0));
        }
    }

    if (m_series[0].size() < 2) {
        return;
    }

    const QColor c = hoverColor();
    painter.save();
    painter.setClipRect(r.adjusted(-1.0, -6.0, 6.0, 1.0));
    drawSeries(painter, m_series[0], r, ceiling, c, p.dark ? 68 : 48);
    painter.restore();

    if (m_hoverIndex >= 0 && m_hoverIndex < static_cast<int>(m_series[0].size())) {
        const auto pts = pointsFor(m_series[0], r, ceiling);
        drawHoverCallout(painter, r, pts[m_hoverIndex], c, hoverLabelForIndex(m_hoverIndex));
    }
}

// --- CapsuleBar ---

CapsuleBar::CapsuleBar(const QString& role, int height, QWidget* parent)
    : QWidget(parent), m_role(role) {
    setFixedHeight(height);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void CapsuleBar::setValue(std::optional<double> value) {
    const double next = value.has_value() ? fmt::clamp(*value) : 0.0;
    if (next != m_value) {
        m_value = next;
        update();
    }
}

void CapsuleBar::setCustomColor(const QColor& color) {
    m_customColor = color;
    update();
}

void CapsuleBar::setUseLoadThresholds(bool useThresholds) {
    m_useThresholds = useThresholds;
}

void CapsuleBar::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r(rect());
    const double radius = r.height() / 2.0;

    painter.setPen(Qt::NoPen);
    painter.setBrush(p.track);
    painter.drawRoundedRect(r, radius, radius);

    if (m_value >= 0.3) {
        const double w = std::max(r.height(), r.width() * m_value / 100.0);
        const QColor base = m_customColor.has_value() ? *m_customColor : theme::roleColor(m_role);
        const QColor fill = m_useThresholds ? theme::loadColor(base, m_value) : base;
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(r.left(), r.top(), std::min(r.width(), w), r.height()), radius, radius);
    }
}

// --- BatteryLevelBar ---

BatteryLevelBar::BatteryLevelBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(28);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_anim = new QVariantAnimation(this);
    m_anim->setDuration(420);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_shown = v.toDouble();
        update();
    });
}

void BatteryLevelBar::setState(std::optional<double> percent, bool charging, bool acOnline) {
    m_percent = percent.has_value() ? std::optional<double>(fmt::clamp(*percent)) : std::nullopt;
    m_charging = charging;
    m_acOnline = acOnline;
    const double target = m_percent.value_or(0.0);
    m_anim->stop();
    if (!isVisible() || std::abs(target - m_shown) < 0.3) {
        m_shown = target;
        update();
    } else {
        m_anim->setStartValue(m_shown);
        m_anim->setEndValue(target);
        m_anim->start();
    }
}

void BatteryLevelBar::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const double radius = 10.0;

    // Track
    painter.setPen(QPen(p.cardBorder, 0.8));
    painter.setBrush(p.track);
    painter.drawRoundedRect(r, radius, radius);

    // Subtle 25/50/75% quartile dividers like macOS Settings Battery
    painter.setPen(QPen(theme::withAlpha(p.card, p.dark ? 32 : 95), 1.0));
    for (double frac : {0.25, 0.50, 0.75}) {
        const double x = r.left() + r.width() * frac;
        painter.drawLine(QPointF(x, r.top() + 3.0), QPointF(x, r.bottom() - 3.0));
    }

    if (m_percent.has_value() && m_shown >= 0.4) {
        const QRectF inner = r.adjusted(2.0, 2.0, -2.0, -2.0);
        const double fillW = std::max(inner.height(), inner.width() * (m_shown / 100.0));
        const QRectF fillRect(inner.left(), inner.top(), std::min(inner.width(), fillW), inner.height());

        const QColor base = theme::batteryColor(m_percent, m_charging);
        const QColor end = m_charging ? p.batteryEnd : base.lighter(112);

        QLinearGradient grad(fillRect.left(), 0.0, fillRect.right(), 0.0);
        grad.setColorAt(0.0, base);
        grad.setColorAt(1.0, end);

        painter.setPen(Qt::NoPen);
        painter.setBrush(grad);
        painter.drawRoundedRect(fillRect, radius - 2.0, radius - 2.0);

        if (m_charging && fillW > 24.0) {
            const QRectF boltRect(fillRect.right() - 20.0, fillRect.center().y() - 7.0, 14.0, 14.0);
            icons::drawIcon(painter, boltRect, icons::IconKind::Bolt, QColor(255, 255, 255, 235), 1.5);
        }
    }
}

// --- CoreBars ---

CoreBars::CoreBars(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumHeight(kMinRowHeight);
    setAccessibleName(QStringLiteral("CPU 各核心负载"));

    m_animation = new QVariantAnimation(this);
    m_animation->setDuration(420);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
    m_animation->setStartValue(0.0);
    m_animation->setEndValue(1.0);
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_progress = v.toDouble();
        update();
    });
}

void CoreBars::setValues(const QVector<double>& values) {
    QVector<double> target;
    target.reserve(values.size());
    for (double v : values) {
        target.append(fmt::clamp(v));
    }
    const QVector<double> cur = currentValues();
    m_from = (cur.size() == target.size()) ? cur : target;
    m_to = target;
    m_animation->stop();
    if (isVisible() && m_from != m_to) {
        m_progress = 0.0;
        m_animation->start();
    } else {
        m_progress = 1.0;
    }
    const double peak = target.isEmpty() ? 0.0 : *std::max_element(target.begin(), target.end());
    setAccessibleDescription(QStringLiteral("%1 个逻辑核心，最高 %2%").arg(target.size()).arg(qRound(peak)));
    updateMinimumHeight();
    update();
}

QVector<double> CoreBars::currentValues() const {
    if (m_from.size() != m_to.size()) {
        return m_to;
    }
    QVector<double> out;
    out.reserve(m_to.size());
    for (int i = 0; i < m_to.size(); ++i) {
        out.append(m_from[i] + (m_to[i] - m_from[i]) * m_progress);
    }
    return out;
}

int CoreBars::columnsFor(double w) const {
    const int count = std::max(1, static_cast<int>(m_to.size()));
    const int fit = std::max(1, static_cast<int>((w + kGap) / (kMinBarWidth + kGap)));
    if (count <= fit) {
        return count;
    }
    const int rows = static_cast<int>(std::ceil(static_cast<double>(count) / fit));
    return static_cast<int>(std::ceil(static_cast<double>(count) / rows));
}

int CoreBars::rowsFor(double w) const {
    const int count = std::max(1, static_cast<int>(m_to.size()));
    return static_cast<int>(std::ceil(static_cast<double>(count) / columnsFor(w)));
}

void CoreBars::updateMinimumHeight() {
    const int rows = rowsFor(width());
    const int h = static_cast<int>(rows * kMinRowHeight + (rows - 1) * kRowGap);
    if (h != minimumHeight()) {
        setMinimumHeight(h);
        updateGeometry();
    }
}

void CoreBars::resizeEvent(QResizeEvent* event) {
    updateMinimumHeight();
    QWidget::resizeEvent(event);
}

QVector<QRectF> CoreBars::tracks() const {
    const int count = static_cast<int>(m_to.size());
    if (count <= 0) {
        return {};
    }
    const int cols = columnsFor(width());
    const int rows = static_cast<int>(std::ceil(static_cast<double>(count) / cols));
    const double rowH = (height() - (rows - 1) * kRowGap) / rows;
    const double barW = std::min(kMaxBarWidth, (width() - (cols - 1) * kGap) / cols);
    const double left = (width() - (cols * barW + (cols - 1) * kGap)) / 2.0;

    QVector<QRectF> res;
    res.reserve(count);
    for (int i = 0; i < count; ++i) {
        const int row = i / cols;
        const int col = i % cols;
        res.append(QRectF(
            left + col * (barW + kGap),
            row * (rowH + kRowGap),
            barW,
            std::max(12.0, rowH - kLabelHeight)));
    }
    return res;
}

void CoreBars::paintEvent(QPaintEvent*) {
    const QVector<QRectF> tks = tracks();
    if (tks.isEmpty()) {
        return;
    }
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setFont(theme::font(10, QFont::Medium, true));

    const double barW = tks[0].width();
    const int labelEvery = (barW >= 13.0) ? 1 : (barW >= 9.0 ? 2 : 4);
    const QVector<double> vals = currentValues();

    for (int i = 0; i < tks.size(); ++i) {
        const QRectF& track = tks[i];
        const double val = vals[i];
        const double radius = track.width() / 2.0;

        painter.setPen(Qt::NoPen);
        painter.setBrush(p.track);
        painter.drawRoundedRect(track, radius, radius);

        if (val >= 0.5) {
            const double h = std::max(track.width(), track.height() * val / 100.0);
            painter.setBrush(theme::loadColor(p.cpu, val));
            painter.drawRoundedRect(
                QRectF(track.left(), track.bottom() - h, track.width(), h),
                radius,
                radius);
        }

        if (i % labelEvery == 0) {
            painter.setPen(p.tertiary);
            painter.drawText(
                QRectF(track.left() - 8.0, track.bottom() + 3.0, track.width() + 16.0, kLabelHeight - 3.0),
                Qt::AlignHCenter | Qt::AlignTop,
                QString::number(i));
        }
    }
}

bool CoreBars::event(QEvent* ev) {
    if (ev->type() == QEvent::ToolTip) {
        auto* helpEvent = static_cast<QHelpEvent*>(ev);
        const QPointF pos(helpEvent->pos());
        const QVector<QRectF> tks = tracks();
        for (int i = 0; i < tks.size(); ++i) {
            const QRectF zone = tks[i].adjusted(-kGap / 2.0, 0.0, kGap / 2.0, kLabelHeight);
            if (zone.contains(pos)) {
                QToolTip::showText(
                    helpEvent->globalPos(),
                    QStringLiteral("核心 %1 · %2%").arg(i).arg(qRound(m_to[i])),
                    this);
                return true;
            }
        }
        QToolTip::hideText();
        ev->ignore();
        return true;
    }
    return QWidget::event(ev);
}

// --- StatList ---

StatList::StatList(const QStringList& keys, QWidget* parent) : QWidget(parent) {
    auto* layout = new QGridLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setHorizontalSpacing(14);
    layout->setVerticalSpacing(7);

    for (int row = 0; row < keys.size(); ++row) {
        const QString& key = keys[row];
        auto* keyLabel = makeLabel(key, 12, QFont::Normal, QStringLiteral("secondary"));
        auto* valLabel = makeLabel(QStringLiteral("--"), 12, QFont::Medium, QString(), true);
        valLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        layout->addWidget(keyLabel, row, 0);
        layout->addWidget(valLabel, row, 1);
        m_values[key] = valLabel;
    }
    layout->setColumnStretch(1, 1);
}

void StatList::set(const QString& key, const QString& text) {
    if (auto it = m_values.find(key); it != m_values.end()) {
        setTextIfChanged(it->second, text);
    }
}

QString StatList::value(const QString& key) const {
    if (auto it = m_values.find(key); it != m_values.end()) {
        return it->second->text();
    }
    return QString();
}

// --- StatusChip ---

StatusChip::StatusChip(QWidget* parent) : QWidget(parent) {
    setFont(theme::font(11, QFont::Medium));
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void StatusChip::setState(const QString& text, const QString& role) {
    if (text != m_text || role != m_role) {
        m_text = text;
        m_role = role;
        setAccessibleName(text);
        updateGeometry();
        update();
    }
}

QSize StatusChip::sizeHint() const {
    return {fontMetrics().horizontalAdvance(m_text) + 28, 22};
}

void StatusChip::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    painter.setPen(Qt::NoPen);
    painter.setBrush(p.inset);
    painter.drawRoundedRect(r, r.height() / 2.0, r.height() / 2.0);

    painter.setBrush(theme::roleColor(m_role));
    painter.drawEllipse(QPointF(11.5, r.center().y()), 3.2, 3.2);

    painter.setPen(p.secondary);
    painter.setFont(font());
    painter.drawText(r.adjusted(20.0, 0.0, -8.0, 0.0), Qt::AlignLeft | Qt::AlignVCenter, m_text);
}

// --- MiniRing ---

MiniRing::MiniRing(const QString& role, int diameter, QWidget* parent)
    : QWidget(parent), m_role(role) {
    setFixedSize(diameter, diameter);
}

void MiniRing::setValue(std::optional<double> value) {
    const std::optional<double> next = value.has_value() ? std::optional<double>(fmt::clamp(*value)) : std::nullopt;
    if (next != m_value) {
        m_value = next;
        update();
    }
}

void MiniRing::setCustomColor(const QColor& color) {
    m_customColor = color;
    update();
}

void MiniRing::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double stroke = 2.6;
    const QRectF ring = QRectF(rect()).adjusted(
        stroke / 2.0 + 0.5, stroke / 2.0 + 0.5, -stroke / 2.0 - 0.5, -stroke / 2.0 - 0.5);

    painter.setPen(QPen(p.track, stroke));
    painter.drawArc(ring, 0, 360 * 16);

    if (m_value.has_value() && *m_value >= 1.0) {
        const QColor base = m_customColor.has_value() ? *m_customColor : theme::roleColor(m_role);
        const QColor c = m_customColor.has_value() ? base : theme::loadColor(base, *m_value);
        painter.setPen(QPen(c, stroke, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(ring, 90 * 16, -static_cast<int>(std::lround(360.0 * 16.0 * (*m_value) / 100.0)));
    }
}

}  // namespace zenith
