#include "dashboard.h"
#include "formatters.h"
#include "theme.h"

#include <QApplication>
#include <QDateTime>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QRadialGradient>
#include <QScreen>
#include <QShortcut>
#include <QTimeZone>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>
#include <cmath>

namespace zenith {

namespace {

QHBoxLayout* makeCardHeader(icons::IconKind iconKind, const QString& role, const QString& title, QWidget* badgeOutParent = nullptr, GlyphBadge** outBadge = nullptr) {
    Q_UNUSED(badgeOutParent);
    auto* layout = new QHBoxLayout();
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    auto* badge = new GlyphBadge(iconKind, role, 22);
    if (outBadge) {
        *outBadge = badge;
    }
    auto* titleLabel = makeLabel(title, 13, QFont::DemiBold);
    layout->addWidget(badge, 0, Qt::AlignVCenter);
    layout->addWidget(titleLabel, 0, Qt::AlignVCenter);
    return layout;
}

QScrollArea* wrapInScroll(QWidget* content) {
    auto* scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);
    return scroll;
}

icons::IconKind peripheralIconKind(const QString& kind) {
    if (kind == QStringLiteral("mouse")) return icons::IconKind::Mouse;
    if (kind == QStringLiteral("keyboard")) return icons::IconKind::Keyboard;
    if (kind == QStringLiteral("headset")) return icons::IconKind::Headset;
    return icons::IconKind::Device;
}

}  // namespace

// --- WindowSurface ---

WindowSurface::WindowSurface(double radius, QWidget* parent)
    : QWidget(parent), m_radius(radius) {}

void WindowSurface::setRadius(double radius) {
    if (radius != m_radius) {
        m_radius = radius;
        m_cacheKey.clear();
        update();
    }
}

void WindowSurface::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    const QString key = QStringLiteral("%1x%2@%3:%4:%5")
                            .arg(width())
                            .arg(height())
                            .arg(devicePixelRatioF(), 0, 'f', 2)
                            .arg(m_radius, 0, 'f', 1)
                            .arg(p.name);
    if (key != m_cacheKey || m_cache.isNull()) {
        m_cache = renderCache();
        m_cacheKey = key;
    }
    QPainter(this).drawPixmap(0, 0, m_cache);
}

QPixmap WindowSurface::renderCache() const {
    const auto& p = theme::palette();
    const double ratio = devicePixelRatioF();
    QPixmap pixmap(qRound(width() * ratio), qRound(height() * ratio));
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF rect = QRectF(0.0, 0.0, width(), height()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(rect, m_radius, m_radius);

    QLinearGradient base(0.0, 0.0, 0.0, rect.height());
    base.setColorAt(0.0, p.windowTop);
    base.setColorAt(1.0, p.windowBottom);
    painter.fillPath(path, base);

    // Subtle Apple ambient radial washes
    painter.save();
    painter.setClipPath(path);
    const double span = std::max(width(), height());
    struct Tint {
        double x, y;
        QColor color;
        double rad;
        int alpha;
    };
    const Tint tints[] = {
        {0.12, -0.04, p.cpu, 0.55, p.dark ? 15 : 16},
        {0.88, 0.03, p.battery, 0.45, p.dark ? 10 : 12},
        {0.55, 0.98, p.gpu, 0.42, p.dark ? 8 : 8},
    };
    painter.setPen(Qt::NoPen);
    for (const auto& t : tints) {
        const QPointF center(width() * t.x, height() * t.y);
        QRadialGradient glow(center, span * t.rad);
        glow.setColorAt(0.0, theme::withAlpha(t.color, t.alpha));
        glow.setColorAt(1.0, theme::withAlpha(t.color, 0));
        painter.setBrush(glow);
        painter.drawEllipse(center, span * t.rad, span * t.rad);
    }
    painter.restore();

    painter.setBrush(Qt::NoBrush);
    if (p.dark) {
        painter.setPen(QPen(p.glassHighlight, 1.0));
        const QRectF inner = rect.adjusted(1.0, 1.0, -1.0, -1.0);
        painter.drawRoundedRect(inner, std::max(0.0, m_radius - 1.0), std::max(0.0, m_radius - 1.0));
    }
    painter.setPen(QPen(p.windowBorder, 1.0));
    painter.drawPath(path);
    painter.end();
    return pixmap;
}

// --- TrafficLights ---

TrafficLightButton::TrafficLightButton(Kind kind, const QString& tooltip, TrafficLights* group)
    : QAbstractButton(group), m_kind(kind), m_group(group) {
    setToolTip(tooltip);
    setAccessibleName(tooltip);
    setFixedSize(14, 14);
    setFocusPolicy(Qt::TabFocus);
}

void TrafficLightButton::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QColor fill, edge, glyph;
    switch (m_kind) {
        case Kind::Close:
            fill = QColor(QStringLiteral("#FF5F57"));
            edge = QColor(QStringLiteral("#E0443E"));
            glyph = QColor(QStringLiteral("#4D0000"));
            break;
        case Kind::Minimize:
            fill = QColor(QStringLiteral("#FEBC2E"));
            edge = QColor(QStringLiteral("#D89E24"));
            glyph = QColor(QStringLiteral("#995700"));
            break;
        case Kind::Zoom:
            fill = QColor(QStringLiteral("#28C840"));
            edge = QColor(QStringLiteral("#1AAB29"));
            glyph = QColor(QStringLiteral("#006500"));
            break;
    }

    const bool hovered = m_group->isHovered() || hasFocus();
    if (!hovered && window() && !window()->isActiveWindow()) {
        fill = theme::palette().dark ? QColor(QStringLiteral("#4A4A4D")) : QColor(QStringLiteral("#DCDCDF"));
        edge = fill.darker(112);
    }
    if (isDown()) {
        fill = fill.darker(114);
    }

    const QPointF c(width() / 2.0, height() / 2.0);
    painter.setPen(QPen(edge, 0.8));
    painter.setBrush(fill);
    painter.drawEllipse(c, 6.0, 6.0);

    if (!hovered) {
        return;
    }
    const double cx = c.x();
    const double cy = c.y();
    if (m_kind == Kind::Zoom) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(glyph);
        QPainterPath t1;
        t1.moveTo(cx - 2.9, cy + 2.9);
        t1.lineTo(cx - 2.9, cy - 0.7);
        t1.lineTo(cx + 0.7, cy + 2.9);
        t1.closeSubpath();
        painter.drawPath(t1);

        QPainterPath t2;
        t2.moveTo(cx + 2.9, cy - 2.9);
        t2.lineTo(cx + 2.9, cy + 0.7);
        t2.lineTo(cx - 0.7, cy - 2.9);
        t2.closeSubpath();
        painter.drawPath(t2);
        return;
    }

    painter.setPen(QPen(glyph, 1.25, Qt::SolidLine, Qt::RoundCap));
    if (m_kind == Kind::Close) {
        painter.drawLine(QPointF(cx - 2.4, cy - 2.4), QPointF(cx + 2.4, cy + 2.4));
        painter.drawLine(QPointF(cx + 2.4, cy - 2.4), QPointF(cx - 2.4, cy + 2.4));
    } else {
        painter.drawLine(QPointF(cx - 3.0, cy), QPointF(cx + 3.0, cy));
    }
}

TrafficLights::TrafficLights(QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    auto addBtn = [&](TrafficLightButton::Kind kind, const QString& tip, auto sig) {
        auto* btn = new TrafficLightButton(kind, tip, this);
        connect(btn, &QAbstractButton::clicked, this, sig);
        layout->addWidget(btn);
        m_buttons.append(btn);
    };
    addBtn(TrafficLightButton::Kind::Close, QStringLiteral("关闭（后台继续监控）"), &TrafficLights::closeClicked);
    addBtn(TrafficLightButton::Kind::Minimize, QStringLiteral("最小化"), &TrafficLights::minimizeClicked);
    addBtn(TrafficLightButton::Kind::Zoom, QStringLiteral("缩放"), &TrafficLights::zoomClicked);
}

void TrafficLights::refresh() {
    for (auto* btn : m_buttons) {
        btn->update();
    }
}

void TrafficLights::enterEvent(QEnterEvent* event) {
    m_hovered = true;
    refresh();
    QWidget::enterEvent(event);
}

void TrafficLights::leaveEvent(QEvent* event) {
    m_hovered = false;
    refresh();
    QWidget::leaveEvent(event);
}

// --- UnifiedToolbar ---

