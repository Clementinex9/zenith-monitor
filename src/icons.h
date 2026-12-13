#pragma once

#include <QColor>
#include <QPainter>
#include <QRectF>
#include <optional>

namespace zenith::icons {

enum class IconKind {
    Cpu,
    Gpu,
    Memory,
    Battery,
    Bolt,
    Plug,
    Network,
    Swap,
    Cores,
    Processes,
    Heart,
    Flame,
    Sun,
    Moon,
    AutoTheme,
    Mouse,
    Keyboard,
    Headset,
    Device,
    Search,
    ChevronRight,
};

void drawIcon(QPainter& painter, const QRectF& rect, IconKind kind, const QColor& color, double strokeWidth = 1.6);

void drawBatteryGlyph(
    QPainter& painter,
    const QRectF& rect,
    std::optional<double> percent,
    bool charging,
    bool acOnline,
    const QColor& shellColor,
    const QColor& fillColor);

}  // namespace zenith::icons
