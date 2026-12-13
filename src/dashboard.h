#pragma once

#include "metrics.h"
#include "widgets.h"

#include <QAbstractButton>
#include <QLineEdit>
#include <QMainWindow>
#include <QPixmap>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>

namespace zenith {

class WindowSurface : public QWidget {
    Q_OBJECT
public:
    explicit WindowSurface(double radius, QWidget* parent = nullptr);
    void setRadius(double radius);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    double m_radius = 16.0;
    QPixmap m_cache;
    QString m_cacheKey;

    QPixmap renderCache() const;
};

class TrafficLights;

class TrafficLightButton : public QAbstractButton {
    Q_OBJECT
public:
    enum class Kind { Close, Minimize, Zoom };
    TrafficLightButton(Kind kind, const QString& tooltip, TrafficLights* group);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Kind m_kind;
    TrafficLights* m_group;
};

class TrafficLights : public QWidget {
    Q_OBJECT
public:
    explicit TrafficLights(QWidget* parent = nullptr);
    void refresh();
    [[nodiscard]] bool isHovered() const { return m_hovered; }

signals:
    void closeClicked();
    void minimizeClicked();
    void zoomClicked();

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    bool m_hovered = false;
    QVector<TrafficLightButton*> m_buttons;
};

class UnifiedToolbar : public QWidget {
    Q_OBJECT
public:
    static constexpr int kHeight = 56;
    explicit UnifiedToolbar(QWidget* parent = nullptr);

    TrafficLights* lights = nullptr;
    QLabel* title = nullptr;
    ElidedLabel* subtitle = nullptr;
    SegmentedControl* nav = nullptr;
    BatteryPillButton* batteryPill = nullptr;
    AppearanceToggle* appearanceToggle = nullptr;
    StatusChip* status = nullptr;
    QLabel* clock = nullptr;

    void setSnapshot(const MetricSnapshot& snapshot);

signals:
    void closeRequested();
    void minimizeRequested();
    void maximizeRequested();
    void pageSelected(int index);
    void appearanceClicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
};

class MetricCard : public Card {
    Q_OBJECT
public:
    MetricCard(
        const QString& title,
        const QString& role,
        icons::IconKind iconKind,
        const QStringList& statKeys,
        QWidget* parent = nullptr);

    void setMetric(
        std::optional<double> value,
        const QString& caption,
        const QList<QPair<QString, QString>>& stats,
        const QString& subtitle);

    ElidedLabel* subtitle = nullptr;
    RingGauge* ring = nullptr;
    StatList* stats = nullptr;
    Sparkline* chart = nullptr;
};

class BatterySummaryCard : public Card {
    Q_OBJECT
public:
    explicit BatterySummaryCard(QWidget* parent = nullptr);
    void setSnapshot(const MetricSnapshot& snapshot);

private:
    GlyphBadge* m_badge = nullptr;
    StatusChip* m_chip = nullptr;
    RingGauge* m_ring = nullptr;
    QLabel* m_powerHero = nullptr;
    ElidedLabel* m_etaLabel = nullptr;
    StatList* m_stats = nullptr;
    Sparkline* m_chart = nullptr;
    double m_maxPowerSeen = 0.0;
};

class RateBlock : public QWidget {
    Q_OBJECT
public:
    RateBlock(const QString& caption, const QString& role, QWidget* parent = nullptr);
    QLabel* value = nullptr;
};

class NetworkCard : public Card {
    Q_OBJECT
public:
    explicit NetworkCard(QWidget* parent = nullptr);
    void setSnapshot(const MetricSnapshot& snapshot);

private:
    StatusChip* m_chip = nullptr;
    ElidedLabel* m_peak = nullptr;
    RateBlock* m_down = nullptr;
    RateBlock* m_up = nullptr;
    QLabel* m_total = nullptr;
    NetworkChart* m_chart = nullptr;
};

class SystemCard : public Card {
    Q_OBJECT
public:
    explicit SystemCard(QWidget* parent = nullptr);
    void setSnapshot(const MetricSnapshot& snapshot);

private:
    QLabel* m_swapValue = nullptr;
    CapsuleBar* m_swapBar = nullptr;
    QLabel* m_swapDetail = nullptr;
    StatList* m_stats = nullptr;
};

class CoresCard : public Card {
    Q_OBJECT
public:
    explicit CoresCard(QWidget* parent = nullptr);
    void setSnapshot(const MetricSnapshot& snapshot);

private:
    ElidedLabel* m_summary = nullptr;
    CoreBars* m_bars = nullptr;
};

class MiniProcessCard : public Card {
    Q_OBJECT
public:
    explicit MiniProcessCard(QWidget* parent = nullptr);
    void setSnapshot(const MetricSnapshot& snapshot);

signals:
    void viewAllRequested();

private:
    struct Row {
        QLabel* name = nullptr;
        QLabel* cpu = nullptr;
        QLabel* mem = nullptr;
        CapsuleBar* bar = nullptr;
    };
    QVector<Row> m_rows;
};

class ProcessTable : public QTableWidget {
    Q_OBJECT
public:
    static constexpr int kRowHeight = 30;
    static constexpr int kHeaderHeight = 30;
    enum class SortKey { Cpu = 0, Memory = 1, Pid = 2 };

    explicit ProcessTable(QWidget* parent = nullptr);
    void setProcesses(const QVector<ProcessMetrics>& processes);
    void setFilterText(const QString& text);
    void setSortKey(SortKey key);
    void renderRows();
    [[nodiscard]] int filteredCount() const { return m_filtered.size(); }

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    QVector<ProcessMetrics> m_all;
    QVector<ProcessMetrics> m_filtered;
    QString m_filter;
    SortKey m_sort = SortKey::Cpu;