UnifiedToolbar::UnifiedToolbar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(kHeight);

    lights = new TrafficLights();
    connect(lights, &TrafficLights::closeClicked, this, &UnifiedToolbar::closeRequested);
    connect(lights, &TrafficLights::minimizeClicked, this, &UnifiedToolbar::minimizeRequested);
    connect(lights, &TrafficLights::zoomClicked, this, &UnifiedToolbar::maximizeRequested);

    title = makeLabel(QStringLiteral("Zenith Monitor"), 14, QFont::DemiBold);
    subtitle = new ElidedLabel(11, QFont::Normal, QStringLiteral("secondary"), Qt::AlignLeft);
    subtitle->setText(QStringLiteral("正在连接本机…"));

    auto* titles = new QVBoxLayout();
    titles->setContentsMargins(0, 0, 0, 0);
    titles->setSpacing(1);
    titles->addStretch(1);
    titles->addWidget(title);
    titles->addWidget(subtitle);
    titles->addStretch(1);

    nav = new SegmentedControl({QStringLiteral("概览"), QStringLiteral("电池与电源"), QStringLiteral("活跃进程")});
    connect(nav, &SegmentedControl::currentIndexChanged, this, &UnifiedToolbar::pageSelected);

    batteryPill = new BatteryPillButton();
    connect(batteryPill, &QAbstractButton::clicked, this, [this]() {
        nav->setCurrentIndex(1, true);
    });

    appearanceToggle = new AppearanceToggle();
    connect(appearanceToggle, &QAbstractButton::clicked, this, &UnifiedToolbar::appearanceClicked);

    status = new StatusChip();
    status->setState(QStringLiteral("实时"), QStringLiteral("good"));

    clock = makeLabel(QStringLiteral("--:--:--"), 12, QFont::Medium, QStringLiteral("secondary"), true);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 0, 18, 0);
    layout->setSpacing(0);
    layout->addWidget(lights);
    layout->addSpacing(18);
    layout->addWidget(new IconView(26));
    layout->addSpacing(10);
    layout->addLayout(titles, 1);
    layout->addSpacing(12);
    layout->addWidget(nav);
    layout->addStretch(1);
    layout->addWidget(batteryPill);
    layout->addSpacing(8);
    layout->addWidget(appearanceToggle);
    layout->addSpacing(8);
    layout->addWidget(status);
    layout->addSpacing(12);
    layout->addWidget(clock);
}

void UnifiedToolbar::setSnapshot(const MetricSnapshot& s) {
    subtitle->setText(QStringLiteral("%1 · 已运行 %2").arg(s.hostname, fmt::formatDuration(s.uptime)));
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(
        static_cast<qint64>(s.sampled_at * 1000.0), QTimeZone::LocalTime);
    setTextIfChanged(clock, dt.toString(QStringLiteral("HH:mm:ss")));

    const bool charging = (s.battery.status == QStringLiteral("Charging"));
    batteryPill->setBatteryState(s.battery.present, s.battery.percent, charging, s.battery.ac_online);
}

void UnifiedToolbar::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(0, height() - 1, width(), 1, theme::palette().hairline);
}

void UnifiedToolbar::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && window() && window()->windowHandle()) {
        window()->windowHandle()->startSystemMove();
    }
    QWidget::mousePressEvent(event);
}

void UnifiedToolbar::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit maximizeRequested();
    }
    QWidget::mouseDoubleClickEvent(event);
}

// --- MetricCard ---

MetricCard::MetricCard(
    const QString& title,
    const QString& role,
    icons::IconKind iconKind,
    const QStringList& statKeys,
    QWidget* parent)
    : Card(parent) {
    setMinimumHeight(210);
    auto* header = makeCardHeader(iconKind, role, title);
    subtitle = new ElidedLabel(11, QFont::Normal, QStringLiteral("tertiary"));
    header->addSpacing(10);
    header->addWidget(subtitle, 1);

    ring = new RingGauge(role, 90);
    stats = new StatList(statKeys);
    stats->setMaximumWidth(280);
    chart = new Sparkline(role);

    auto* body = new QHBoxLayout();
    body->setSpacing(18);
    body->addWidget(ring, 0, Qt::AlignVCenter);
    body->addWidget(stats, 1, Qt::AlignVCenter);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    layout->addLayout(header);
    layout->addLayout(body);
    layout->addWidget(chart, 1);
}

void MetricCard::setMetric(
    std::optional<double> value,
    const QString& caption,
    const QList<QPair<QString, QString>>& statPairs,
    const QString& sub) {
    ring->setValue(value, caption);
    for (const auto& pair : statPairs) {
        stats->set(pair.first, pair.second);
    }
    subtitle->setText(sub);
    chart->addValue(value);
}

// --- BatterySummaryCard ---

BatterySummaryCard::BatterySummaryCard(QWidget* parent) : Card(parent) {
    setMinimumHeight(216);
    setClickable(true);
    setToolTip(QStringLiteral("点击查看完整电池与电源详情"));

    auto* header = makeCardHeader(icons::IconKind::Battery, QStringLiteral("battery"), QStringLiteral("电池与电源"), this, &m_badge);
    m_chip = new StatusChip();
    m_chip->setState(QStringLiteral("采样中"), QStringLiteral("tertiary"));
    header->addStretch(1);
    header->addWidget(m_chip);

    m_ring = new RingGauge(QStringLiteral("battery"), 90);
    m_ring->setUseLoadThresholds(false);

    m_powerHero = makeLabel(QStringLiteral("--"), 20, QFont::DemiBold, QString(), true, true);
    m_etaLabel = new ElidedLabel(11, QFont::Medium, QStringLiteral("secondary"), Qt::AlignLeft);
    m_etaLabel->setText(QStringLiteral("正在读取电源信息…"));

    m_stats = new StatList({QStringLiteral("健康度"), QStringLiteral("循环次数"), QStringLiteral("电压")});

    auto* rightCol = new QVBoxLayout();
    rightCol->setContentsMargins(0, 0, 0, 0);
    rightCol->setSpacing(2);
    rightCol->addWidget(m_powerHero);
    rightCol->addWidget(m_etaLabel);
    rightCol->addSpacing(6);
    rightCol->addWidget(m_stats);

    auto* body = new QHBoxLayout();
    body->setSpacing(18);
    body->addWidget(m_ring, 0, Qt::AlignVCenter);
    body->addLayout(rightCol, 1);

    m_chart = new Sparkline(QStringLiteral("battery"));
    m_chart->setCeiling(65.0);
    m_chart->setUnitSuffix(QStringLiteral(" W"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    layout->addLayout(header);
    layout->addLayout(body);
    layout->addWidget(m_chart, 1);
}

void BatterySummaryCard::setSnapshot(const MetricSnapshot& s) {
    const auto& b = s.battery;
    if (!b.present) {
        m_chip->setState(b.ac_online ? QStringLiteral("交流电源") : QStringLiteral("无电池"), QStringLiteral("tertiary"));
        m_ring->setValue(std::nullopt, QStringLiteral("未检测"));
        setTextIfChanged(m_powerHero, b.ac_online ? QStringLiteral("AC 供电") : QStringLiteral("--"));
        m_etaLabel->setText(QStringLiteral("当前设备未配备电池"));
        m_stats->set(QStringLiteral("健康度"), QStringLiteral("--"));
        m_stats->set(QStringLiteral("循环次数"), QStringLiteral("--"));
        m_stats->set(QStringLiteral("电压"), QStringLiteral("--"));
        m_chart->addValue(0.0);
        return;
    }

    const bool charging = (b.status == QStringLiteral("Charging"));
    const bool discharging = (b.status == QStringLiteral("Discharging"));
    const QColor bColor = theme::batteryColor(b.percent, charging);

    m_badge->setCustomColor(bColor);
    m_badge->setKind(charging ? icons::IconKind::Bolt : icons::IconKind::Battery);
    m_ring->setCustomAccent(bColor, charging ? theme::palette().batteryEnd : bColor.lighter(115));

    QString chipText = QStringLiteral("已充满");
    QString chipRole = QStringLiteral("good");
    if (charging) {
        chipText = (b.charge_mode == QStringLiteral("Fast")) ? QStringLiteral("正在快充") : QStringLiteral("正在充电");
        chipRole = QStringLiteral("battery");
    } else if (discharging) {
        chipText = QStringLiteral("电池供电");
        chipRole = (b.percent.has_value() && *b.percent <= 20.0) ? QStringLiteral("warning") : QStringLiteral("swap");
    } else if (b.status == QStringLiteral("Not charging") && b.ac_online) {
        chipText = (b.conservation_mode.value_or(false) || b.charge_mode == QStringLiteral("Long_Life"))
                       ? QStringLiteral("养护上限")
                       : QStringLiteral("AC 直供");
        chipRole = QStringLiteral("good");
    }
    m_chip->setState(chipText, chipRole);

    m_ring->setValue(b.percent, charging ? QStringLiteral("充电中") : (discharging ? QStringLiteral("放电中") : QStringLiteral("电量")));

    if (b.power_watts.has_value() && *b.power_watts >= 0.05) {
        setTextIfChanged(m_powerHero, fmt::formatWatts(b.power_watts, true, charging));
    } else {
        setTextIfChanged(m_powerHero, b.ac_online ? QStringLiteral("AC 供电") : QStringLiteral("待机"));
    }

    QString etaText;
    if (charging && b.time_remaining_sec.has_value()) {
        etaText = QStringLiteral("预计 %1 充满").arg(fmt::formatEta(b.time_remaining_sec));
    } else if (discharging && b.time_remaining_sec.has_value()) {
        etaText = QStringLiteral("预计可用 %1").arg(fmt::formatEta(b.time_remaining_sec));
    } else if (b.energy_now_wh.has_value() && b.energy_full_wh.has_value()) {
        etaText = QStringLiteral("%1 / %2").arg(fmt::formatEnergyWh(b.energy_now_wh), fmt::formatEnergyWh(b.energy_full_wh));
    } else {
        etaText = fmt::batteryStatusLabel(b.status, b.ac_online);
    }
    m_etaLabel->setText(etaText);

    m_stats->set(QStringLiteral("健康度"), fmt::formatPercent(b.health_percent, 1));
    m_stats->set(QStringLiteral("循环次数"), b.cycle_count.has_value() ? QStringLiteral("%1 次").arg(*b.cycle_count) : QStringLiteral("--"));
    m_stats->set(QStringLiteral("电压"), fmt::formatVoltage(b.voltage_volts));

    m_chart->setCustomColor(charging ? theme::palette().battery : theme::palette().swap);
    const double watts = b.power_watts.value_or(0.0);
    m_maxPowerSeen = std::max(m_maxPowerSeen, watts);
    m_chart->setCeiling(nicePowerCeiling(m_maxPowerSeen * 1.15));
    m_chart->addValue(watts);
}

// --- RateBlock & NetworkCard ---

RateBlock::RateBlock(const QString& caption, const QString& role, QWidget* parent) : QWidget(parent) {
    auto* capRow = new QHBoxLayout();
    capRow->setContentsMargins(0, 0, 0, 0);
    capRow->setSpacing(5);
    capRow->addWidget(new Dot(role, 7.0));
    capRow->addWidget(makeLabel(caption, 11, QFont::Medium, QStringLiteral("secondary")));
    capRow->addStretch(1);

    value = makeLabel(QStringLiteral("--"), 20, QFont::DemiBold, QString(), true, true);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    layout->addLayout(capRow);
    layout->addWidget(value);
}

NetworkCard::NetworkCard(QWidget* parent) : Card(parent) {
    setMinimumHeight(216);
    auto* header = makeCardHeader(icons::IconKind::Network, QStringLiteral("rx"), QStringLiteral("网络"));
    m_chip = new StatusChip();
    m_chip->setState(QStringLiteral("未连接"), QStringLiteral("tertiary"));
    m_peak = new ElidedLabel(11, QFont::Normal, QStringLiteral("tertiary"));
    header->addSpacing(6);
    header->addWidget(m_chip);
    header->addSpacing(12);
    header->addWidget(m_peak, 1);

    m_down = new RateBlock(QStringLiteral("下载"), QStringLiteral("rx"));
    m_up = new RateBlock(QStringLiteral("上传"), QStringLiteral("tx"));
    m_total = makeLabel(QStringLiteral("↓ --  ↑ --"), 12, QFont::Medium, QStringLiteral("secondary"), true);
    m_total->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto* totalCap = makeLabel(QStringLiteral("开机以来累计"), 11, QFont::Normal, QStringLiteral("tertiary"));
    totalCap->setAlignment(Qt::AlignRight);

    auto* totals = new QVBoxLayout();
    totals->setSpacing(3);
    totals->addWidget(totalCap);
    totals->addWidget(m_total);

    auto* rates = new QHBoxLayout();
    rates->setSpacing(28);
    rates->addWidget(m_down);
    rates->addWidget(m_up);
    rates->addStretch(1);
    rates->addLayout(totals);

    m_chart = new NetworkChart();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 12);
    layout->setSpacing(10);
    layout->addLayout(header);
    layout->addLayout(rates);
    layout->addWidget(m_chart, 1);
}

void NetworkCard::setSnapshot(const MetricSnapshot& s) {
    const auto& net = s.network;
    m_chip->setState(
        QStringLiteral("%1 · %2").arg(net.interface, net.is_up ? QStringLiteral("在线") : QStringLiteral("离线")),
        net.is_up ? QStringLiteral("good") : QStringLiteral("tertiary"));
    setTextIfChanged(m_down->value, fmt::formatRate(net.rx_rate));
    setTextIfChanged(m_up->value, fmt::formatRate(net.tx_rate));
    setTextIfChanged(m_total, QStringLiteral("↓ %1   ↑ %2").arg(fmt::formatBytes(net.rx_total), fmt::formatBytes(net.tx_total)));
    m_chart->pushRates(net.rx_rate, net.tx_rate);
    m_peak->setText(QStringLiteral("近 60 秒峰值 ↓ %1").arg(fmt::formatRate(m_chart->peak())));
}

// --- SystemCard ---

SystemCard::SystemCard(QWidget* parent) : Card(parent) {
    setMinimumHeight(216);
    auto* swapHeader = makeCardHeader(icons::IconKind::Swap, QStringLiteral("swap"), QStringLiteral("交换空间"));
    m_swapValue = makeLabel(QStringLiteral("--"), 13, QFont::DemiBold, QString(), true);
    swapHeader->addStretch(1);
    swapHeader->addWidget(m_swapValue);

    m_swapBar = new CapsuleBar(QStringLiteral("swap"), 6);
    m_swapDetail = makeLabel(QStringLiteral("正在采样…"), 11, QFont::Normal, QStringLiteral("secondary"), true);

    auto* sysHeader = makeCardHeader(icons::IconKind::Cpu, QStringLiteral("tertiary"), QStringLiteral("系统"));
    m_stats = new StatList({QStringLiteral("平均负载"), QStringLiteral("运行时间"), QStringLiteral("电源模式"), QStringLiteral("内核")});

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);
    layout->addLayout(swapHeader);
    layout->addWidget(m_swapBar);
    layout->addWidget(m_swapDetail);
    layout->addSpacing(3);
    layout->addWidget(new Hairline());
    layout->addSpacing(3);
    layout->addLayout(sysHeader);
    layout->addWidget(m_stats);
    layout->addStretch(1);
}

