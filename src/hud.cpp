#include "hud.h"
#include "formatters.h"
#include "runtime.h"
#include "theme.h"

#include <QApplication>
#include <QCursor>
#include <QEasingCurve>
#include <QFontMetricsF>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QScreen>
#include <QVBoxLayout>
#include <chrono>
#include <cmath>

namespace zenith {

namespace {

double monotonicNow() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

// --- SummaryMetric ---

SummaryMetric::SummaryMetric(const QString& role, const QString& caption, QWidget* parent)
    : QWidget(parent) {
    m_ring = new MiniRing(role, 14);
    m_value = makeLabel(QStringLiteral("--"), 12, QFont::DemiBold, QString(), true);
    const int minW = qRound(QFontMetricsF(m_value->font()).horizontalAdvance(QStringLiteral("100%"))) + 2;
    m_value->setMinimumWidth(minW);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);
    layout->addWidget(m_ring);
    layout->addWidget(makeLabel(caption, 11, QFont::DemiBold, QStringLiteral("tertiary")));
    layout->addWidget(m_value);
}

void SummaryMetric::setValue(std::optional<double> value) {
    m_ring->setValue(value);
    setTextIfChanged(m_value, fmt::formatPercent(value));
}

void SummaryMetric::setCustomColor(const QColor& color) {
    m_ring->setCustomColor(color);
}

// --- HudTile ---

HudTile::HudTile(const QString& title, const QString& role, QWidget* parent) : QWidget(parent) {
    m_value = makeLabel(QStringLiteral("--"), 13, QFont::DemiBold, QString(), true);
    m_value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_detail = new ElidedLabel(11, QFont::Normal, QStringLiteral("tertiary"), Qt::AlignLeft);
    m_detail->setText(QStringLiteral("正在采样…"));

    auto* top = new QHBoxLayout();
    top->setContentsMargins(0, 0, 0, 0);
    top->addWidget(makeLabel(title, 11, QFont::DemiBold, QStringLiteral("secondary")));
    top->addStretch(1);
    top->addWidget(m_value);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(5);
    layout->addLayout(top);
    if (!role.isEmpty()) {
        m_bar = new CapsuleBar(role, 4);
        layout->addWidget(m_bar);
    } else {
        auto* spacer = new QWidget();
        spacer->setFixedHeight(4);
        layout->addWidget(spacer);
    }
    layout->addWidget(m_detail);
}

void HudTile::set(const QString& value, const QString& detail, std::optional<double> level) {
    setTextIfChanged(m_value, value);
    m_detail->setText(detail);
    if (m_bar) {
        m_bar->setValue(level);
    }
}

void HudTile::setBarColor(const QColor& color) {
    if (m_bar) {
        m_bar->setUseLoadThresholds(false);
        m_bar->setCustomColor(color);
    }
}

void HudTile::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::palette().inset);
    painter.drawRoundedRect(QRectF(rect()), 11.0, 11.0);
}

// --- HudWindow ---

