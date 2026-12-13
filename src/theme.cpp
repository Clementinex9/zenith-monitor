#include "theme.h"

#include <QFontDatabase>
#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

namespace zenith::theme {

namespace {

Palette makeLightPalette() {
    Palette p;
    p.name = QStringLiteral("light");
    p.dark = false;

    p.windowTop = QColor(QStringLiteral("#F5F5F7"));
    p.windowBottom = QColor(QStringLiteral("#E9E9EE"));
    p.windowBorder = QColor(0, 0, 0, 28);
    p.hairline = QColor(0, 0, 0, 18);

    p.card = QColor(255, 255, 255, 236);
    p.cardHover = QColor(255, 255, 255, 250);
    p.cardBorder = QColor(0, 0, 0, 14);
    p.cardHighlight = QColor(255, 255, 255, 235);
    p.shadow = QColor(0, 0, 0, 44);

    p.glass = QColor(250, 250, 253, 236);
    p.glassBorder = QColor(0, 0, 0, 26);
    p.glassHighlight = QColor(255, 255, 255, 215);
    p.inset = QColor(118, 118, 128, 22);
    p.segmentBg = QColor(118, 118, 128, 24);
    p.segmentActive = QColor(255, 255, 255, 255);
    p.tooltip = QColor(252, 252, 254, 246);

    p.text = QColor(QStringLiteral("#1D1D1F"));
    p.secondary = QColor(QStringLiteral("#6E6E73"));
    p.tertiary = QColor(QStringLiteral("#86868B"));
    p.track = QColor(120, 120, 128, 36);
    p.grid = QColor(60, 60, 67, 20);

    p.cpu = QColor(QStringLiteral("#007AFF"));
    p.cpuEnd = QColor(QStringLiteral("#5AC8FA"));
    p.gpu = QColor(QStringLiteral("#AF52DE"));
    p.gpuEnd = QColor(QStringLiteral("#5856D6"));
    p.ram = QColor(QStringLiteral("#00B8B0"));
    p.ramEnd = QColor(QStringLiteral("#32ADE6"));
    p.battery = QColor(QStringLiteral("#34C759"));
    p.batteryEnd = QColor(QStringLiteral("#30D158"));
    p.swap = QColor(QStringLiteral("#FF9500"));
    p.rx = QColor(QStringLiteral("#32ADE6"));
    p.tx = QColor(QStringLiteral("#5856D6"));

    p.good = QColor(QStringLiteral("#248A3D"));
    p.warning = QColor(QStringLiteral("#FF9500"));
    p.warningText = QColor(QStringLiteral("#B25000"));
    p.danger = QColor(QStringLiteral("#FF3B30"));
    return p;
}

Palette makeDarkPalette() {
    Palette p;
    p.name = QStringLiteral("dark");
    p.dark = true;

    p.windowTop = QColor(QStringLiteral("#232326"));
    p.windowBottom = QColor(QStringLiteral("#17171A"));
    p.windowBorder = QColor(255, 255, 255, 30);
    p.hairline = QColor(255, 255, 255, 18);

    p.card = QColor(44, 44, 48, 224);
    p.cardHover = QColor(52, 52, 57, 236);
    p.cardBorder = QColor(255, 255, 255, 18);
    p.cardHighlight = QColor(255, 255, 255, 26);
    p.shadow = QColor(0, 0, 0, 145);

    p.glass = QColor(34, 34, 38, 234);
    p.glassBorder = QColor(255, 255, 255, 32);
    p.glassHighlight = QColor(255, 255, 255, 22);
    p.inset = QColor(118, 118, 128, 44);
    p.segmentBg = QColor(118, 118, 128, 44);
    p.segmentActive = QColor(99, 99, 106, 195);
    p.tooltip = QColor(44, 44, 46, 246);

    p.text = QColor(QStringLiteral("#F5F5F7"));
    p.secondary = QColor(QStringLiteral("#A1A1A6"));
    p.tertiary = QColor(QStringLiteral("#84848B"));
    p.track = QColor(120, 120, 128, 78);
    p.grid = QColor(255, 255, 255, 16);

    p.cpu = QColor(QStringLiteral("#0A84FF"));
    p.cpuEnd = QColor(QStringLiteral("#64D2FF"));
    p.gpu = QColor(QStringLiteral("#BF5AF2"));
    p.gpuEnd = QColor(QStringLiteral("#7D7AFF"));
    p.ram = QColor(QStringLiteral("#40C8E0"));
    p.ramEnd = QColor(QStringLiteral("#66D4CF"));
    p.battery = QColor(QStringLiteral("#30D158"));
    p.batteryEnd = QColor(QStringLiteral("#63E686"));
    p.swap = QColor(QStringLiteral("#FF9F0A"));
    p.rx = QColor(QStringLiteral("#64D2FF"));
    p.tx = QColor(QStringLiteral("#8E8DFF"));

    p.good = QColor(QStringLiteral("#30D158"));
    p.warning = QColor(QStringLiteral("#FF9F0A"));
    p.warningText = QColor(QStringLiteral("#FFB340"));
    p.danger = QColor(QStringLiteral("#FF453A"));
    return p;
}

const Palette& lightPalette() {
    static const Palette p = makeLightPalette();
    return p;
}

const Palette& darkPalette() {
    static const Palette p = makeDarkPalette();
    return p;
}

struct ThemeState {
    AppearanceMode mode = AppearanceMode::System;
    bool loaded = false;
    bool isDark = false;
};

ThemeState& state() {
    static ThemeState s;
    if (!s.loaded) {
        s.loaded = true;
        QSettings settings(QStringLiteral("ZenithMonitor"), QStringLiteral("ZenithMonitor"));
        const int saved = settings.value(QStringLiteral("appearanceMode"), 0).toInt();
        if (saved == 1) s.mode = AppearanceMode::Light;
        else if (saved == 2) s.mode = AppearanceMode::Dark;
        else s.mode = AppearanceMode::System;

        if (s.mode == AppearanceMode::Dark) s.isDark = true;
        else if (s.mode == AppearanceMode::Light) s.isDark = false;
        else s.isDark = systemPrefersDark();
    }
    return s;
}

QString cssColor(const QColor& c) {
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(c.red())
        .arg(c.green())
        .arg(c.blue())
        .arg(c.alpha());
}

}  // namespace

const Palette& palette() {
    return state().isDark ? darkPalette() : lightPalette();
}

AppearanceMode appearanceMode() {
    return state().mode;
}

bool setAppearanceMode(AppearanceMode mode, bool persist) {
    auto& s = state();
    s.mode = mode;
    if (persist) {
        QSettings settings(QStringLiteral("ZenithMonitor"), QStringLiteral("ZenithMonitor"));
        settings.setValue(QStringLiteral("appearanceMode"), static_cast<int>(mode));
    }
    bool nextDark = s.isDark;
    if (mode == AppearanceMode::Dark) nextDark = true;
    else if (mode == AppearanceMode::Light) nextDark = false;
    else nextDark = systemPrefersDark();

    const bool changed = (nextDark != s.isDark);
    s.isDark = nextDark;
    return changed;
}

bool refreshFromSystem() {
    auto& s = state();
    if (s.mode != AppearanceMode::System) {
        return false;
    }
    const bool nextDark = systemPrefersDark();
    const bool changed = (nextDark != s.isDark);
    s.isDark = nextDark;
    return changed;
}

bool systemPrefersDark() {
    if (!QGuiApplication::instance()) {
        return false;
    }
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
}

QColor roleColor(const QString& role) {
    const Palette& p = palette();
    if (role == QStringLiteral("cpu")) return p.cpu;
    if (role == QStringLiteral("gpu")) return p.gpu;
    if (role == QStringLiteral("ram")) return p.ram;
    if (role == QStringLiteral("battery")) return p.battery;
    if (role == QStringLiteral("swap")) return p.swap;
    if (role == QStringLiteral("rx")) return p.rx;
    if (role == QStringLiteral("tx")) return p.tx;
    if (role == QStringLiteral("good")) return p.good;
    if (role == QStringLiteral("warning")) return p.warning;
    if (role == QStringLiteral("warning_text")) return p.warningText;
    if (role == QStringLiteral("danger")) return p.danger;
    if (role == QStringLiteral("secondary")) return p.secondary;
    if (role == QStringLiteral("tertiary")) return p.tertiary;
    return p.text;
}

QColor roleEndColor(const QString& role) {
    const Palette& p = palette();
    if (role == QStringLiteral("cpu")) return p.cpuEnd;
    if (role == QStringLiteral("gpu")) return p.gpuEnd;
    if (role == QStringLiteral("ram")) return p.ramEnd;
    if (role == QStringLiteral("battery")) return p.batteryEnd;
    return roleColor(role);
}

QColor withAlpha(const QColor& color, int alpha) {
    QColor out(color);
    out.setAlpha(std::max(0, std::min(255, alpha)));
    return out;
}

QColor loadColor(const QColor& accent, std::optional<double> value) {
    if (!value.has_value() || *value < 85.0) {
        return accent;
    }
    const Palette& p = palette();
    return (*value < 95.0) ? p.warning : p.danger;
}

QColor batteryColor(std::optional<double> percent, bool charging) {
    const Palette& p = palette();
    if (charging) {
        return p.battery;
    }
    if (!percent.has_value()) {
        return p.tertiary;
    }
    if (*percent <= 10.0) {
        return p.danger;
    }
    if (*percent <= 20.0) {
        return p.warning;
    }
    return p.battery;
}

QFont font(int pixelSize, QFont::Weight weight, bool tabular, bool display) {
    static const bool hasInterDisplay = QFontDatabase::families().contains(QStringLiteral("Inter Display"));
    static const bool hasInter = QFontDatabase::families().contains(QStringLiteral("Inter"));

    QFont result = QGuiApplication::font();
    if ((display || pixelSize >= 18) && hasInterDisplay) {
        result.setFamily(QStringLiteral("Inter Display"));
    } else if (hasInter) {
        result.setFamily(QStringLiteral("Inter"));
    }
    result.setPixelSize(pixelSize);
    result.setWeight(weight);
    if (tabular) {
        result.setFeature(QFont::Tag("tnum"), 1);
    }
    if (display && pixelSize >= 18) {
        result.setLetterSpacing(QFont::AbsoluteSpacing, -0.35);
    }
    return result;
}

QString stylesheet() {
    const Palette& p = palette();
    return QStringLiteral(
               "QWidget {"
               "  color: %1;"
               "}"
               "QMainWindow, QScrollArea, QScrollArea > QWidget > QWidget {"
               "  background: transparent;"
               "}"
               "QLabel[tone=\"secondary\"] {"
               "  color: %2;"
               "}"
               "QLabel[tone=\"tertiary\"] {"
               "  color: %3;"
               "}"
               "QLineEdit#AppleSearch {"
               "  background: %4;"
               "  border: 1px solid %5;"
               "  border-radius: 10px;"
               "  padding: 5px 10px 5px 28px;"
               "  color: %1;"
               "  selection-background-color: %6;"
               "}"
               "QLineEdit#AppleSearch:focus {"
               "  border: 1px solid %6;"
               "}"
               "QTableWidget {"
               "  background: transparent;"
               "  alternate-background-color: %7;"
               "  border: none;"
               "  gridline-color: transparent;"
               "  outline: 0;"
               "  selection-background-color: transparent;"
               "  selection-color: %1;"
               "}"
               "QTableWidget::item {"
               "  border: none;"
               "  padding: 0 10px;"
               "}"
               "QHeaderView {"
               "  background: transparent;"
               "}"
               "QHeaderView::section {"
               "  background: transparent;"
               "  color: %3;"
               "  border: none;"
               "  border-bottom: 1px solid %8;"
               "  padding: 0 10px;"
               "}"
               "QScrollBar:vertical {"
               "  background: transparent;"
               "  width: 9px;"
               "  margin: 4px 2px 4px 0;"
               "}"
               "QScrollBar::handle:vertical {"
               "  background: %9;"
               "  border-radius: 4px;"
               "  min-height: 32px;"
               "}"
               "QScrollBar::handle:vertical:hover {"
               "  background: %3;"
               "}"
               "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
               "  height: 0;"
               "}"
               "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
               "  background: transparent;"
               "}"
               "QMenu {"
               "  color: %1;"
               "  background: %10;"
               "  border: 1px solid %11;"
               "  border-radius: 10px;"
               "  padding: 5px;"
               "}"
               "QMenu::item {"
               "  padding: 6px 26px 6px 12px;"
               "  border-radius: 6px;"
               "}"
               "QMenu::item:selected {"
               "  color: white;"
               "  background: %6;"
               "}"
               "QMenu::item:disabled {"
               "  color: %3;"
               "}"
               "QMenu::separator {"
               "  height: 1px;"
               "  background: %8;"
               "  margin: 5px 8px;"
               "}"
               "QToolTip {"
               "  color: %1;"
               "  background: %10;"
               "  border: 1px solid %11;"
               "  border-radius: 7px;"
               "  padding: 5px 8px;"
               "}")
        .arg(
            cssColor(p.text),
            cssColor(p.secondary),
            cssColor(p.tertiary),
            cssColor(p.inset),
            cssColor(p.cardBorder),
            cssColor(p.cpu),
            cssColor(withAlpha(p.inset, p.dark ? 28 : 16)),
            cssColor(p.hairline),
            cssColor(p.track),
            cssColor(p.tooltip),
            cssColor(p.glassBorder));
}

}  // namespace zenith::theme