void SystemCard::setSnapshot(const MetricSnapshot& s) {
    if (s.swap.total > 0) {
        setTextIfChanged(m_swapValue, fmt::formatPercent(s.swap.percent));
        setTextIfChanged(m_swapDetail, QStringLiteral("已用 %1 / 共 %2").arg(fmt::formatBytes(s.swap.used), fmt::formatBytes(s.swap.total)));
        m_swapBar->setValue(s.swap.percent);
    } else {
        setTextIfChanged(m_swapValue, QStringLiteral("未启用"));
        setTextIfChanged(m_swapDetail, QStringLiteral("系统当前没有启用交换空间"));
        m_swapBar->setValue(0.0);
    }

    m_stats->set(QStringLiteral("平均负载"), QStringLiteral("%1 · %2 · %3").arg(s.load_average[0], 0, 'f', 2).arg(s.load_average[1], 0, 'f', 2).arg(s.load_average[2], 0, 'f', 2));
    m_stats->set(QStringLiteral("运行时间"), fmt::formatDuration(s.uptime));
    m_stats->set(QStringLiteral("电源模式"), fmt::platformProfileLabel(s.battery.platform_profile));
    m_stats->set(QStringLiteral("内核"), s.kernel);
}

// --- CoresCard ---

CoresCard::CoresCard(QWidget* parent) : Card(parent) {
    setMinimumHeight(216);
    auto* header = makeCardHeader(icons::IconKind::Cores, QStringLiteral("cpu"), QStringLiteral("CPU 核心"));
    m_summary = new ElidedLabel(11, QFont::Normal, QStringLiteral("tertiary"));
    header->addSpacing(10);
    header->addWidget(m_summary, 1);

    m_bars = new CoreBars();
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 12);
    layout->setSpacing(12);
    layout->addLayout(header);
    layout->addWidget(m_bars, 1);
}

void CoresCard::setSnapshot(const MetricSnapshot& s) {
    m_bars->setValues(s.cpu_per_core);
    int busiest = 0;
    double maxVal = 0.0;
    for (int i = 0; i < s.cpu_per_core.size(); ++i) {
        if (s.cpu_per_core[i] > maxVal) {
            maxVal = s.cpu_per_core[i];
            busiest = i;
        }
    }
    m_summary->setText(QStringLiteral("%1 个逻辑核心 · 最忙 #%2 %3%")
                           .arg(s.cpu_per_core.size())
                           .arg(busiest)
                           .arg(qRound(maxVal)));
}

// --- MiniProcessCard ---

MiniProcessCard::MiniProcessCard(QWidget* parent) : Card(parent) {
    setMinimumHeight(216);
    auto* header = makeCardHeader(icons::IconKind::Processes, QStringLiteral("gpu"), QStringLiteral("活跃进程"));
    auto* allBtn = new QPushButton(QStringLiteral("全部 →"));
    allBtn->setFlat(true);
    allBtn->setCursor(Qt::PointingHandCursor);
    allBtn->setFont(theme::font(11, QFont::DemiBold));
    allBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; background: transparent; padding: 2px 4px; }"));
    connect(allBtn, &QPushButton::clicked, this, &MiniProcessCard::viewAllRequested);

    header->addStretch(1);
    header->addWidget(allBtn);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    layout->addLayout(header);

    auto* rowsBox = new QVBoxLayout();
    rowsBox->setSpacing(8);
    for (int i = 0; i < 5; ++i) {
        auto* rowContainer = new QVBoxLayout();
        rowContainer->setSpacing(3);
        auto* line = new QHBoxLayout();
        line->setSpacing(8);
        Row r;
        r.name = makeLabel(QStringLiteral("--"), 12, QFont::Medium);
        r.name->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        r.cpu = makeLabel(QStringLiteral("--"), 12, QFont::DemiBold, QString(), true);
        r.cpu->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        r.cpu->setMinimumWidth(52);
        r.mem = makeLabel(QStringLiteral("--"), 11, QFont::Normal, QStringLiteral("tertiary"), true);
        r.mem->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        r.mem->setMinimumWidth(44);
        r.bar = new CapsuleBar(QStringLiteral("cpu"), 4);

        line->addWidget(r.name, 1);
        line->addWidget(r.mem);
        line->addWidget(r.cpu);
        rowContainer->addLayout(line);
        rowContainer->addWidget(r.bar);
        rowsBox->addLayout(rowContainer);
        m_rows.append(r);
    }
    layout->addLayout(rowsBox);
    layout->addStretch(1);
}