HudWindow::HudWindow(QWidget* parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setWindowFlag(Qt::WindowDoesNotAcceptFocus, true);
    setFixedWidth(kWidthWithBattery);
    setFixedHeight(kCollapsedHeight);
    setAccessibleName(QStringLiteral("Zenith Monitor 顶部摘要"));

    m_expandTimer = new QTimer(this);
    m_expandTimer->setSingleShot(true);
    m_expandTimer->setInterval(180);
    connect(m_expandTimer, &QTimer::timeout, this, [this]() { setExpanded(true); });

    m_collapseTimer = new QTimer(this);
    m_collapseTimer->setSingleShot(true);
    m_collapseTimer->setInterval(260);
    connect(m_collapseTimer, &QTimer::timeout, this, [this]() { setExpanded(false); });

    m_animation = new QVariantAnimation(this);
    m_animation->setDuration(240);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        animateHeight(qRound(v.toDouble()));
    });

    m_cpu = new SummaryMetric(QStringLiteral("cpu"), QStringLiteral("CPU"));
    m_gpu = new SummaryMetric(QStringLiteral("gpu"), QStringLiteral("GPU"));
    m_ram = new SummaryMetric(QStringLiteral("ram"), QStringLiteral("内存"));
    m_batterySummary = new SummaryMetric(QStringLiteral("battery"), QStringLiteral("电池"));
    m_net = makeLabel(QString(), 12, QFont::Medium, QString(), true);
    m_net->setTextFormat(Qt::RichText);
    m_net->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_net->setMinimumWidth(qRound(QFontMetricsF(m_net->font()).horizontalAdvance(QStringLiteral("↓ 88.8M/s   ↑ 88.8M/s"))));

    auto* summary = new QWidget();
    summary->setFixedHeight(kCollapsedHeight);
    auto* summaryLayout = new QHBoxLayout(summary);
    summaryLayout->setContentsMargins(12, 0, 14, 0);
    summaryLayout->setSpacing(11);
    summaryLayout->addWidget(new IconView(20));
    summaryLayout->addWidget(m_cpu);
    summaryLayout->addWidget(m_gpu);
    summaryLayout->addWidget(m_ram);
    summaryLayout->addWidget(m_batterySummary);
    summaryLayout->addStretch(1);
    summaryLayout->addWidget(m_net);

    m_tiles[QStringLiteral("cpu")] = new HudTile(QStringLiteral("CPU"), QStringLiteral("cpu"));
    m_tiles[QStringLiteral("gpu")] = new HudTile(QStringLiteral("GPU"), QStringLiteral("gpu"));
    m_tiles[QStringLiteral("ram")] = new HudTile(QStringLiteral("内存"), QStringLiteral("ram"));
    m_tiles[QStringLiteral("battery")] = new HudTile(QStringLiteral("电池与电源"), QStringLiteral("battery"));
    m_tiles[QStringLiteral("swap")] = new HudTile(QStringLiteral("交换空间"), QStringLiteral("swap"));
    m_tiles[QStringLiteral("net")] = new HudTile(QStringLiteral("网络"), QString());
    m_tiles[QStringLiteral("system")] = new HudTile(QStringLiteral("系统"), QString());

    auto* grid = new QGridLayout();
    grid->setSpacing(8);
    grid->addWidget(m_tiles[QStringLiteral("cpu")], 0, 0);
    grid->addWidget(m_tiles[QStringLiteral("gpu")], 0, 1);
    grid->addWidget(m_tiles[QStringLiteral("ram")], 1, 0);
    grid->addWidget(m_tiles[QStringLiteral("battery")], 1, 1);
    grid->addWidget(m_tiles[QStringLiteral("swap")], 2, 0);
    grid->addWidget(m_tiles[QStringLiteral("net")], 2, 1);
    grid->addWidget(m_tiles[QStringLiteral("system")], 3, 0, 1, 2);

    auto* header = new QHBoxLayout();
    header->addWidget(makeLabel(QStringLiteral("实时详情"), 11, QFont::DemiBold, QStringLiteral("secondary")));
    header->addStretch(1);
    header->addWidget(makeLabel(QStringLiteral("单击打开完整监控"), 11, QFont::Normal, QStringLiteral("tertiary")));

    m_detailContainer = new QWidget();
    auto* detailLayout = new QVBoxLayout(m_detailContainer);
    detailLayout->setContentsMargins(12, 10, 12, 12);
    detailLayout->setSpacing(8);
    detailLayout->addLayout(header);
    detailLayout->addLayout(grid);
    m_detailContainer->setVisible(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(summary);
    root->addWidget(m_detailContainer, 1);
}

void HudWindow::reposition() {
    QScreen* scr = QApplication::screenAt(QCursor::pos());
    if (!scr) {
        scr = QApplication::primaryScreen();
    }
    if (!scr) {
        return;
    }
    const QRect avail = scr->availableGeometry();
    move(avail.right() - width() - 12, avail.top() + 10);
}

void HudWindow::applyTheme() {
    if (m_latest.has_value()) {
        renderNetwork(*m_latest);
    }
    const auto children = findChildren<QWidget*>();
    for (QWidget* w : children) {
        w->update();
    }
    update();
}

void HudWindow::showEvent(QShowEvent* event) {
    reposition();
    emit visibilityChanged(true);
    QWidget::showEvent(event);
}

void HudWindow::hideEvent(QHideEvent* event) {
    emit visibilityChanged(false);
    QWidget::hideEvent(event);
}

void HudWindow::enterEvent(QEnterEvent* event) {
    m_collapseTimer->stop();
    m_expandTimer->start();
    QWidget::enterEvent(event);
}

void HudWindow::leaveEvent(QEvent* event) {
    m_expandTimer->stop();
    m_collapseTimer->start();
    QWidget::leaveEvent(event);
}

