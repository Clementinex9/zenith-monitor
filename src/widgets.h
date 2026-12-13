#pragma once

#include "icons.h"
#include "theme.h"

#include <QAbstractButton>
#include <QColor>
#include <QFrame>
#include <QLabel>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVariantAnimation>
#include <QVector>
#include <QWidget>
#include <deque>
#include <functional>
#include <optional>
#include <unordered_map>

class QGridLayout;

namespace zenith {

inline constexpr int kChartSeconds = 60;
inline constexpr int kPowerHistoryPoints = 300;

QLabel* makeLabel(
    const QString& text = QString(),
    int size = 13,
    QFont::Weight weight = QFont::Normal,
    const QString& tone = QString(),
    bool tabular = false,
    bool display = false);

void setTextIfChanged(QLabel* label, const QString& text);
QPainterPath smoothPath(const QVector<QPointF>& points, double top, double bottom);
double niceCeiling(double value);
double nicePowerCeiling(double value);

class Hairline : public QWidget {
    Q_OBJECT
public:
    explicit Hairline(QWidget* parent = nullptr);
protected:
    void paintEvent(QPaintEvent* event) override;
};

class Card : public QFrame {
    Q_OBJECT
public:
    static constexpr double kRadius = 16.0;
    explicit Card(QWidget* parent = nullptr);

    void setClickable(bool clickable);
    [[nodiscard]] bool isClickable() const { return m_clickable; }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    bool m_clickable = false;
    bool m_hovered = false;
    bool m_pressed = false;
};

class Dot : public QWidget {
    Q_OBJECT
public:
    explicit Dot(const QString& role, double diameter = 8.0, QWidget* parent = nullptr);
    void setRole(const QString& role);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_role;
    double m_diameter = 8.0;
};

class GlyphBadge : public QWidget {
    Q_OBJECT
public:
    explicit GlyphBadge(icons::IconKind kind, const QString& role, int side = 24, QWidget* parent = nullptr);
    void setKind(icons::IconKind kind);
    void setRole(const QString& role);
    void setCustomColor(const QColor& color);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    icons::IconKind m_kind;
    QString m_role;
    std::optional<QColor> m_customColor;
};

class IconView : public QWidget {
    Q_OBJECT
public:
    explicit IconView(int side, QWidget* parent = nullptr);
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    QIcon m_icon;
};

class ElidedLabel : public QWidget {
    Q_OBJECT
public:
    explicit ElidedLabel(
        int size = 11,
        QFont::Weight weight = QFont::Normal,
        const QString& tone = QStringLiteral("tertiary"),
        Qt::Alignment align = Qt::AlignRight,
        QWidget* parent = nullptr);

    [[nodiscard]] QString text() const { return m_text; }
    void setText(const QString& text);
    void setTone(const QString& tone);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_text;
    QString m_tone;
    Qt::Alignment m_align;
};

class SegmentedControl : public QWidget {
    Q_OBJECT
public:
    explicit SegmentedControl(const QStringList& items, QWidget* parent = nullptr);

    [[nodiscard]] int currentIndex() const { return m_index; }
    [[nodiscard]] QStringList items() const { return m_items; }
    void setCurrentIndex(int index, bool animate = true);
    void setSilentIndex(int index, bool animate = true);
    void setItems(const QStringList& items);

    [[nodiscard]] QSize sizeHint() const override;

signals:
    void currentIndexChanged(int index);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QStringList m_items;
    int m_index = 0;
    int m_hoverIndex = -1;
    double m_thumbPos = 0.0;
    QVariantAnimation* m_anim = nullptr;

    [[nodiscard]] int indexAt(const QPointF& pos) const;
};

class AppleSwitch : public QAbstractButton {
    Q_OBJECT
public:
    explicit AppleSwitch(QWidget* parent = nullptr);
    void setCheckedSilent(bool checked, bool animate = true);
    [[nodiscard]] bool isSwitchOn() const { return m_checked; }

signals:
    void toggledByUser(bool checked);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    bool m_checked = false;
    double m_pos = 0.0;
    QVariantAnimation* m_anim = nullptr;
};

class AppearanceToggle : public QAbstractButton {
    Q_OBJECT
public:
    explicit AppearanceToggle(QWidget* parent = nullptr);
    void syncTooltip();

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    bool m_hovered = false;
};

class BatteryPillButton : public QAbstractButton {
    Q_OBJECT
public:
    explicit BatteryPillButton(QWidget* parent = nullptr);
    void setBatteryState(bool present, std::optional<double> percent, bool charging, bool acOnline);

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    std::optional<double> m_percent;
    bool m_charging = false;
    bool m_acOnline = false;
    bool m_hovered = false;
};

class RingGauge : public QWidget {
    Q_OBJECT
public:
    explicit RingGauge(const QString& role, int diameter = 92, QWidget* parent = nullptr);
    void setValue(std::optional<double> value, const QString& caption);
    void setCustomAccent(const QColor& startColor, const QColor& endColor);
    void clearCustomAccent();
    void setUseLoadThresholds(bool useThresholds);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_role;
    std::optional<double> m_value;
    double m_shown = 0.0;
    QString m_caption;
    bool m_useLoadThresholds = true;
    std::optional<QColor> m_customStart;
    std::optional<QColor> m_customEnd;
    QVariantAnimation* m_animation = nullptr;
};

class TimeSeriesChart : public QWidget {
    Q_OBJECT
public:
    explicit TimeSeriesChart(int seriesCount, int maxPoints = kChartSeconds, QWidget* parent = nullptr);

    void push(const QVector<double>& values);

protected:
    std::vector<std::deque<double>> m_series;
    int m_maxPoints = kChartSeconds;
    double m_shift = 0.0;
    int m_hoverIndex = -1;
    QPointF m_hoverPos;