void MiniProcessCard::setSnapshot(const MetricSnapshot& s) {
    for (int i = 0; i < m_rows.size(); ++i) {
        auto& r = m_rows[i];
        if (i < s.processes.size()) {
            const auto& proc = s.processes[i];
            setTextIfChanged(r.name, proc.name);
            setTextIfChanged(r.cpu, QStringLiteral("%1%").arg(proc.cpu_percent, 0, 'f', 1));
            setTextIfChanged(r.mem, QStringLiteral("%1%").arg(proc.memory_percent, 0, 'f', 1));
            r.bar->setValue(std::min(100.0, proc.cpu_percent));
        } else {
            setTextIfChanged(r.name, QStringLiteral("--"));
            setTextIfChanged(r.cpu, QStringLiteral("--"));
            setTextIfChanged(r.mem, QStringLiteral("--"));
            r.bar->setValue(0.0);
        }
    }
}

// --- ProcessTable ---

ProcessTable::ProcessTable(QWidget* parent) : QTableWidget(0, 5, parent) {
    const QFont headerFont = theme::font(11, QFont::DemiBold);
    const QStringList headers = {
        QStringLiteral("进程"),
        QStringLiteral("CPU"),
        QStringLiteral("内存 %"),
        QStringLiteral("常驻内存"),
        QStringLiteral("PID"),
    };
    for (int col = 0; col < headers.size(); ++col) {
        auto* item = new QTableWidgetItem(headers[col]);
        const Qt::Alignment align = (col == 0) ? Qt::AlignLeft : Qt::AlignRight;
        item->setTextAlignment(align | Qt::AlignVCenter);
        item->setFont(headerFont);
        setHorizontalHeaderItem(col, item);
    }

    QHeaderView* header = horizontalHeader();
    header->setFixedHeight(kHeaderHeight);
    header->setHighlightSections(false);
    header->setSectionsClickable(false);
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    const QList<QPair<int, int>> fixedCols = {{1, 88}, {2, 86}, {3, 108}, {4, 86}};
    for (const auto& pair : fixedCols) {
        header->setSectionResizeMode(pair.first, QHeaderView::Fixed);
        setColumnWidth(pair.first, pair.second);
    }

    QHeaderView* rows = verticalHeader();
    rows->setVisible(false);
    rows->setSectionResizeMode(QHeaderView::Fixed);
    rows->setDefaultSectionSize(kRowHeight);

    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionMode(QAbstractItemView::NoSelection);
    setFocusPolicy(Qt::NoFocus);
    setShowGrid(false);
    setAlternatingRowColors(true);
    setWordWrap(false);
    setTextElideMode(Qt::ElideRight);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setFrameShape(QFrame::NoFrame);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ProcessTable::setProcesses(const QVector<ProcessMetrics>& processes) {
    m_all = processes;
    applyFilterAndSort();
}

void ProcessTable::setFilterText(const QString& text) {
    m_filter = text.trimmed();
    applyFilterAndSort();
}

void ProcessTable::setSortKey(SortKey key) {
    m_sort = key;
    applyFilterAndSort();
}

void ProcessTable::applyFilterAndSort() {
    m_filtered.clear();
    for (const auto& proc : m_all) {
        if (!m_filter.isEmpty()) {
            const bool nameMatch = proc.name.contains(m_filter, Qt::CaseInsensitive);
            const bool pidMatch = QString::number(proc.pid).contains(m_filter);
            if (!nameMatch && !pidMatch) {
                continue;
            }
        }
        m_filtered.append(proc);
    }

    std::sort(m_filtered.begin(), m_filtered.end(), [this](const ProcessMetrics& a, const ProcessMetrics& b) {
        if (m_sort == SortKey::Memory) {
            if (a.memory_bytes != b.memory_bytes) return a.memory_bytes > b.memory_bytes;
            return a.cpu_percent > b.cpu_percent;
        }
        if (m_sort == SortKey::Pid) {
            return a.pid < b.pid;
        }
        if (a.cpu_percent != b.cpu_percent) return a.cpu_percent > b.cpu_percent;
        return a.memory_percent > b.memory_percent;
    });

    renderRows();
}

void ProcessTable::resizeEvent(QResizeEvent* event) {
    QTableWidget::resizeEvent(event);
    renderRows();
}

void ProcessTable::renderRows() {
    const auto& p = theme::palette();
    const QFont nameFont = theme::font(12);
    const QFont numFont = theme::font(12, QFont::Normal, true);
    const QFont hotFont = theme::font(12, QFont::DemiBold, true);

    if (rowCount() != m_filtered.size()) {
        setRowCount(m_filtered.size());
    }

    const Qt::Alignment left = Qt::AlignLeft | Qt::AlignVCenter;
    const Qt::Alignment right = Qt::AlignRight | Qt::AlignVCenter;

    for (int row = 0; row < m_filtered.size(); ++row) {
        const auto& proc = m_filtered[row];
        const bool hot = proc.cpu_percent >= 50.0;

        struct Cell {
            QString text;
            Qt::Alignment align;
            QFont font;
            QColor color;
        };
        const Cell cells[5] = {
            {proc.name, left, nameFont, p.text},
            {QStringLiteral("%1%").arg(proc.cpu_percent, 0, 'f', 1), right, hot ? hotFont : numFont, hot ? p.warningText : p.text},
            {QStringLiteral("%1%").arg(proc.memory_percent, 0, 'f', 1), right, numFont, p.text},
            {fmt::formatBytes(proc.memory_bytes), right, numFont, p.secondary},
            {QString::number(proc.pid), right, numFont, p.tertiary},
        };
        for (int col = 0; col < 5; ++col) {
            QTableWidgetItem* it = item(row, col);
            if (!it) {
                it = new QTableWidgetItem();
                setItem(row, col, it);
            }
            it->setText(cells[col].text);
            it->setTextAlignment(cells[col].align);
            it->setFont(cells[col].font);
            it->setForeground(cells[col].color);
        }
    }
}

// --- OverviewPage ---

OverviewPage::OverviewPage(QWidget* parent) : QWidget(parent) {
    m_cpu = new MetricCard(QStringLiteral("处理器"), QStringLiteral("cpu"), icons::IconKind::Cpu, {QStringLiteral("频率"), QStringLiteral("温度"), QStringLiteral("最忙核心")});
    m_gpu = new MetricCard(QStringLiteral("图形处理器"), QStringLiteral("gpu"), icons::IconKind::Gpu, {QStringLiteral("显存"), QStringLiteral("温度"), QStringLiteral("功耗")});
    m_ram = new MetricCard(QStringLiteral("内存"), QStringLiteral("ram"), icons::IconKind::Memory, {QStringLiteral("已用"), QStringLiteral("可用"), QStringLiteral("缓存")});
    m_battery = new BatterySummaryCard();
    m_network = new NetworkCard();
    m_cores = new CoresCard();
    m_system = new SystemCard();
    m_processes = new MiniProcessCard();

    connect(m_battery, &Card::clicked, this, &OverviewPage::openBatteryRequested);
    connect(m_processes, &MiniProcessCard::viewAllRequested, this, &OverviewPage::openProcessesRequested);

    m_cpuSubtitle = fmt::cpuModelName(cpuModelString());

    m_grid = new QGridLayout(this);
    m_grid->setContentsMargins(20, 16, 20, 20);
    m_grid->setSpacing(14);
    reflow(QStringLiteral("wide"));
}

void OverviewPage::reflow(const QString& bp) {
    if (bp == m_breakpoint) {
        return;
    }
    m_breakpoint = bp;

    QWidget* cards[] = {m_cpu, m_gpu, m_ram, m_battery, m_network, m_cores, m_system, m_processes};
    for (QWidget* w : cards) {
        m_grid->removeWidget(w);
    }
    for (int i = 0; i < 8; ++i) {
        m_grid->setColumnStretch(i, 0);
        m_grid->setRowStretch(i, 0);
    }

    struct Placement {
        QWidget* w;
        int row;
        int col;
        int span;
    };

    if (bp == QStringLiteral("wide")) {
        const Placement p[] = {
            {m_cpu, 0, 0, 1},
            {m_gpu, 0, 1, 1},
            {m_ram, 0, 2, 1},
            {m_battery, 1, 0, 1},
            {m_network, 1, 1, 2},
            {m_cores, 2, 0, 1},
            {m_system, 2, 1, 1},
            {m_processes, 2, 2, 1},
        };
        for (const auto& item : p) m_grid->addWidget(item.w, item.row, item.col, 1, item.span);
        for (int c = 0; c < 3; ++c) m_grid->setColumnStretch(c, 1);
        m_grid->setRowStretch(1, 1);
        m_grid->setRowStretch(2, 1);
    } else if (bp == QStringLiteral("medium")) {
        const Placement p[] = {
            {m_cpu, 0, 0, 1},
            {m_gpu, 0, 1, 1},
            {m_ram, 1, 0, 1},
            {m_battery, 1, 1, 1},
            {m_network, 2, 0, 2},
            {m_cores, 3, 0, 1},
            {m_system, 3, 1, 1},
            {m_processes, 4, 0, 2},
        };
        for (const auto& item : p) m_grid->addWidget(item.w, item.row, item.col, 1, item.span);
        for (int c = 0; c < 2; ++c) m_grid->setColumnStretch(c, 1);
        m_grid->setRowStretch(2, 1);
    } else {
        int r = 0;
        for (QWidget* w : cards) {
            m_grid->addWidget(w, r++, 0, 1, 1);
        }
        m_grid->setColumnStretch(0, 1);
    }
}

void OverviewPage::resizeEvent(QResizeEvent* event) {
    const int w = event->size().width();
    reflow(w >= 1060 ? QStringLiteral("wide") : (w >= 720 ? QStringLiteral("medium") : QStringLiteral("narrow")));
    QWidget::resizeEvent(event);
}

void OverviewPage::setSnapshot(const MetricSnapshot& s) {
    double maxCore = 0.0;
    for (double v : s.cpu_per_core) {
        maxCore = std::max(maxCore, v);
    }
    m_cpu->setMetric(
        s.cpu_percent,
        QStringLiteral("总负载"),
        {
            {QStringLiteral("频率"), fmt::formatFrequency(s.cpu_frequency_mhz)},
            {QStringLiteral("温度"), fmt::formatTemperature(s.cpu_temperature)},
            {QStringLiteral("最忙核心"), fmt::formatPercent(maxCore)},
        },
        m_cpuSubtitle);

    const auto gpu = s.primaryGpu();
    if (!gpu.has_value()) {
        m_gpu->setMetric(
            std::nullopt,
            QStringLiteral("未检测到"),
            {{QStringLiteral("显存"), QStringLiteral("--")}, {QStringLiteral("温度"), QStringLiteral("--")}, {QStringLiteral("功耗"), QStringLiteral("--")}},
            QStringLiteral("没有可读取的 GPU"));
    } else {
        const QString vram = (gpu->memory_total.has_value() && *gpu->memory_total > 0)
                                 ? QStringLiteral("%1 / %2").arg(fmt::formatBytes(gpu->memory_used), fmt::formatBytes(gpu->memory_total))
                                 : QStringLiteral("共享内存");
        m_gpu->setMetric(
            gpu->percent,
            QStringLiteral("GPU 负载"),
            {
                {QStringLiteral("显存"), vram},
                {QStringLiteral("温度"), fmt::formatTemperature(gpu->temperature)},
                {QStringLiteral("功耗"), fmt::formatWatts(gpu->power_watts)},
            },
            gpu->name);
    }

    m_ram->setMetric(
        s.memory.percent,
        QStringLiteral("已使用"),
        {
            {QStringLiteral("已用"), fmt::formatBytes(s.memory.used)},
            {QStringLiteral("可用"), fmt::formatBytes(s.memory.available)},
            {QStringLiteral("缓存"), fmt::formatBytes(s.memory.cached)},
        },
        QStringLiteral("共 %1").arg(fmt::formatBytes(s.memory.total)));

    m_battery->setSnapshot(s);
    m_network->setSnapshot(s);
    m_cores->setSnapshot(s);
    m_system->setSnapshot(s);
    m_processes->setSnapshot(s);
}

// --- BatteryPage ---

BatteryPage::BatteryPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 14, 20, 18);
    root->setSpacing(12);

    // 1. Hero Card
    auto* heroCard = new Card();
    auto* heroHeader = makeCardHeader(icons::IconKind::Battery, QStringLiteral("battery"), QStringLiteral("电池与电源状态"), heroCard, &m_heroBadge);
    m_acChip = new StatusChip();
    m_profileChip = new StatusChip();
    heroHeader->addStretch(1);
    heroHeader->addWidget(m_profileChip);
    heroHeader->addSpacing(6);
    heroHeader->addWidget(m_acChip);

    m_bigPercent = makeLabel(QStringLiteral("--%"), 32, QFont::Bold, QString(), true, true);
    m_statusText = makeLabel(QStringLiteral("正在读取电池状态…"), 13, QFont::Medium, QStringLiteral("secondary"));

    auto* leftHero = new QVBoxLayout();
    leftHero->setSpacing(2);
    leftHero->addWidget(m_bigPercent);
    leftHero->addWidget(m_statusText);

    m_powerHero = makeLabel(QStringLiteral("--"), 26, QFont::DemiBold, QString(), true, true);
    m_powerHero->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_energySub = makeLabel(QStringLiteral("-- / --"), 12, QFont::Medium, QStringLiteral("secondary"), true);
    m_energySub->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto* rightHero = new QVBoxLayout();
    rightHero->setSpacing(2);
    rightHero->addWidget(m_powerHero);
    rightHero->addWidget(m_energySub);

    auto* heroRow = new QHBoxLayout();
    heroRow->addLayout(leftHero);
    heroRow->addStretch(1);
    heroRow->addLayout(rightHero);

    m_levelBar = new BatteryLevelBar();

    auto* heroLayout = new QVBoxLayout(heroCard);
    heroLayout->setContentsMargins(18, 14, 18, 14);
    heroLayout->setSpacing(10);
    heroLayout->addLayout(heroHeader);
    heroLayout->addLayout(heroRow);
    heroLayout->addWidget(m_levelBar);
    root->addWidget(heroCard);

    // 2. Power & Charging Control Card
    m_controlCard = new Card();
    auto* ctrlHeader = makeCardHeader(icons::IconKind::Bolt, QStringLiteral("cpu"), QStringLiteral("充电与电源档位控制"));
    m_controlStatus = new StatusChip();
    m_controlStatus->setState(QStringLiteral("就绪"), QStringLiteral("good"));
    ctrlHeader->addStretch(1);
    ctrlHeader->addWidget(m_controlStatus);

    m_chargeControl = new SegmentedControl({QStringLiteral("快充"), QStringLiteral("标准"), QStringLiteral("养护模式")});
    m_chargeDesc = makeLabel(QStringLiteral("选择电池充电策略"), 11, QFont::Normal, QStringLiteral("tertiary"));

    auto* chargeCol = new QVBoxLayout();
    chargeCol->setSpacing(6);
    auto* chargeTitleRow = new QHBoxLayout();
    chargeTitleRow->setSpacing(8);
    chargeTitleRow->addWidget(makeLabel(QStringLiteral("充电档位"), 12, QFont::DemiBold, QStringLiteral("secondary")));
    chargeTitleRow->addStretch(1);
    chargeTitleRow->addWidget(m_chargeDesc);
    chargeCol->addLayout(chargeTitleRow);
    chargeCol->addWidget(m_chargeControl);

    m_profileControl = new SegmentedControl({QStringLiteral("低电量"), QStringLiteral("平衡"), QStringLiteral("高性能")});
    m_profileDesc = makeLabel(QStringLiteral("系统功耗与性能调节（免密直切）"), 11, QFont::Normal, QStringLiteral("tertiary"));

    auto* profileCol = new QVBoxLayout();
    profileCol->setSpacing(6);
    auto* profileTitleRow = new QHBoxLayout();
    profileTitleRow->setSpacing(8);
    profileTitleRow->addWidget(makeLabel(QStringLiteral("性能档位"), 12, QFont::DemiBold, QStringLiteral("secondary")));
    profileTitleRow->addStretch(1);
    profileTitleRow->addWidget(m_profileDesc);
    profileCol->addLayout(profileTitleRow);
    profileCol->addWidget(m_profileControl);

    auto* controlsGrid = new QHBoxLayout();
    controlsGrid->setSpacing(24);
    controlsGrid->addLayout(chargeCol, 1);
    controlsGrid->addLayout(profileCol, 1);

    m_controlDivider = new Hairline();
    m_usbRow = new QWidget();
    auto* usbLayout = new QHBoxLayout(m_usbRow);
    usbLayout->setContentsMargins(0, 2, 0, 0);
    usbLayout->setSpacing(10);
    auto* usbTextCol = new QHBoxLayout();
    usbTextCol->setSpacing(8);
    usbTextCol->addWidget(makeLabel(QStringLiteral("关机 USB 供电"), 12, QFont::Medium));
    usbTextCol->addWidget(makeLabel(QStringLiteral("合盖或关机时继续通过 USB 接口对外供电"), 11, QFont::Normal, QStringLiteral("tertiary")));
    m_usbSwitch = new AppleSwitch();
    usbLayout->addLayout(usbTextCol);
    usbLayout->addStretch(1);
    usbLayout->addWidget(m_usbSwitch);

    auto* ctrlLayout = new QVBoxLayout(m_controlCard);
    ctrlLayout->setContentsMargins(16, 13, 16, 13);
    ctrlLayout->setSpacing(10);
    ctrlLayout->addLayout(ctrlHeader);
    ctrlLayout->addLayout(controlsGrid);
    ctrlLayout->addWidget(m_controlDivider);
    ctrlLayout->addWidget(m_usbRow);
    root->addWidget(m_controlCard);

    connect(m_chargeControl, &SegmentedControl::currentIndexChanged, this, [this](int idx) {
        if (m_controlBusy || idx < 0 || idx >= m_chargeModeKeys.size() || m_currentBatName.isEmpty()) {
            return;
        }
        emit chargeModeRequested(m_currentBatName, m_chargeModeKeys[idx], m_currentChargeMode);
    });
    connect(m_profileControl, &SegmentedControl::currentIndexChanged, this, [this](int idx) {
        if (m_controlBusy || idx < 0 || idx >= m_profileKeys.size()) {
            return;
        }
        emit powerProfileRequested(m_profileKeys[idx]);
    });
    connect(m_usbSwitch, &AppleSwitch::toggledByUser, this, [this](bool enabled) {
        if (m_controlBusy) {
            return;
        }
        emit usbChargingRequested(enabled);
    });

    // 3. Middle Row: Power Chart (3) + Battery Health (2)
    auto* midRow = new QHBoxLayout();
    midRow->setSpacing(12);

    auto* chartCard = new Card();
    chartCard->setMinimumHeight(214);
    auto* chartHeader = makeCardHeader(icons::IconKind::Bolt, QStringLiteral("swap"), QStringLiteral("实时功耗曲线（近 5 分钟）"));
    m_powerSummary = new ElidedLabel(11, QFont::Normal, QStringLiteral("tertiary"));
    chartHeader->addSpacing(10);
    chartHeader->addWidget(m_powerSummary, 1);

    m_powerChart = new PowerChart();
    m_minW = makeLabel(QStringLiteral("最低 --"), 11, QFont::Medium, QStringLiteral("secondary"), true);
    m_avgW = makeLabel(QStringLiteral("均值 --"), 11, QFont::Medium, QStringLiteral("secondary"), true);
    m_peakW = makeLabel(QStringLiteral("峰值 --"), 11, QFont::Medium, QStringLiteral("secondary"), true);

    auto* statsFooter = new QHBoxLayout();
    statsFooter->setSpacing(16);
    statsFooter->addWidget(m_minW);
    statsFooter->addWidget(m_avgW);
    statsFooter->addWidget(m_peakW);
    statsFooter->addStretch(1);

    auto* chartLayout = new QVBoxLayout(chartCard);
    chartLayout->setContentsMargins(16, 14, 16, 14);
    chartLayout->setSpacing(10);
    chartLayout->addLayout(chartHeader);
    chartLayout->addWidget(m_powerChart, 1);
    chartLayout->addLayout(statsFooter);

    auto* healthCard = new Card();
    healthCard->setMinimumHeight(214);
    auto* healthHeader = makeCardHeader(icons::IconKind::Heart, QStringLiteral("battery"), QStringLiteral("电池健康与策略"));
    m_healthChip = new StatusChip();
    healthHeader->addStretch(1);
    healthHeader->addWidget(m_healthChip);

    m_healthRing = new RingGauge(QStringLiteral("battery"), 96);
    m_healthRing->setUseLoadThresholds(false);
    m_healthStats = new StatList({
        QStringLiteral("满充容量"),
        QStringLiteral("设计容量"),
        QStringLiteral("循环计数"),
        QStringLiteral("充电策略"),
        QStringLiteral("养护模式"),
    });

    auto* healthBody = new QHBoxLayout();
    healthBody->setSpacing(18);
    healthBody->addWidget(m_healthRing, 0, Qt::AlignVCenter);
    healthBody->addWidget(m_healthStats, 1, Qt::AlignVCenter);

    auto* healthLayout = new QVBoxLayout(healthCard);
    healthLayout->setContentsMargins(16, 14, 16, 14);
    healthLayout->setSpacing(12);
    healthLayout->addLayout(healthHeader);
    healthLayout->addLayout(healthBody, 1);

    midRow->addWidget(chartCard, 3);
    midRow->addWidget(healthCard, 2);
    root->addLayout(midRow);

    // 3. Bottom Row: Hardware Specs (1) + Peripheral Batteries (1)
    auto* botRow = new QHBoxLayout();
    botRow->setSpacing(12);

    auto* specCard = new Card();
    specCard->setMinimumHeight(188);
    auto* specHeader = makeCardHeader(icons::IconKind::Plug, QStringLiteral("cpu"), QStringLiteral("电气与硬件参数"));
    m_specStats = new StatList({
        QStringLiteral("实时电压 / 标称"),
        QStringLiteral("实时电流"),
        QStringLiteral("电池温度"),
        QStringLiteral("制造商"),
        QStringLiteral("型号与电芯"),
        QStringLiteral("序列号"),
    });

    auto* specLayout = new QVBoxLayout(specCard);
    specLayout->setContentsMargins(16, 14, 16, 14);
    specLayout->setSpacing(12);
    specLayout->addLayout(specHeader);
    specLayout->addWidget(m_specStats);
    specLayout->addStretch(1);

    auto* periphCard = new Card();
    periphCard->setMinimumHeight(188);
    auto* periphHeader = makeCardHeader(icons::IconKind::Device, QStringLiteral("rx"), QStringLiteral("外设电池"));
    m_periphCount = makeLabel(QStringLiteral("UPower"), 11, QFont::Normal, QStringLiteral("tertiary"));
    periphHeader->addStretch(1);
    periphHeader->addWidget(m_periphCount);

    m_periphContainer = new QWidget();
    m_periphLayout = new QVBoxLayout(m_periphContainer);
    m_periphLayout->setContentsMargins(0, 0, 0, 0);
    m_periphLayout->setSpacing(10);

    auto* periphLayout = new QVBoxLayout(periphCard);
    periphLayout->setContentsMargins(16, 14, 16, 14);
    periphLayout->setSpacing(12);
    periphLayout->addLayout(periphHeader);
    periphLayout->addWidget(m_periphContainer, 1);

    botRow->addWidget(specCard, 1);
    botRow->addWidget(periphCard, 1);
    root->addLayout(botRow, 1);
}