void HudWindow::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit activated();
    }
    QWidget::mouseReleaseEvent(event);
}

void HudWindow::setExpanded(bool expanded, bool animate) {
    if (expanded == m_expanded) {
        return;
    }
    m_expanded = expanded;
    if (expanded) {
        m_detailContainer->setVisible(true);
    }
    m_animation->stop();
    const int targetH = expanded ? kExpandedHeight : kCollapsedHeight;
    if (!animate || !isVisible()) {
        animateHeight(targetH);
    } else {
        m_animation->setStartValue(height());
        m_animation->setEndValue(targetH);
        m_animation->start();
    }
}

void HudWindow::animateHeight(int h) {
    setFixedHeight(h);
    if (!m_expanded && h <= kCollapsedHeight) {
        m_detailContainer->setVisible(false);
    }
    reposition();
}

void HudWindow::renderNetwork(const MetricSnapshot& s) {
    const auto& p = theme::palette();
    m_net->setText(QStringLiteral("<span style=\"color:%1\">↓</span> %2&nbsp;&nbsp;&nbsp;<span style=\"color:%3\">↑</span> %4")
                       .arg(p.rx.name(), fmt::formatRateCompact(s.network.rx_rate), p.tx.name(), fmt::formatRateCompact(s.network.tx_rate)));
}

void HudWindow::setSnapshot(const MetricSnapshot& s) {
    m_latest = s;
    const auto gpu = s.primaryGpu();
    const bool hasBat = s.battery.present;

    setFixedWidth(hasBat ? kWidthWithBattery : kWidthNoBattery);
    m_batterySummary->setVisible(hasBat);

    m_cpu->setValue(s.cpu_percent);
    m_gpu->setValue(gpu.has_value() ? gpu->percent : std::nullopt);
    m_ram->setValue(s.memory.percent);

    if (hasBat) {
        const bool charging = (s.battery.status == QStringLiteral("Charging"));
        m_batterySummary->setCustomColor(theme::batteryColor(s.battery.percent, charging));
        m_batterySummary->setValue(s.battery.percent);
    }

    renderNetwork(s);

    double maxCore = 0.0;
    for (double v : s.cpu_per_core) maxCore = std::max(maxCore, v);
    m_tiles[QStringLiteral("cpu")]->set(
        fmt::formatPercent(s.cpu_percent),
        QStringLiteral("%1 · %2 · 最忙 %3")
            .arg(fmt::formatFrequency(s.cpu_frequency_mhz), fmt::formatTemperature(s.cpu_temperature), fmt::formatPercent(maxCore)),
        s.cpu_percent);

    if (!gpu.has_value()) {
        m_tiles[QStringLiteral("gpu")]->set(QStringLiteral("--"), QStringLiteral("未检测到可读取的 GPU"), std::nullopt);
    } else {
        const QString memTxt = (gpu->memory_total.has_value() && *gpu->memory_total > 0)
                                   ? QStringLiteral("显存 %1 / %2").arg(fmt::formatBytes(gpu->memory_used), fmt::formatBytes(gpu->memory_total))
                                   : QStringLiteral("共享系统内存");
        m_tiles[QStringLiteral("gpu")]->set(
            fmt::formatPercent(gpu->percent),
            QStringLiteral("%1 · %2").arg(memTxt, fmt::formatTemperature(gpu->temperature)),
            gpu->percent);
    }

    m_tiles[QStringLiteral("ram")]->set(
        fmt::formatPercent(s.memory.percent),
        QStringLiteral("%1 / %2 · 可用 %3")
            .arg(fmt::formatBytes(s.memory.used), fmt::formatBytes(s.memory.total), fmt::formatBytes(s.memory.available)),
        s.memory.percent);

    if (hasBat) {
        const bool charging = (s.battery.status == QStringLiteral("Charging"));
        m_tiles[QStringLiteral("battery")]->setBarColor(theme::batteryColor(s.battery.percent, charging));
        QString bDetail = fmt::batteryStatusLabel(s.battery.status, s.battery.ac_online);
        if (s.battery.power_watts.has_value() && *s.battery.power_watts >= 0.05) {
            bDetail += QStringLiteral(" · %1").arg(fmt::formatWatts(s.battery.power_watts, true, charging));
        }
        if (s.battery.time_remaining_sec.has_value()) {
            bDetail += QStringLiteral(" · %1").arg(fmt::formatEta(s.battery.time_remaining_sec));
        }
        m_tiles[QStringLiteral("battery")]->set(fmt::formatPercent(s.battery.percent), bDetail, s.battery.percent);
    } else {
        m_tiles[QStringLiteral("battery")]->set(QStringLiteral("AC"), QStringLiteral("未检测到电池 · 交流电源"), 0.0);
    }

    if (s.swap.total > 0) {
        m_tiles[QStringLiteral("swap")]->set(
            fmt::formatPercent(s.swap.percent),
            QStringLiteral("%1 / %2").arg(fmt::formatBytes(s.swap.used), fmt::formatBytes(s.swap.total)),
            s.swap.percent);
    } else {
        m_tiles[QStringLiteral("swap")]->set(QStringLiteral("未启用"), QStringLiteral("系统没有启用交换空间"), 0.0);
    }

    m_tiles[QStringLiteral("net")]->set(
        s.network.interface,
        QStringLiteral("↓ %1 · ↑ %2").arg(fmt::formatRate(s.network.rx_rate), fmt::formatRate(s.network.tx_rate)));

    m_tiles[QStringLiteral("system")]->set(
        QStringLiteral("负载 %1 · %2").arg(s.load_average[0], 0, 'f', 2).arg(fmt::platformProfileLabel(s.battery.platform_profile)),
        QStringLiteral("已运行 %1 · 内核 %2").arg(fmt::formatDuration(s.uptime), s.kernel));
}

