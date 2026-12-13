#include "icons.h"
#include "formatters.h"
#include "theme.h"

#include <QPainterPath>
#include <QPen>
#include <algorithm>
#include <cmath>

namespace zenith::icons {

namespace {

void setStroke(QPainter& p, const QColor& color, double width) {
    QPen pen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
}

}  // namespace

void drawIcon(QPainter& painter, const QRectF& rect, IconKind kind, const QColor& color, double strokeWidth) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const double s = std::min(rect.width(), rect.height());
    const double cx = rect.center().x();
    const double cy = rect.center().y();
    const double r = s * 0.42;

    auto pt = [&](double nx, double ny) {
        return QPointF(cx + nx * r, cy + ny * r);
    };

    switch (kind) {
        case IconKind::Cpu: {
            setStroke(painter, color, strokeWidth);
            const QRectF body(cx - r * 0.62, cy - r * 0.62, r * 1.24, r * 1.24);
            painter.drawRoundedRect(body, r * 0.22, r * 0.22);
            const QRectF die(cx - r * 0.26, cy - r * 0.26, r * 0.52, r * 0.52);
            painter.setBrush(theme::withAlpha(color, 45));
            painter.drawRoundedRect(die, r * 0.08, r * 0.08);
            painter.setBrush(Qt::NoBrush);
            for (double off : {-0.32, 0.0, 0.32}) {
                painter.drawLine(pt(off, -0.64), pt(off, -0.92));
                painter.drawLine(pt(off, 0.64), pt(off, 0.92));
                painter.drawLine(pt(-0.64, off), pt(-0.92, off));
                painter.drawLine(pt(0.64, off), pt(0.92, off));
            }
            break;
        }
        case IconKind::Gpu: {
            setStroke(painter, color, strokeWidth);
            const QRectF frame(cx - r * 0.85, cy - r * 0.55, r * 1.70, r * 1.10);
            painter.drawRoundedRect(frame, r * 0.22, r * 0.22);
            painter.drawEllipse(pt(-0.30, 0.0), r * 0.28, r * 0.28);
            painter.drawEllipse(pt(0.38, -0.18), r * 0.14, r * 0.14);
            painter.drawLine(pt(0.24, 0.22), pt(0.54, 0.22));
            break;
        }
        case IconKind::Memory: {
            setStroke(painter, color, strokeWidth);
            const QRectF chip(cx - r * 0.86, cy - r * 0.48, r * 1.72, r * 0.86);
            painter.drawRoundedRect(chip, r * 0.18, r * 0.18);
            for (double x : {-0.45, 0.0, 0.45}) {
                painter.drawRect(QRectF(cx + (x - 0.12) * r, cy - r * 0.22, r * 0.24, r * 0.34));
                painter.drawLine(pt(x, 0.38), pt(x, 0.72));
            }
            break;
        }
        case IconKind::Battery: {
            drawBatteryGlyph(painter, rect, 72.0, false, false, color, color);
            break;
        }
        case IconKind::Bolt: {
            QPainterPath path;
            path.moveTo(pt(0.14, -0.92));
            path.lineTo(pt(-0.46, 0.06));
            path.lineTo(pt(0.02, 0.06));
            path.lineTo(pt(-0.14, 0.92));
            path.lineTo(pt(0.48, -0.08));
            path.lineTo(pt(-0.02, -0.08));
            path.closeSubpath();
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawPath(path);
            break;
        }
        case IconKind::Plug: {
            setStroke(painter, color, strokeWidth);
            painter.drawLine(pt(-0.28, -0.78), pt(-0.28, -0.32));
            painter.drawLine(pt(0.28, -0.78), pt(0.28, -0.32));
            QPainterPath body;
            body.moveTo(pt(-0.56, -0.32));
            body.lineTo(pt(0.56, -0.32));
            body.lineTo(pt(0.56, 0.04));
            body.quadTo(pt(0.56, 0.48), pt(0.0, 0.52));
            body.quadTo(pt(-0.56, 0.48), pt(-0.56, 0.04));
            body.closeSubpath();
            painter.drawPath(body);
            painter.drawLine(pt(0.0, 0.52), pt(0.0, 0.90));
            break;
        }
        case IconKind::Network: {
            setStroke(painter, color, strokeWidth);
            painter.drawLine(pt(-0.34, 0.55), pt(-0.34, -0.60));
            painter.drawLine(pt(-0.34, -0.60), pt(-0.62, -0.28));
            painter.drawLine(pt(-0.34, -0.60), pt(-0.06, -0.28));
            painter.drawLine(pt(0.34, -0.55), pt(0.34, 0.60));
            painter.drawLine(pt(0.34, 0.60), pt(0.06, 0.28));
            painter.drawLine(pt(0.34, 0.60), pt(0.62, 0.28));
            break;
        }
        case IconKind::Swap: {
            setStroke(painter, color, strokeWidth);
            painter.drawLine(pt(-0.72, -0.28), pt(0.66, -0.28));
            painter.drawLine(pt(0.66, -0.28), pt(0.34, -0.56));
            painter.drawLine(pt(0.72, 0.28), pt(-0.66, 0.28));
            painter.drawLine(pt(-0.66, 0.28), pt(-0.34, 0.56));
            break;
        }
        case IconKind::Cores: {
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            const double box = r * 0.42;
            const double gap = r * 0.14;
            for (int row = 0; row < 2; ++row) {
                for (int col = 0; col < 2; ++col) {
                    const double x = cx - box - gap * 0.5 + col * (box + gap);
                    const double y = cy - box - gap * 0.5 + row * (box + gap);
                    painter.drawRoundedRect(QRectF(x, y, box, box), r * 0.12, r * 0.12);
                }
            }
            break;
        }
        case IconKind::Processes: {
            setStroke(painter, color, strokeWidth);
            for (double y : {-0.46, 0.0, 0.46}) {
                painter.drawLine(pt(-0.28, y), pt(0.76, y));
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            for (double y : {-0.46, 0.0, 0.46}) {
                painter.drawEllipse(pt(-0.64, y), r * 0.13, r * 0.13);
            }
            break;
        }
        case IconKind::Heart: {
            QPainterPath path;
            path.moveTo(pt(0.0, 0.78));
            path.cubicTo(pt(-0.95, 0.16), pt(-0.92, -0.68), pt(-0.38, -0.68));
            path.cubicTo(pt(-0.12, -0.68), pt(0.0, -0.44), pt(0.0, -0.44));
            path.cubicTo(pt(0.0, -0.44), pt(0.12, -0.68), pt(0.38, -0.68));
            path.cubicTo(pt(0.92, -0.68), pt(0.95, 0.16), pt(0.0, 0.78));
            setStroke(painter, color, strokeWidth);
            painter.setBrush(theme::withAlpha(color, 36));
            painter.drawPath(path);
            break;
        }
        case IconKind::Flame: {
            setStroke(painter, color, strokeWidth);
            painter.drawLine(pt(0.0, -0.78), pt(0.0, 0.36));
            painter.drawEllipse(pt(0.0, 0.54), r * 0.28, r * 0.28);
            break;
        }
        case IconKind::Sun: {
            setStroke(painter, color, strokeWidth);
            painter.drawEllipse(QPointF(cx, cy), r * 0.38, r * 0.38);
            for (int i = 0; i < 8; ++i) {
                const double ang = i * 3.14159265358979323846 / 4.0;
                const double c = std::cos(ang), sn = std::sin(ang);
                painter.drawLine(pt(c * 0.62, sn * 0.62), pt(c * 0.88, sn * 0.88));
            }
            break;
        }
        case IconKind::Moon: {
            setStroke(painter, color, strokeWidth);
            QPainterPath moon;
            moon.addEllipse(QPointF(cx, cy), r * 0.68, r * 0.68);
            QPainterPath cut;
            cut.addEllipse(QPointF(cx + r * 0.34, cy - r * 0.28), r * 0.56, r * 0.56);
            QPainterPath crescent = moon.subtracted(cut);
            painter.setBrush(theme::withAlpha(color, 30));
            painter.drawPath(crescent);
            break;
        }
        case IconKind::AutoTheme: {
            setStroke(painter, color, strokeWidth);
            painter.drawEllipse(QPointF(cx, cy), r * 0.70, r * 0.70);
            QPainterPath half;
            half.moveTo(cx, cy - r * 0.70);
            half.arcTo(QRectF(cx - r * 0.70, cy - r * 0.70, r * 1.40, r * 1.40), 90, 180);
            half.closeSubpath();
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawPath(half);
            break;
        }
        case IconKind::Mouse: {
            setStroke(painter, color, strokeWidth);
            painter.drawRoundedRect(QRectF(cx - r * 0.48, cy - r * 0.78, r * 0.96, r * 1.56), r * 0.46, r * 0.46);
            painter.drawLine(pt(0.0, -0.48), pt(0.0, -0.14));
            break;
        }
        case IconKind::Keyboard: {
            setStroke(painter, color, strokeWidth);
            painter.drawRoundedRect(QRectF(cx - r * 0.85, cy - r * 0.50, r * 1.70, r * 1.00), r * 0.20, r * 0.20);
            for (double x : {-0.45, 0.0, 0.45}) {
                painter.drawLine(pt(x - 0.1, -0.14), pt(x + 0.1, -0.14));
            }
            painter.drawLine(pt(-0.42, 0.22), pt(0.42, 0.22));
            break;
        }
        case IconKind::Headset: {
            setStroke(painter, color, strokeWidth);
            painter.drawArc(QRectF(cx - r * 0.72, cy - r * 0.72, r * 1.44, r * 1.44), 0, 180 * 16);
            painter.drawRoundedRect(QRectF(cx - r * 0.82, cy - r * 0.05, r * 0.30, r * 0.65), r * 0.14, r * 0.14);
            painter.drawRoundedRect(QRectF(cx + r * 0.52, cy - r * 0.05, r * 0.30, r * 0.65), r * 0.14, r * 0.14);
            break;
        }
        case IconKind::Device: {
            setStroke(painter, color, strokeWidth);
            painter.drawRoundedRect(QRectF(cx - r * 0.56, cy - r * 0.78, r * 1.12, r * 1.56), r * 0.22, r * 0.22);
            painter.drawLine(pt(-0.16, 0.52), pt(0.16, 0.52));
            break;
        }
        case IconKind::Search: {
            setStroke(painter, color, strokeWidth);
            painter.drawEllipse(pt(-0.16, -0.16), r * 0.52, r * 0.52);
            painter.drawLine(pt(0.24, 0.24), pt(0.76, 0.76));
            break;
        }
        case IconKind::ChevronRight: {
            setStroke(painter, color, strokeWidth);
            painter.drawLine(pt(-0.22, -0.52), pt(0.30, 0.0));
            painter.drawLine(pt(0.30, 0.0), pt(-0.22, 0.52));
            break;
        }
    }

    painter.restore();
}

void drawBatteryGlyph(
    QPainter& painter,
    const QRectF& rect,
    std::optional<double> percent,
    bool charging,
    bool acOnline,
    const QColor& shellColor,
    const QColor& fillColor) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const double h = std::min(rect.height(), rect.width() * 0.56);
    const double w = h * 1.85;
    const double nubW = std::max(1.8, h * 0.14);
    const double bodyW = w - nubW - 1.5;
    const double left = rect.center().x() - w * 0.5;
    const double top = rect.center().y() - h * 0.5;