void BatteryPage::setControlBusy(bool busy, const QString& statusText, const QString& statusRole) {
    m_controlBusy = busy;
    m_chargeControl->setEnabled(!busy && !m_chargeModeKeys.isEmpty());
    m_profileControl->setEnabled(!busy && !m_profileKeys.isEmpty());
    m_usbSwitch->setEnabled(!busy && m_latestSnap.battery.usb_charging.has_value());
    if (!statusText.isEmpty()) {
        m_controlStatus->setState(statusText, statusRole);
    }
}

void BatteryPage::showControlFeedback(bool ok, bool cancelled, const QString& message) {
    setControlBusy(false);
    if (ok) {
        m_controlStatus->setState(message, QStringLiteral("good"));
    } else if (cancelled) {
        m_controlStatus->setState(message, QStringLiteral("tertiary"));
    } else {
        m_controlStatus->setState(message, QStringLiteral("warning"));
    }
    if (m_hasLatestSnap) {
        setSnapshot(m_latestSnap);
    }
}

void BatteryPage::setSnapshot(const MetricSnapshot& s) {
    m_latestSnap = s;
    m_hasLatestSnap = true;
    const auto& b = s.battery;
    m_currentBatName = b.name;
    m_currentChargeMode = b.charge_mode;

    const bool charging = (b.status == QStringLiteral("Charging"));
    const bool discharging = (b.status == QStringLiteral("Discharging"));
    const QColor bColor = theme::batteryColor(b.percent, charging);

    m_heroBadge->setCustomColor(bColor);
    m_heroBadge->setKind(charging ? icons::IconKind::Bolt : icons::IconKind::Battery);

    m_acChip->setState(
        b.ac_online ? QStringLiteral("%1 · 电源已连接").arg(b.ac_name.isEmpty() ? QStringLiteral("AC") : b.ac_name)
                    : QStringLiteral("使用电池供电"),
        b.ac_online ? QStringLiteral("good") : QStringLiteral("swap"));

    const QString profileTxt = fmt::platformProfileLabel(b.platform_profile);
    m_profileChip->setVisible(!b.platform_profile.isEmpty());
    m_profileChip->setState(QStringLiteral("性能档位：%1").arg(profileTxt), QStringLiteral("cpu"));

    // Update Power & Charging Control Card
    if (!b.available_charge_modes.isEmpty()) {
        m_chargeModeKeys = b.available_charge_modes;
        QStringList labels;
        for (const QString& key : m_chargeModeKeys) {
            labels.append(fmt::chargeModeLabel(key));
        }
        m_chargeControl->setItems(labels);
        m_chargeControl->setEnabled(!m_controlBusy);
        const int activeChargeIdx = m_chargeModeKeys.indexOf(b.charge_mode);
        if (!m_controlBusy && activeChargeIdx >= 0) {
            m_chargeControl->setSilentIndex(activeChargeIdx, true);
        }
        if (b.charge_mode == QStringLiteral("Fast")) {
            m_chargeDesc->setText(QStringLiteral("快速充电已激活 · 缩短充满耗时"));
        } else if (b.charge_mode == QStringLiteral("Long_Life")) {
            m_chargeDesc->setText(QStringLiteral("养护模式 · 限制充电上限延缓老化"));
        } else {
            m_chargeDesc->setText(b.charge_writable ? QStringLiteral("标准充电 · 支持免密切换快充") : QStringLiteral("标准充电 · 切快充将弹窗授权"));
        }
    } else {
        m_chargeModeKeys.clear();
        m_chargeControl->setEnabled(false);
        m_chargeDesc->setText(QStringLiteral("当前电池未公开 charge_types 控制"));
    }

    if (!b.available_profiles.isEmpty()) {
        m_profileKeys = b.available_profiles;
        QStringList pLabels;
        for (const QString& key : m_profileKeys) {
            pLabels.append(fmt::platformProfileLabel(key));
        }
        m_profileControl->setItems(pLabels);
        m_profileControl->setEnabled(!m_controlBusy);
        const int activeProfIdx = m_profileKeys.indexOf(b.platform_profile);
        if (!m_controlBusy && activeProfIdx >= 0) {
            m_profileControl->setSilentIndex(activeProfIdx, true);
        }
        if (b.platform_profile == QStringLiteral("performance")) {
            m_profileDesc->setText(QStringLiteral("高性能 · 优先释放 CPU/GPU 算力"));
        } else if (b.platform_profile == QStringLiteral("low-power") || b.platform_profile == QStringLiteral("power-saver")) {
            m_profileDesc->setText(QStringLiteral("低功耗 · 限制峰值功耗延长续航"));
        } else {
            m_profileDesc->setText(QStringLiteral("平衡 · 动态兼顾响应与能效"));
        }
    } else {
        m_profileKeys.clear();
        m_profileControl->setEnabled(false);
        m_profileDesc->setText(QStringLiteral("未检测到平台性能档位接口"));
    }

    const bool hasUsb = b.usb_charging.has_value();
    m_controlDivider->setVisible(hasUsb);
    m_usbRow->setVisible(hasUsb);
    if (hasUsb && !m_controlBusy) {
        m_usbSwitch->setEnabled(true);
        m_usbSwitch->setCheckedSilent(*b.usb_charging, true);
    }

    m_controlCard->setVisible(!m_chargeModeKeys.isEmpty() || !m_profileKeys.isEmpty() || hasUsb);

    if (!b.present) {
        setTextIfChanged(m_bigPercent, QStringLiteral("未检测到电池"));
        setTextIfChanged(m_statusText, b.ac_online ? QStringLiteral("当前由交流电源直接供电") : QStringLiteral("无电池信息"));
        setTextIfChanged(m_powerHero, QStringLiteral("--"));
        setTextIfChanged(m_energySub, QStringLiteral("--"));
        m_levelBar->setState(std::nullopt, false, b.ac_online);
    } else {
        setTextIfChanged(m_bigPercent, fmt::formatPercent(b.percent));
        QString statusLine = fmt::batteryStatusLabel(b.status, b.ac_online);
        if (charging && b.time_remaining_sec.has_value()) {
            statusLine += QStringLiteral(" · 预计 %1 后充满").arg(fmt::formatEta(b.time_remaining_sec));
        } else if (discharging && b.time_remaining_sec.has_value()) {
            statusLine += QStringLiteral(" · 预计剩余可用 %1").arg(fmt::formatEta(b.time_remaining_sec));
        }
        setTextIfChanged(m_statusText, statusLine);

        setTextIfChanged(m_powerHero, b.power_watts.has_value() ? fmt::formatWatts(b.power_watts, true, charging) : QStringLiteral("--"));
        setTextIfChanged(m_energySub, QStringLiteral("%1 / %2").arg(fmt::formatEnergyWh(b.energy_now_wh), fmt::formatEnergyWh(b.energy_full_wh)));
        m_levelBar->setState(b.percent, charging, b.ac_online);
    }

    // Power chart
    const double watts = b.power_watts.value_or(0.0);
    m_powerChart->pushWatts(watts, charging);
    m_powerSummary->setText(charging ? QStringLiteral("充电输入功率") : (discharging ? QStringLiteral("系统放电功耗") : QStringLiteral("空闲待机")));
    setTextIfChanged(m_minW, QStringLiteral("最低 %1 W").arg(m_powerChart->minWatts(), 0, 'f', 1));
    setTextIfChanged(m_avgW, QStringLiteral("均值 %1 W").arg(m_powerChart->avgWatts(), 0, 'f', 1));
    setTextIfChanged(m_peakW, QStringLiteral("峰值 %1 W").arg(m_powerChart->peakWatts(), 0, 'f', 1));

    // Health card
    if (b.health_percent.has_value()) {
        const double h = *b.health_percent;
        const QColor hColor = h >= 80.0 ? theme::palette().good : (h >= 65.0 ? theme::palette().warning : theme::palette().danger);
        m_healthRing->setCustomAccent(hColor, hColor.lighter(115));
        m_healthRing->setValue(h, QStringLiteral("最大容量"));
        if (h >= 90.0) {
            m_healthChip->setState(QStringLiteral("状态极佳"), QStringLiteral("good"));
        } else if (h >= 80.0) {
            m_healthChip->setState(QStringLiteral("状态正常"), QStringLiteral("good"));
        } else {
            m_healthChip->setState(QStringLiteral("容量已衰减"), QStringLiteral("warning"));
        }
    } else {
        m_healthRing->setValue(std::nullopt, QStringLiteral("最大容量"));
        m_healthChip->setState(QStringLiteral("未知"), QStringLiteral("tertiary"));
    }
    m_healthStats->set(QStringLiteral("满充容量"), fmt::formatEnergyWh(b.energy_full_wh));
    m_healthStats->set(QStringLiteral("设计容量"), fmt::formatEnergyWh(b.energy_design_wh));
    m_healthStats->set(QStringLiteral("循环计数"), b.cycle_count.has_value() ? QStringLiteral("%1 次").arg(*b.cycle_count) : QStringLiteral("--"));
    m_healthStats->set(QStringLiteral("充电策略"), fmt::chargeModeLabel(b.charge_mode));
    m_healthStats->set(
        QStringLiteral("养护模式"),
        b.conservation_mode.has_value()
            ? (*b.conservation_mode ? QStringLiteral("已开启") : QStringLiteral("未开启"))
            : QStringLiteral("--"));

    // Hardware specs
    m_specStats->set(
        QStringLiteral("实时电压 / 标称"),
        QStringLiteral("%1 / %2").arg(fmt::formatVoltage(b.voltage_volts), fmt::formatVoltage(b.voltage_design_volts)));
    m_specStats->set(QStringLiteral("实时电流"), fmt::formatCurrent(b.current_amps));
    m_specStats->set(QStringLiteral("电池温度"), fmt::formatTemperature(b.temperature_c));
    m_specStats->set(QStringLiteral("制造商"), b.manufacturer.isEmpty() ? QStringLiteral("--") : b.manufacturer);
    const QString modelTech = (b.model_name.isEmpty() && b.technology.isEmpty())
                                  ? QStringLiteral("--")
                                  : QStringLiteral("%1 · %2").arg(
                                        b.model_name.isEmpty() ? QStringLiteral("--") : b.model_name,
                                        b.technology.isEmpty() ? QStringLiteral("--") : b.technology);
    m_specStats->set(QStringLiteral("型号与电芯"), modelTech);
    m_specStats->set(QStringLiteral("序列号"), b.serial_number.isEmpty() ? QStringLiteral("--") : b.serial_number);

    // Peripherals rebuild only when changed
    QString sig;
    for (const auto& pDev : b.peripherals) {
        sig += QStringLiteral("%1:%2:%3:%4|")
                   .arg(pDev.path, pDev.name, pDev.state)
                   .arg(pDev.percent.value_or(-1.0), 0, 'f', 1);
    }
    if (sig != m_lastPeriphSig) {
        m_lastPeriphSig = sig;
        while (QLayoutItem* item = m_periphLayout->takeAt(0)) {
            if (QWidget* w = item->widget()) {
                w->hide();
                w->setParent(nullptr);
                w->deleteLater();
            }
            delete item;
        }

        if (b.peripherals.isEmpty()) {
            setTextIfChanged(m_periphCount, QStringLiteral("0 台外设"));
            auto* emptyLabel = makeLabel(QStringLiteral("暂未检测到支持电量上报的蓝牙 / 无线外设"), 12, QFont::Normal, QStringLiteral("tertiary"));
            emptyLabel->setAlignment(Qt::AlignCenter);
            m_periphLayout->addStretch(1);
            m_periphLayout->addWidget(emptyLabel);
            m_periphLayout->addStretch(1);
        } else {
            setTextIfChanged(m_periphCount, QStringLiteral("%1 台外设").arg(b.peripherals.size()));
            for (const auto& pDev : b.peripherals) {
                auto* rowW = new QWidget();
                auto* rowL = new QVBoxLayout(rowW);
                rowL->setContentsMargins(0, 0, 0, 0);
                rowL->setSpacing(5);

                auto* topLine = new QHBoxLayout();
                topLine->setSpacing(8);
                topLine->addWidget(new GlyphBadge(peripheralIconKind(pDev.kind), QStringLiteral("rx"), 20));
                auto* nameLbl = new ElidedLabel(12, QFont::Medium, QStringLiteral("text"), Qt::AlignLeft);
                nameLbl->setText(pDev.name);
                auto* pctLbl = makeLabel(fmt::formatPercent(pDev.percent), 12, QFont::DemiBold, QString(), true);
                topLine->addWidget(nameLbl, 1);
                topLine->addWidget(pctLbl);

                auto* bar = new CapsuleBar(QStringLiteral("battery"), 5);
                bar->setUseLoadThresholds(false);
                if (pDev.percent.has_value()) {
                    bar->setCustomColor(theme::batteryColor(pDev.percent, pDev.state == QStringLiteral("Charging")));
                    bar->setValue(*pDev.percent);
                } else {
                    bar->setValue(0.0);
                }

                rowL->addLayout(topLine);
                rowL->addWidget(bar);
                m_periphLayout->addWidget(rowW);
            }
            m_periphLayout->addStretch(1);
        }
    }
}

