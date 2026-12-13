#pragma once

#include "battery.h"

#include <QMetaType>
#include <QString>
#include <QVector>
#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace zenith {

struct MemoryMetrics {
    double percent = 0.0;
    uint64_t used = 0;
    uint64_t total = 0;
    uint64_t available = 0;
    uint64_t cached = 0;
};

struct SwapMetrics {
    double percent = 0.0;
    uint64_t used = 0;
    uint64_t total = 0;
};

struct NetworkMetrics {
    QString interface;
    double rx_rate = 0.0;
    double tx_rate = 0.0;
    uint64_t rx_total = 0;
    uint64_t tx_total = 0;
    bool is_up = false;
};

struct GpuMetrics {
    QString key;
    QString name;
    QString vendor;
    std::optional<double> percent;
    std::optional<uint64_t> memory_used;
    std::optional<uint64_t> memory_total;
    std::optional<double> temperature;
    std::optional<double> power_watts;
    std::optional<double> fan_percent;
};

struct ProcessMetrics {
    int pid = 0;
    QString name;
    double cpu_percent = 0.0;
    double memory_percent = 0.0;
    uint64_t memory_bytes = 0;
};

struct MetricSnapshot {
    double sampled_at = 0.0;
    double monotonic_at = 0.0;
    QString hostname;
    QString kernel;
    double uptime = 0.0;

    double cpu_percent = 0.0;
    QVector<double> cpu_per_core;
    std::optional<double> cpu_frequency_mhz;
    std::optional<double> cpu_temperature;
    std::array<double, 3> load_average{0.0, 0.0, 0.0};

    MemoryMetrics memory;
    SwapMetrics swap;
    NetworkMetrics network;
    BatteryMetrics battery;
    QVector<GpuMetrics> gpus;
    QVector<ProcessMetrics> processes;

    [[nodiscard]] std::optional<GpuMetrics> primaryGpu() const {
        if (gpus.isEmpty()) {
            return std::nullopt;
        }
        return gpus.first();
    }
};

QString cpuModelString();
std::optional<QString> pciDeviceName(uint32_t vendorId, uint32_t deviceId);

// Exposed for unit testing /proc/<pid>/stat parsing with parentheses & spaces
struct ParsedProcStat {
    int pid = 0;
    QString comm;
    uint64_t cpuTicks = 0;
    uint64_t rssPages = 0;
};
std::optional<ParsedProcStat> parseProcStatLine(const QByteArray& content);

class NvidiaCollector {
public:
    NvidiaCollector();
    ~NvidiaCollector();

    QVector<GpuMetrics> sample();
    void close();

private:
    struct Impl;
    Impl* m_impl = nullptr;
};

class DrmCollector {
public:
    QVector<GpuMetrics> sample(bool skipNvidia);
};

class NetworkCollector {
public:
    NetworkMetrics sample(double monotonicNow);

private:
    struct PrevSample {
        double timestamp = 0.0;
        uint64_t rx = 0;
        uint64_t tx = 0;
    };
    std::unordered_map<std::string, PrevSample> m_previous;
};

class MetricsSampler {
public:
    explicit MetricsSampler(bool enableDBus = true);
    ~MetricsSampler();

    MetricSnapshot sample();
    void close();

private:
    struct CpuTimes {
        uint64_t total = 0;
        uint64_t idle = 0;
    };
    struct ProcPrev {
        uint64_t cpuTicks = 0;
    };

    CpuTimes m_prevTotalCpu;
    std::vector<CpuTimes> m_prevCoreCpu;

    double m_lastProcMonotonic = 0.0;
    std::unordered_map<int, ProcPrev> m_prevProcs;
    QVector<ProcessMetrics> m_cachedProcesses;
    int m_processTick = 0;

    NetworkCollector m_network;
    NvidiaCollector m_nvidia;
    DrmCollector m_drm;
    BatteryCollector m_battery;

    void sampleCpu(double& outPercent, QVector<double>& outCores);
    QVector<ProcessMetrics> sampleProcesses(double monotonicNow, uint64_t memTotalBytes);
};

QByteArray snapshotToJson(const MetricSnapshot& snapshot, bool compact = false);

}  // namespace zenith

Q_DECLARE_METATYPE(zenith::MetricSnapshot)