void HudWindow::paintEvent(QPaintEvent*) {
    const auto& p = theme::palette();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    painter.setPen(QPen(p.glassBorder, 1.0));
    painter.setBrush(p.glass);
    painter.drawRoundedRect(r, kRadius, kRadius);

    painter.save();
    painter.setPen(QPen(p.glassHighlight, 1.0));
    painter.setBrush(Qt::NoBrush);
    const QRectF inner = r.adjusted(1.0, 1.0, -1.0, -1.0);
    QPainterPath hl;
    hl.addRoundedRect(inner, kRadius - 1.0, kRadius - 1.0);
    painter.setClipRect(QRectF(inner.left(), inner.top(), inner.width(), kRadius));
    painter.drawPath(hl);
    painter.restore();

    if (m_detailContainer->isVisible()) {
        painter.fillRect(QRectF(0.0, kCollapsedHeight, width(), 1.0), p.hairline);
    }
}

// --- TrayController ---

TrayController::TrayController(HudWindow* hud, QObject* parent)
    : QObject(parent),
      m_hud(hud),
      m_settings(QStringLiteral("ZenithMonitor"), QStringLiteral("ZenithMonitor")) {
    m_tray = new QSystemTrayIcon(this);
    m_tray->setIcon(iconForLevels({0, -1, 0}));
    m_tray->setToolTip(QStringLiteral("Zenith Monitor · 正在采样"));

    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            emit showDashboard();
        }
    });

    m_menu = new QMenu();
    auto* showAction = m_menu->addAction(QStringLiteral("打开完整监控"));
    connect(showAction, &QAction::triggered, this, &TrayController::showDashboard);

    auto* batAction = m_menu->addAction(QStringLiteral("电池与电源"));
    connect(batAction, &QAction::triggered, this, &TrayController::showBatteryPage);

    m_menu->addSeparator();

    m_hudAction = m_menu->addAction(QStringLiteral("显示顶部 HUD"));
    m_hudAction->setCheckable(true);
    m_hudAction->setChecked(m_settings.value(QStringLiteral("hudVisible"), true).toBool());
    connect(m_hudAction, &QAction::toggled, this, &TrayController::toggleHud);

    m_autostartAction = m_menu->addAction(QStringLiteral("登录时自动启动"));
    m_autostartAction->setCheckable(true);
    m_autostartAction->setChecked(runtime::autostartEnabled());
    connect(m_autostartAction, &QAction::toggled, this, &TrayController::toggleAutostart);

    m_menu->addSeparator();
    auto* quitAction = m_menu->addAction(QStringLiteral("退出 Zenith Monitor"));
    connect(quitAction, &QAction::triggered, this, &TrayController::quitRequested);

    m_tray->setContextMenu(m_menu);

    m_extensionTimer = new QTimer(this);
    m_extensionTimer->setInterval(kExtensionPollMs);
    connect(m_extensionTimer, &QTimer::timeout, this, &TrayController::pollExtension);
}