// --- ProcessPage ---

ProcessPage::ProcessPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 20);
    root->setSpacing(14);

    auto* filterCard = new Card();
    auto* bar = new QHBoxLayout(filterCard);
    bar->setContentsMargins(16, 12, 16, 12);
    bar->setSpacing(12);

    bar->addWidget(new GlyphBadge(icons::IconKind::Processes, QStringLiteral("gpu"), 24));
    bar->addWidget(makeLabel(QStringLiteral("活跃进程"), 14, QFont::DemiBold));

    m_search = new QLineEdit();
    m_search->setObjectName(QStringLiteral("AppleSearch"));
    m_search->setPlaceholderText(QStringLiteral("搜索进程名称或 PID…"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(230);
    m_search->setMaximumWidth(340);
    m_search->setFixedHeight(30);
    m_search->setFont(theme::font(12));

    class SearchIconOverlay : public QWidget {
    public:
        explicit SearchIconOverlay(QWidget* parent) : QWidget(parent) {
            setAttribute(Qt::WA_TransparentForMouseEvents, true);
            setFixedSize(28, 30);
            move(0, 0);
        }
    protected:
        void paintEvent(QPaintEvent*) override {
            QPainter p(this);
            icons::drawIcon(p, QRectF(8.0, 7.0, 15.0, 15.0), icons::IconKind::Search, theme::palette().tertiary, 1.5);
        }
    };
    new SearchIconOverlay(m_search);

    m_sortControl = new SegmentedControl({QStringLiteral("CPU"), QStringLiteral("内存"), QStringLiteral("PID")});
    m_countChip = new StatusChip();
    m_countChip->setState(QStringLiteral("0 项"), QStringLiteral("tertiary"));

    bar->addStretch(1);
    bar->addWidget(m_search);
    bar->addWidget(m_sortControl);
    bar->addWidget(m_countChip);

    auto* tableCard = new Card();
    auto* tableLayout = new QVBoxLayout(tableCard);
    tableLayout->setContentsMargins(10, 10, 10, 10);
    m_table = new ProcessTable();
    tableLayout->addWidget(m_table, 1);

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString& txt) {
        m_table->setFilterText(txt);
        m_countChip->setState(QStringLiteral("%1 项").arg(m_table->filteredCount()), QStringLiteral("gpu"));
    });
    connect(m_sortControl, &SegmentedControl::currentIndexChanged, this, [this](int idx) {
        m_table->setSortKey(static_cast<ProcessTable::SortKey>(idx));
    });

    root->addWidget(filterCard);
    root->addWidget(tableCard, 1);
}

