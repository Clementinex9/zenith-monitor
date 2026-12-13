#pragma once

#include <QColor>
#include <QFont>
#include <QString>
#include <optional>

namespace zenith::theme {

enum class AppearanceMode {
    System = 0,
    Light = 1,
    Dark = 2,
};

struct Palette {
    QString name;
    bool dark = false;

    QColor windowTop;
    QColor windowBottom;
    QColor windowBorder;
    QColor hairline;

    QColor card;
    QColor cardHover;
    QColor cardBorder;
    QColor cardHighlight;
    QColor shadow;

    QColor glass;
    QColor glassBorder;
    QColor glassHighlight;
    QColor inset;
    QColor segmentBg;
    QColor segmentActive;
    QColor tooltip;

    QColor text;
    QColor secondary;
    QColor tertiary;
    QColor track;
    QColor grid;

    QColor cpu;
    QColor cpuEnd;
    QColor gpu;
    QColor gpuEnd;
    QColor ram;
    QColor ramEnd;
    QColor battery;
    QColor batteryEnd;
    QColor swap;
    QColor rx;
    QColor tx;

    QColor good;
    QColor warning;
    QColor warningText;
    QColor danger;
};

const Palette& palette();
AppearanceMode appearanceMode();
bool setAppearanceMode(AppearanceMode mode, bool persist = true);
bool refreshFromSystem();
bool systemPrefersDark();

QColor roleColor(const QString& role);
QColor roleEndColor(const QString& role);
QColor withAlpha(const QColor& color, int alpha);
QColor loadColor(const QColor& accent, std::optional<double> value);
QColor batteryColor(std::optional<double> percent, bool charging);

QFont font(int pixelSize, QFont::Weight weight = QFont::Normal, bool tabular = false, bool display = false);
QString stylesheet();

}  // namespace zenith::theme