    void applyFilterAndSort();
};

class OverviewPage : public QWidget {
    Q_OBJECT
public:
    explicit OverviewPage(QWidget* parent = nullptr);
    void setSnapshot(const MetricSnapshot& snapshot);

signals:
    void openBatteryRequested();
    void openProcessesRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    MetricCard* m_cpu = nullptr;
    MetricCard* m_gpu = nullptr;
    MetricCard* m_ram = nullptr;
    BatterySummaryCard* m_battery = nullptr;
    NetworkCard* m_network = nullptr;
    CoresCard* m_cores = nullptr;
    SystemCard* m_system = nullptr;
    MiniProcessCard* m_processes = nullptr;

    QGridLayout* m_grid = nullptr;
    QString m_breakpoint;
    QString m_cpuSubtitle;

    void reflow(const QString& breakpoint);
};

class BatteryPage : public QWidget {
    Q_OBJECT
public:
    explicit BatteryPage(QWidget* parent = nullptr);
    void setSnapshot(const MetricSnapshot& snapshot);
    void setControlBusy(bool busy, const QString& statusText = QString(), const QString& statusRole = QStringLiteral("tertiary"));
    void showControlFeedback(bool ok, bool cancelled, const QString& message);

signals:
    void chargeModeRequested(const QString& batName, const QString& mode, const QString& currentMode);
    void powerProfileRequested(const QString& profile);
    void usbChargingRequested(bool enabled);

private:
    // Hero card
    GlyphBadge* m_heroBadge = nullptr;
    StatusChip* m_acChip = nullptr;
    StatusChip* m_profileChip = nullptr;
    QLabel* m_bigPercent = nullptr;
    QLabel* m_statusText = nullptr;
    QLabel* m_powerHero = nullptr;
    QLabel* m_energySub = nullptr;
    BatteryLevelBar* m_levelBar = nullptr;

    // Power control card
    Card* m_controlCard = nullptr;
    SegmentedControl* m_chargeControl = nullptr;
    QLabel* m_chargeDesc = nullptr;
    SegmentedControl* m_profileControl = nullptr;
    QLabel* m_profileDesc = nullptr;
    QWidget* m_usbRow = nullptr;
    Hairline* m_controlDivider = nullptr;
    AppleSwitch* m_usbSwitch = nullptr;
    StatusChip* m_controlStatus = nullptr;

    QString m_currentBatName;
    QString m_currentChargeMode;
    QStringList m_chargeModeKeys;
    QStringList m_profileKeys;
    bool m_controlBusy = false;
    bool m_hasLatestSnap = false;
    MetricSnapshot m_latestSnap;

    // Power chart card
    ElidedLabel* m_powerSummary = nullptr;
    PowerChart* m_powerChart = nullptr;
    QLabel* m_minW = nullptr;
    QLabel* m_avgW = nullptr;
    QLabel* m_peakW = nullptr;

    // Health card
    RingGauge* m_healthRing = nullptr;
    StatusChip* m_healthChip = nullptr;
    StatList* m_healthStats = nullptr;

    // Hardware specs card
    StatList* m_specStats = nullptr;

    // Peripherals card
    QString m_lastPeriphSig;
    QWidget* m_periphContainer = nullptr;
    QVBoxLayout* m_periphLayout = nullptr;
    QLabel* m_periphCount = nullptr;
};

class ProcessPage : public QWidget {
    Q_OBJECT
public:
    explicit ProcessPage(QWidget* parent = nullptr);
    void setSnapshot(const MetricSnapshot& snapshot);
    void refreshTheme();

private:
    QLineEdit* m_search = nullptr;
    SegmentedControl* m_sortControl = nullptr;
    StatusChip* m_countChip = nullptr;
    ProcessTable* m_table = nullptr;
};

class DashboardWindow : public QMainWindow {
    Q_OBJECT
public:
    static constexpr double kRadius = 16.0;
    static constexpr int kResizeBand = 6;
    static constexpr int kResizeCorner = 16;

    explicit DashboardWindow(QWidget* parent = nullptr);

    void setSnapshot(const MetricSnapshot& snapshot);
    void setPowerControlBusy(bool busy, const QString& statusText = QString(), const QString& role = QStringLiteral("tertiary"));
    void showPowerControlFeedback(bool ok, bool cancelled, const QString& message);
    void applyTheme();
    void showAndActivate();
    void switchToPage(int index, bool animate = true);
    void toggleMaximized();

signals:
    void hideRequested();
    void quitRequested();
    void appearanceToggleRequested();
    void chargeModeRequested(const QString& batName, const QString& mode, const QString& currentMode);
    void powerProfileRequested(const QString& profile);
    void usbChargingRequested(bool enabled);

protected:
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    WindowSurface* m_surface = nullptr;
    UnifiedToolbar* m_toolbar = nullptr;
    QStackedWidget* m_stack = nullptr;
    OverviewPage* m_overview = nullptr;
    BatteryPage* m_batteryPage = nullptr;
    ProcessPage* m_processPage = nullptr;

    bool m_fitted = false;
    bool m_watchingHandle = false;
    Qt::CursorShape m_resizeCursor = Qt::ArrowCursor;
    bool m_hasResizeCursor = false;

    void fitToScreen();
    Qt::Edges edgesAt(const QPoint& pos) const;
    static Qt::CursorShape cursorForEdges(Qt::Edges edges, bool& hasCursor);
    void setResizeCursor(Qt::CursorShape shape, bool hasCursor);
};

}  // namespace zenith