void ProcessPage::setSnapshot(const MetricSnapshot& s) {
    m_table->setProcesses(s.processes);
    m_countChip->setState(QStringLiteral("%1 项").arg(m_table->filteredCount()), QStringLiteral("gpu"));
}

void ProcessPage::refreshTheme() {
    m_table->renderRows();
}

// --- DashboardWindow ---

DashboardWindow::DashboardWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("Zenith Monitor"));
    setObjectName(QStringLiteral("ZenithDashboard"));
    setWindowFlag(Qt::FramelessWindowHint, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMinimumSize(720, 580);
    resize(1240, 820);

    m_surface = new WindowSurface(kRadius);
    m_toolbar = new UnifiedToolbar();

    m_overview = new OverviewPage();
    m_batteryPage = new BatteryPage();
    m_processPage = new ProcessPage();

    m_stack = new QStackedWidget();
    m_stack->addWidget(wrapInScroll(m_overview));
    m_stack->addWidget(wrapInScroll(m_batteryPage));
    m_stack->addWidget(m_processPage);

    auto* root = new QVBoxLayout(m_surface);
    root->setContentsMargins(1, 1, 1, 1);
    root->setSpacing(0);
    root->addWidget(m_toolbar);
    root->addWidget(m_stack, 1);
    setCentralWidget(m_surface);

    connect(m_toolbar, &UnifiedToolbar::closeRequested, this, &DashboardWindow::hideRequested);
    connect(m_toolbar, &UnifiedToolbar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_toolbar, &UnifiedToolbar::maximizeRequested, this, &DashboardWindow::toggleMaximized);
    connect(m_toolbar, &UnifiedToolbar::pageSelected, this, [this](int idx) { switchToPage(idx); });
    connect(m_toolbar, &UnifiedToolbar::appearanceClicked, this, &DashboardWindow::appearanceToggleRequested);

    connect(m_overview, &OverviewPage::openBatteryRequested, this, [this]() { switchToPage(1); });
    connect(m_overview, &OverviewPage::openProcessesRequested, this, [this]() { switchToPage(2); });

    connect(m_batteryPage, &BatteryPage::chargeModeRequested, this, &DashboardWindow::chargeModeRequested);
    connect(m_batteryPage, &BatteryPage::powerProfileRequested, this, &DashboardWindow::powerProfileRequested);
    connect(m_batteryPage, &BatteryPage::usbChargingRequested, this, &DashboardWindow::usbChargingRequested);

    connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+1")), this), &QShortcut::activated, this, [this]() { switchToPage(0); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+2")), this), &QShortcut::activated, this, [this]() { switchToPage(1); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+3")), this), &QShortcut::activated, this, [this]() { switchToPage(2); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+W")), this), &QShortcut::activated, this, &DashboardWindow::hideRequested);
    connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+Q")), this), &QShortcut::activated, this, &DashboardWindow::quitRequested);
}