    [[nodiscard]] QVector<QPointF> pointsFor(const std::deque<double>& values, const QRectF& rect, double ceiling) const;
    void drawSeries(QPainter& painter, const std::deque<double>& values, const QRectF& rect, double ceiling, const QColor& color, int fillAlpha) const;
    void drawHoverCallout(QPainter& painter, const QRectF& rect, const QPointF& anchor, const QColor& dotColor, const QString& label) const;
    [[nodiscard]] int nearestIndexAtX(double x, const QRectF& rect, int count) const;

    virtual QRectF plotRect() const = 0;
    virtual QString hoverLabelForIndex(int index) const;
    virtual QColor hoverColor() const;
    virtual double hoverCeiling() const;

    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QVariantAnimation* m_slide = nullptr;
};

class Sparkline : public TimeSeriesChart {
    Q_OBJECT
public:
    explicit Sparkline(const QString& role, QWidget* parent = nullptr);
    void addValue(std::optional<double> value);
    void setCustomColor(const QColor& color);
    void setCeiling(double ceiling);
    void setUnitSuffix(const QString& suffix);

protected:
    void paintEvent(QPaintEvent* event) override;
    QRectF plotRect() const override;
    QString hoverLabelForIndex(int index) const override;
    QColor hoverColor() const override;
    double hoverCeiling() const override { return m_ceiling; }

private:
    QString m_role;
    std::optional<QColor> m_customColor;
    double m_ceiling = 100.0;
    QString m_unitSuffix = QStringLiteral("%");
};

class NetworkChart : public TimeSeriesChart {
    Q_OBJECT
public:
    explicit NetworkChart(QWidget* parent = nullptr);
    void pushRates(double rx, double tx);
    [[nodiscard]] double peak() const;

protected:
    void paintEvent(QPaintEvent* event) override;
    QRectF plotRect() const override;
    QString hoverLabelForIndex(int index) const override;
    QColor hoverColor() const override;
    double hoverCeiling() const override { return currentCeiling(); }

private:
    double m_ceilingFrom = 32768.0;
    double m_ceilingTo = 32768.0;

    [[nodiscard]] double currentCeiling() const;
};

class PowerChart : public TimeSeriesChart {
    Q_OBJECT
public:
    explicit PowerChart(QWidget* parent = nullptr);
    void pushWatts(double watts, bool charging);
    [[nodiscard]] double peakWatts() const;
    [[nodiscard]] double avgWatts() const;
    [[nodiscard]] double minWatts() const;

protected:
    void paintEvent(QPaintEvent* event) override;
    QRectF plotRect() const override;
    QString hoverLabelForIndex(int index) const override;
    QColor hoverColor() const override;
    double hoverCeiling() const override { return currentCeiling(); }

private:
    double m_ceilingFrom = 15.0;
    double m_ceilingTo = 15.0;
    bool m_charging = false;

    [[nodiscard]] double currentCeiling() const;
};

class CapsuleBar : public QWidget {
    Q_OBJECT
public:
    explicit CapsuleBar(const QString& role, int height = 6, QWidget* parent = nullptr);
    void setValue(std::optional<double> value);
    void setCustomColor(const QColor& color);
    void setUseLoadThresholds(bool useThresholds);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_role;
    double m_value = 0.0;
    bool m_useThresholds = true;
    std::optional<QColor> m_customColor;
};

class BatteryLevelBar : public QWidget {
    Q_OBJECT
public:
    explicit BatteryLevelBar(QWidget* parent = nullptr);
    void setState(std::optional<double> percent, bool charging, bool acOnline);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::optional<double> m_percent;
    double m_shown = 0.0;
    bool m_charging = false;
    bool m_acOnline = false;
    QVariantAnimation* m_anim = nullptr;
};

class CoreBars : public QWidget {
    Q_OBJECT
public:
    static constexpr double kGap = 6.0;
    static constexpr double kRowGap = 10.0;
    static constexpr double kLabelHeight = 15.0;
    static constexpr double kMinBarWidth = 8.0;
    static constexpr double kMaxBarWidth = 22.0;
    static constexpr int kMinRowHeight = 72;

    explicit CoreBars(QWidget* parent = nullptr);
    void setValues(const QVector<double>& values);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool event(QEvent* event) override;

private:
    QVector<double> m_from;
    QVector<double> m_to;
    double m_progress = 1.0;
    QVariantAnimation* m_animation = nullptr;

    [[nodiscard]] QVector<double> currentValues() const;
    [[nodiscard]] int columnsFor(double width) const;
    [[nodiscard]] int rowsFor(double width) const;
    void updateMinimumHeight();
    [[nodiscard]] QVector<QRectF> tracks() const;
};

class StatList : public QWidget {
    Q_OBJECT
public:
    explicit StatList(const QStringList& keys, QWidget* parent = nullptr);
    void set(const QString& key, const QString& text);
    [[nodiscard]] QString value(const QString& key) const;

private:
    std::unordered_map<QString, QLabel*> m_values;
};

class StatusChip : public QWidget {
    Q_OBJECT
public:
    explicit StatusChip(QWidget* parent = nullptr);
    void setState(const QString& text, const QString& role);
    [[nodiscard]] QString text() const { return m_text; }
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_text;
    QString m_role = QStringLiteral("tertiary");
};

class MiniRing : public QWidget {
    Q_OBJECT
public:
    explicit MiniRing(const QString& role, int diameter = 14, QWidget* parent = nullptr);
    void setValue(std::optional<double> value);
    void setCustomColor(const QColor& color);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_role;
    std::optional<double> m_value;
    std::optional<QColor> m_customColor;
};

}  // namespace zenith