    const QRectF body(left, top, bodyW, h);
    const double radius = h * 0.28;

    // Outer Apple-style capsule shell
    painter.setPen(QPen(theme::withAlpha(shellColor, 170), std::max(1.2, h * 0.10)));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(body, radius, radius);

    // Positive terminal nub
    const double nubH = h * 0.40;
    const QRectF nub(body.right() + 1.2, rect.center().y() - nubH * 0.5, nubW, nubH);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme::withAlpha(shellColor, 150));
    painter.drawRoundedRect(nub, nubW * 0.5, nubW * 0.5);

    // Inner fill
    if (percent.has_value()) {
        const double pad = std::max(1.8, h * 0.16);
        const QRectF inner = body.adjusted(pad, pad, -pad, -pad);
        const double pct = fmt::clamp(*percent) / 100.0;
        if (pct > 0.01) {
            const double fillW = std::max(inner.height() * 0.75, inner.width() * pct);
            const QRectF fillRect(inner.left(), inner.top(), std::min(inner.width(), fillW), inner.height());
            const double innerR = std::max(1.5, radius - pad * 0.65);
            painter.setBrush(fillColor);
            painter.drawRoundedRect(fillRect, innerR, innerR);
        }
    }

    // Crisp lightning bolt overlay when charging (or tiny plug indicator when AC online)
    if (charging || acOnline) {
        const double bcx = body.center().x();
        const double bcy = body.center().y();
        const double bs = h * 0.44;
        QPainterPath bolt;
        bolt.moveTo(bcx + bs * 0.16, bcy - bs * 0.95);
        bolt.lineTo(bcx - bs * 0.55, bcy + bs * 0.08);
        bolt.lineTo(bcx + bs * 0.04, bcy + bs * 0.08);
        bolt.lineTo(bcx - bs * 0.16, bcy + bs * 0.95);
        bolt.lineTo(bcx + bs * 0.55, bcy - bs * 0.08);
        bolt.lineTo(bcx - bs * 0.04, bcy - bs * 0.08);
        bolt.closeSubpath();

        if (charging) {
            painter.setPen(QPen(theme::palette().dark ? QColor(20, 20, 22, 180) : QColor(255, 255, 255, 210), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(theme::palette().dark ? QColor(255, 255, 255, 245) : QColor(29, 29, 31, 235));
            painter.drawPath(bolt);
        }
    }

    painter.restore();
}

}  // namespace zenith::icons
