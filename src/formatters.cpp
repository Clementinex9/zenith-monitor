#include "formatters.h"

#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <array>
#include <cmath>

namespace zenith::fmt {

double clamp(double value, double lower, double upper) {
    if (!std::isfinite(value)) {
        return lower;
    }
    return std::max(lower, std::min(upper, value));
}

QString formatPercent(std::optional<double> value, int digits) {
    if (!value.has_value() || !std::isfinite(*value)) {
        return QStringLiteral("--");
    }
    return QStringLiteral("%1%").arg(clamp(*value), 0, 'f', digits);
}

QString formatBytes(std::optional<uint64_t> value, int digits) {
    if (!value.has_value()) {
        return QStringLiteral("--");
    }
    static constexpr std::array<const char*, 6> kUnits = {
        "B", "KiB", "MiB", "GiB", "TiB", "PiB"
    };
    double amount = static_cast<double>(*value);
    size_t index = 0;
    while (amount >= 1024.0 && index + 1 < kUnits.size()) {
        amount /= 1024.0;
        ++index;
    }
    const int precision = (index == 0) ? 0 : digits;
    return QStringLiteral("%1 %2")
        .arg(amount, 0, 'f', precision)
        .arg(QLatin1String(kUnits[index]));
}

QString formatRate(std::optional<double> value) {
    if (!value.has_value() || !std::isfinite(*value)) {
        return QStringLiteral("--");
    }
    const double clamped = std::max(0.0, *value);
    static constexpr std::array<const char*, 6> kUnits = {
        "B", "KiB", "MiB", "GiB", "TiB", "PiB"
    };
    double amount = clamped;
    size_t index = 0;
    while (amount >= 1024.0 && index + 1 < kUnits.size()) {
        amount /= 1024.0;
        ++index;
    }
    const int precision = (index == 0) ? 0 : 1;
    return QStringLiteral("%1 %2/s")
        .arg(amount, 0, 'f', precision)
        .arg(QLatin1String(kUnits[index]));
}

QString formatRateAxis(double value) {
    QString formatted = formatRate(value);
    const int space = formatted.indexOf(QLatin1Char(' '));
    if (space <= 0) {
        return formatted;
    }
    QString number = formatted.left(space);
    if (number.endsWith(QStringLiteral(".0"))) {
        number.chop(2);
    }
    return number + formatted.mid(space);
}

QString formatRateCompact(std::optional<double> value) {
    if (!value.has_value() || !std::isfinite(*value)) {
        return QStringLiteral("--");
    }
    double amount = std::max(0.0, *value);
    static constexpr std::array<const char*, 5> kUnits = {"B", "K", "M", "G", "T"};
    size_t index = 0;
    while (amount >= 1024.0 && index + 1 < kUnits.size()) {
        amount /= 1024.0;
        ++index;
    }
    const int precision = (index == 0 || amount >= 100.0) ? 0 : 1;
    return QStringLiteral("%1%2/s")
        .arg(amount, 0, 'f', precision)
        .arg(QLatin1String(kUnits[index]));
}

QString formatTemperature(std::optional<double> value) {
    if (!value.has_value() || !std::isfinite(*value)) {
        return QStringLiteral("--");
    }
    return QStringLiteral("%1°C").arg(qRound(*value));
}

QString formatFrequency(std::optional<double> mhz) {
    if (!mhz.has_value() || !std::isfinite(*mhz) || *mhz <= 0.0) {
        return QStringLiteral("--");
    }
    if (*mhz >= 1000.0) {
        return QStringLiteral("%1 GHz").arg(*mhz / 1000.0, 0, 'f', 2);
    }
    return QStringLiteral("%1 MHz").arg(qRound(*mhz));
}

QString formatWatts(std::optional<double> watts, bool signedPrefix, bool charging) {
    if (!watts.has_value() || !std::isfinite(*watts)) {
        return QStringLiteral("--");
    }
    const double mag = std::abs(*watts);
    QString prefix;
    if (signedPrefix && mag >= 0.05) {
        prefix = charging ? QStringLiteral("+") : QStringLiteral("-");
    }
    return QStringLiteral("%1%2 W").arg(prefix).arg(mag, 0, 'f', 1);
}

QString formatEnergyWh(std::optional<double> wh) {
    if (!wh.has_value() || !std::isfinite(*wh)) {
        return QStringLiteral("--");
    }
    return QStringLiteral("%1 Wh").arg(*wh, 0, 'f', 1);
}

QString formatVoltage(std::optional<double> volts) {
    if (!volts.has_value() || !std::isfinite(*volts)) {
        return QStringLiteral("--");
    }
    return QStringLiteral("%1 V").arg(*volts, 0, 'f', 2);
}

QString formatCurrent(std::optional<double> amps) {
    if (!amps.has_value() || !std::isfinite(*amps)) {
        return QStringLiteral("--");
    }
    return QStringLiteral("%1 A").arg(*amps, 0, 'f', 2);
}

QString formatDuration(double seconds) {
    const int64_t total = std::max<int64_t>(0, static_cast<int64_t>(seconds));
    const int64_t days = total / 86400;
    const int64_t hours = (total % 86400) / 3600;
    const int64_t minutes = (total % 3600) / 60;
    if (days > 0) {
        return QStringLiteral("%1天 %2小时").arg(days).arg(hours);
    }
    if (hours > 0) {
        return QStringLiteral("%1小时 %2分钟").arg(hours).arg(minutes);
    }
    return QStringLiteral("%1分钟").arg(minutes);
}

QString formatEta(std::optional<int64_t> seconds) {
    if (!seconds.has_value() || *seconds <= 0) {
        return QStringLiteral("--");
    }
    const int64_t total = *seconds;
    if (total < 60) {
        return QStringLiteral("< 1分钟");
    }
    const int64_t hours = total / 3600;
    const int64_t minutes = (total % 3600) / 60;
    if (hours > 0) {
        return QStringLiteral("%1小时 %2分钟").arg(hours).arg(minutes);
    }
    return QStringLiteral("%1分钟").arg(minutes);
}

QString cpuModelName(const QString& raw) {
    QString text = raw;
    text.replace(QStringLiteral("(R)"), QString());
    text.replace(QStringLiteral("(TM)"), QString());
    text.replace(QStringLiteral("(tm)"), QString());
    const int atIdx = text.indexOf(QStringLiteral(" @ "));
    if (atIdx >= 0) {
        text = text.left(atIdx);
    }
    text.replace(QStringLiteral(" with Radeon Graphics"), QString());
    text.replace(QStringLiteral(" with Radeon Vega Graphics"), QString());
    text.replace(QStringLiteral(" CPU"), QString());
    const QStringList tokens = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QStringList kept;
    kept.reserve(tokens.size());
    for (const QString& token : tokens) {
        if (token.compare(QStringLiteral("processor"), Qt::CaseInsensitive) != 0) {
            kept.append(token);
        }
    }
    return kept.join(QLatin1Char(' '));
}

QString chargeModeLabel(const QString& mode) {
    if (mode.isEmpty()) {
        return QStringLiteral("--");
    }
    const QString lower = mode.toLower();
    if (lower == QStringLiteral("fast")) {
        return QStringLiteral("快充");
    }
    if (lower == QStringLiteral("standard")) {
        return QStringLiteral("标准");
    }
    if (lower == QStringLiteral("long_life") || lower == QStringLiteral("conservation")) {
        return QStringLiteral("养护模式");
    }
    if (lower == QStringLiteral("adaptive")) {
        return QStringLiteral("自适应");
    }
    return mode;
}

QString platformProfileLabel(const QString& profile) {
    const QString lower = profile.trimmed().toLower();
    if (lower == QStringLiteral("low-power") || lower == QStringLiteral("quiet")) {
        return QStringLiteral("低电量");
    }
    if (lower == QStringLiteral("balanced") || lower == QStringLiteral("balanced-performance")) {
        return QStringLiteral("平衡");
    }
    if (lower == QStringLiteral("performance")) {
        return QStringLiteral("高性能");
    }
    return profile.isEmpty() ? QStringLiteral("--") : profile;
}

QString batteryStatusLabel(const QString& status, bool acOnline) {
    if (status == QStringLiteral("Charging")) {
        return QStringLiteral("正在充电");
    }
    if (status == QStringLiteral("Discharging")) {
        return QStringLiteral("电池供电");
    }
    if (status == QStringLiteral("Full")) {
        return QStringLiteral("已充满");
    }
    if (status == QStringLiteral("Not charging")) {
        return acOnline ? QStringLiteral("电源供电 · 已停止充电") : QStringLiteral("未充电");
    }
    return acOnline ? QStringLiteral("交流电源供电") : QStringLiteral("未知");
}

}  // namespace zenith::fmt
