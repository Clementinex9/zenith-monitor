#pragma once

#include <QString>
#include <cstdint>
#include <optional>

namespace zenith::fmt {

double clamp(double value, double lower = 0.0, double upper = 100.0);

QString formatPercent(std::optional<double> value, int digits = 0);
QString formatBytes(std::optional<uint64_t> value, int digits = 1);
QString formatRate(std::optional<double> value);
QString formatRateAxis(double value);
QString formatRateCompact(std::optional<double> value);

QString formatTemperature(std::optional<double> value);
QString formatFrequency(std::optional<double> mhz);
QString formatWatts(std::optional<double> watts, bool signedPrefix = false, bool charging = false);
QString formatEnergyWh(std::optional<double> wh);
QString formatVoltage(std::optional<double> volts);
QString formatCurrent(std::optional<double> amps);

QString formatDuration(double seconds);
QString formatEta(std::optional<int64_t> seconds);

QString cpuModelName(const QString& raw);
QString chargeModeLabel(const QString& mode);
QString platformProfileLabel(const QString& profile);
QString batteryStatusLabel(const QString& status, bool acOnline);

}  // namespace zenith::fmt
