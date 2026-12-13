#pragma once

#include "metrics.h"
#include <QString>

namespace zenith::runtime {

inline constexpr const char* kAppId = "io.github.zenithmonitor.ZenithMonitor";
inline constexpr const char* kDesktopId = "io.github.zenithmonitor.ZenithMonitor.desktop";

QString runtimeDirectory();
void writeRuntimeSnapshot(const MetricSnapshot& snapshot);
void clearRuntimeSnapshot();
bool shellExtensionActive();

QString autostartPath();
bool autostartEnabled();
bool setAutostart(bool enabled);

}  // namespace zenith::runtime
