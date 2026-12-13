#pragma once

#include "metrics.h"
#include "widgets.h"

#include <QAction>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVariantAnimation>
#include <QWidget>
#include <deque>
#include <optional>
#include <unordered_map>

namespace zenith {

class SummaryMetric : public QWidget {
    Q_OBJECT
public:
    SummaryMetric(const QString& role, const QString& caption, QWidget* parent = nullptr);
    void setValue(std::optional<double> value);
    void setCustomColor(const QColor& color);

private:
    MiniRing* m_ring = nullptr;
    QLabel* m_value = nullptr;
};

class HudTile : public QWidget {
    Q_OBJECT
public:
    HudTile(const QString& title, const QString& role, QWidget* parent = nullptr);
    void set(const QString& value, const QString& detail, std::optional<double> level = std::nullopt);
    void setBarColor(const QColor& color);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QLabel* m_value = nullptr;
    ElidedLabel* m_detail = nullptr;
    CapsuleBar* m_bar = nullptr;
};

class HudWindow : public QWidget {
    Q_OBJECT
public:
    static constexpr int kWidthWithBattery = 600;
    static constexpr int kWidthNoBattery = 520;
    static constexpr int kCollapsedHeight = 42;
    static constexpr int kExpandedHeight = 350;
    static constexpr double kRadius = 16.0;

    explicit HudWindow(QWidget* parent = nullptr);

    void setSnapshot(const MetricSnapshot& snapshot);
    void applyTheme();
    void setExpanded(bool expanded, bool animate = true);
    void reposition();

signals:
    void activated();
    void visibilityChanged(bool visible);

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    bool m_expanded = false;
    std::optional<MetricSnapshot> m_latest;

    QTimer* m_expandTimer = nullptr;
    QTimer* m_collapseTimer = nullptr;
    QVariantAnimation* m_animation = nullptr;

    SummaryMetric* m_cpu = nullptr;
    SummaryMetric* m_gpu = nullptr;
    SummaryMetric* m_ram = nullptr;
    SummaryMetric* m_batterySummary = nullptr;
    QLabel* m_net = nullptr;

    QWidget* m_detailContainer = nullptr;
    std::unordered_map<QString, HudTile*> m_tiles;

    void renderNetwork(const MetricSnapshot& s);
    void animateHeight(int h);
};

class TrayController : public QObject {
    Q_OBJECT
public:
    static constexpr int kExtensionPollMs = 3000;
    static constexpr double kExtensionGraceSeconds = 12.0;

    explicit TrayController(HudWindow* hud, QObject* parent = nullptr);
    void start();
    void setSnapshot(const MetricSnapshot& snapshot);
    void hideTray();

signals:
    void showDashboard();
    void showBatteryPage();
    void quitRequested();

private:
    HudWindow* m_hud = nullptr;
    QSettings m_settings;
    QSystemTrayIcon* m_tray = nullptr;
    QMenu* m_menu = nullptr;
    QAction* m_hudAction = nullptr;
    QAction* m_autostartAction = nullptr;
    QTimer* m_extensionTimer = nullptr;

    std::optional<bool> m_extensionActive;
    double m_extensionSeen = -1e18;
    std::array<int, 3> m_iconLevels{0, -1, 0};
    bool m_hasLevels = false;
    std::unordered_map<QString, QIcon> m_iconCache;
    std::deque<QString> m_cacheOrder;

    void pollExtension();
    void syncPresence();
    void toggleHud(bool enabled);
    void toggleAutostart(bool enabled);
    QIcon iconForLevels(const std::array<int, 3>& levels);
    static int levelBucket(double value);
};

}  // namespace zenith