void DashboardWindow::switchToPage(int index, bool animate) {
    if (index < 0 || index >= m_stack->count()) {
        return;
    }
    m_stack->setCurrentIndex(index);
    m_toolbar->nav->setCurrentIndex(index, animate);
}

void DashboardWindow::setSnapshot(const MetricSnapshot& snapshot) {
    m_toolbar->setSnapshot(snapshot);
    m_overview->setSnapshot(snapshot);
    m_batteryPage->setSnapshot(snapshot);
    m_processPage->setSnapshot(snapshot);
}

void DashboardWindow::setPowerControlBusy(bool busy, const QString& statusText, const QString& role) {
    m_batteryPage->setControlBusy(busy, statusText, role);
}

void DashboardWindow::showPowerControlFeedback(bool ok, bool cancelled, const QString& message) {
    m_batteryPage->showControlFeedback(ok, cancelled, message);
}

void DashboardWindow::applyTheme() {
    m_toolbar->appearanceToggle->syncTooltip();
    m_processPage->refreshTheme();
    const auto children = findChildren<QWidget*>();
    for (QWidget* w : children) {
        w->update();
    }
    update();
}

void DashboardWindow::toggleMaximized() {
    if (isMaximized()) {
        showNormal();
    } else {
        showMaximized();
    }
}

void DashboardWindow::showAndActivate() {
    if (!m_fitted) {
        fitToScreen();
    }
    if (isMinimized()) {
        showNormal();
    } else {
        show();
    }
    raise();
    activateWindow();
}

void DashboardWindow::fitToScreen() {
    m_fitted = true;
    QScreen* scr = screen() ? screen() : QApplication::primaryScreen();
    if (!scr) {
        return;
    }
    const QRect avail = scr->availableGeometry();
    resize(
        std::max(minimumWidth(), std::min(1240, static_cast<int>(avail.width() * 0.92))),
        std::max(minimumHeight(), std::min(820, static_cast<int>(avail.height() * 0.90))));
}

void DashboardWindow::showEvent(QShowEvent* event) {
    if (QWindow* handle = windowHandle(); handle && !m_watchingHandle) {
        handle->installEventFilter(this);
        m_watchingHandle = true;
    }
    QMainWindow::showEvent(event);
}

void DashboardWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::WindowStateChange) {
        const bool full = isMaximized() || isFullScreen();
        m_surface->setRadius(full ? 0.0 : kRadius);
    } else if (event->type() == QEvent::ActivationChange) {
        m_toolbar->lights->refresh();
    }
    QMainWindow::changeEvent(event);
}

void DashboardWindow::closeEvent(QCloseEvent* event) {
    event->ignore();
    emit hideRequested();
}

Qt::Edges DashboardWindow::edgesAt(const QPoint& pos) const {
    Qt::Edges edges;
    if (isMaximized() || isFullScreen()) {
        return edges;
    }
    const int x = pos.x();
    const int y = pos.y();
    const int w = width();
    const int h = height();
    if (x <= kResizeBand) edges |= Qt::LeftEdge;
    else if (x >= w - kResizeBand) edges |= Qt::RightEdge;
    if (y <= kResizeBand) edges |= Qt::TopEdge;
    else if (y >= h - kResizeBand) edges |= Qt::BottomEdge;

    if (edges == Qt::LeftEdge || edges == Qt::RightEdge) {
        if (y <= kResizeCorner) edges |= Qt::TopEdge;
        else if (y >= h - kResizeCorner) edges |= Qt::BottomEdge;
    } else if (edges == Qt::TopEdge || edges == Qt::BottomEdge) {
        if (x <= kResizeCorner) edges |= Qt::LeftEdge;
        else if (x >= w - kResizeCorner) edges |= Qt::RightEdge;
    }
    return edges;
}

Qt::CursorShape DashboardWindow::cursorForEdges(Qt::Edges edges, bool& hasCursor) {
    hasCursor = true;
    if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge)) {
        return Qt::SizeFDiagCursor;
    }
    if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge)) {
        return Qt::SizeBDiagCursor;
    }
    if (edges == Qt::LeftEdge || edges == Qt::RightEdge) {
        return Qt::SizeHorCursor;
    }
    if (edges == Qt::TopEdge || edges == Qt::BottomEdge) {
        return Qt::SizeVerCursor;
    }
    hasCursor = false;
    return Qt::ArrowCursor;
}

void DashboardWindow::setResizeCursor(Qt::CursorShape shape, bool hasCursor) {
    if (hasCursor == m_hasResizeCursor && (!hasCursor || shape == m_resizeCursor)) {
        return;
    }
    m_hasResizeCursor = hasCursor;
    m_resizeCursor = shape;
    if (!hasCursor) {
        unsetCursor();
    } else {
        setCursor(shape);
    }
}

bool DashboardWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->buttons() == Qt::NoButton) {
            bool hasC = false;
            const auto shape = cursorForEdges(edgesAt(me->position().toPoint()), hasC);
            setResizeCursor(shape, hasC);
        }
    } else if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            const Qt::Edges edges = edgesAt(me->position().toPoint());
            if (edges && windowHandle() && windowHandle()->startSystemResize(edges)) {
                return true;
            }
        }
    } else if (event->type() == QEvent::Leave) {
        setResizeCursor(Qt::ArrowCursor, false);
    }
    return QMainWindow::eventFilter(watched, event);
}

}  // namespace zenith