void TrayController::start() {
    pollExtension();
    m_extensionTimer->start();
}

void TrayController::hideTray() {
    m_tray->hide();
}

void TrayController::pollExtension() {
    const double now = monotonicNow();
    if (runtime::shellExtensionActive()) {
        m_extensionSeen = now;
    }
    const bool active = (now - m_extensionSeen) < kExtensionGraceSeconds;
    if (!m_extensionActive.has_value() || active != *m_extensionActive) {
        m_extensionActive = active;
        syncPresence();
    }
}

void TrayController::syncPresence() {
    const bool extActive = m_extensionActive.value_or(false);
    m_tray->setVisible(!extActive);
    m_hud->setVisible(m_hudAction->isChecked() && !extActive);
}

void TrayController::toggleHud(bool enabled) {
    m_settings.setValue(QStringLiteral("hudVisible"), enabled);
    syncPresence();
}

void TrayController::toggleAutostart(bool enabled) {
    if (!runtime::setAutostart(enabled)) {
        m_autostartAction->blockSignals(true);
        m_autostartAction->setChecked(!enabled);
        m_autostartAction->blockSignals(false);
    }
}

int TrayController::levelBucket(double value) {
    return qRound(fmt::clamp(value) / 12.5);
}

void TrayController::setSnapshot(const MetricSnapshot& s) {
    const auto gpu = s.primaryGpu();
    const std::optional<double> gpuPct = gpu.has_value() ? gpu->percent : std::nullopt;
    const std::array<int, 3> levels{
        levelBucket(s.cpu_percent),
        gpuPct.has_value() ? levelBucket(*gpuPct) : -1,
        levelBucket(s.memory.percent),
    };
    if (!m_hasLevels || levels != m_iconLevels) {
        m_hasLevels = true;
        m_iconLevels = levels;
        m_tray->setIcon(iconForLevels(levels));
    }

    QString batLine;
    if (s.battery.present) {
        const bool charging = (s.battery.status == QStringLiteral("Charging"));
        batLine = QStringLiteral("\n电池 %1  %2  %3")
                      .arg(fmt::formatPercent(s.battery.percent), fmt::batteryStatusLabel(s.battery.status, s.battery.ac_online), fmt::formatWatts(s.battery.power_watts, true, charging));
    }

    m_tray->setToolTip(
        QStringLiteral("Zenith Monitor\nCPU %1%  %2\nGPU %3  内存 %4%  交换 %5%%6\n%7  ↓ %8  ↑ %9")
            .arg(qRound(s.cpu_percent))
            .arg(fmt::formatTemperature(s.cpu_temperature))
            .arg(fmt::formatPercent(gpuPct))
            .arg(qRound(s.memory.percent))
            .arg(qRound(s.swap.percent))
            .arg(batLine, s.network.interface, fmt::formatRate(s.network.rx_rate), fmt::formatRate(s.network.tx_rate)));
}

QIcon TrayController::iconForLevels(const std::array<int, 3>& levels) {
    const QString key = QStringLiteral("%1:%2:%3").arg(levels[0]).arg(levels[1]).arg(levels[2]);
    if (auto it = m_iconCache.find(key); it != m_iconCache.end()) {
        return it->second;
    }

    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);

    const QColor colors[3] = {
        QColor(QStringLiteral("#0A84FF")),
        QColor(QStringLiteral("#BF5AF2")),
        QColor(QStringLiteral("#30D158")),
    };
    for (int i = 0; i < 3; ++i) {
        const QRectF track(5.0 + i * 20.0, 6.0, 14.0, 52.0);
        painter.setBrush(QColor(150, 150, 156, 120));
        painter.drawRoundedRect(track, 5.0, 5.0);
        if (levels[static_cast<size_t>(i)] > 0) {
            const double h = std::max(10.0, track.height() * levels[static_cast<size_t>(i)] / 8.0);
            painter.setBrush(colors[i]);
            painter.drawRoundedRect(QRectF(track.left(), track.bottom() - h, track.width(), h), 5.0, 5.0);
        }
    }
    painter.end();

    QIcon icon(pixmap);
    m_iconCache[key] = icon;
    m_cacheOrder.push_back(key);
    if (m_cacheOrder.size() > 48) {
        m_iconCache.erase(m_cacheOrder.front());
        m_cacheOrder.pop_front();
    }
    return icon;
}

}  // namespace zenith
