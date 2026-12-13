#include "metrics.h"
#include "formatters.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <dlfcn.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace zenith {

namespace {

std::optional<QString> readText(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return std::nullopt;
    }
    return QString::fromUtf8(file.readAll()).trimmed();
}

QByteArray readAllBytes(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

std::optional<double> readDouble(const QString& path, double scale = 1.0) {
    auto txt = readText(path);
    if (!txt.has_value()) {
        return std::nullopt;
    }
    bool ok = false;
    double val = txt->toDouble(&ok);
    if (!ok || !std::isfinite(val)) {
        return std::nullopt;
    }
    return val / scale;
}

std::optional<uint64_t> readUint64(const QString& path) {
    auto txt = readText(path);
    if (!txt.has_value()) {
        return std::nullopt;
    }
    bool ok = false;
    uint64_t val = txt->toULongLong(&ok, 0);
    return ok ? std::optional<uint64_t>(val) : std::nullopt;
}

QJsonValue optDouble(std::optional<double> v) {
    return (v.has_value() && std::isfinite(*v)) ? QJsonValue(*v) : QJsonValue(QJsonValue::Null);
}

QJsonValue optInt64(std::optional<int64_t> v) {
    return v.has_value() ? QJsonValue(static_cast<qint64>(*v)) : QJsonValue(QJsonValue::Null);
}

QJsonValue optUint64(std::optional<uint64_t> v) {
    return v.has_value() ? QJsonValue(static_cast<double>(*v)) : QJsonValue(QJsonValue::Null);
}

QJsonValue optBool(std::optional<bool> v) {
    return v.has_value() ? QJsonValue(*v) : QJsonValue(QJsonValue::Null);
}

QJsonValue optInt(std::optional<int> v) {
    return v.has_value() ? QJsonValue(*v) : QJsonValue(QJsonValue::Null);
}

double wallTimeSeconds() {
    using namespace std::chrono;
    return duration<double>(system_clock::now().time_since_epoch()).count();
}

double monotonicSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

struct StatCpuLine {
    uint64_t total = 0;
    uint64_t idle = 0;
};

bool parseCpuStatRow(const QByteArray& line, StatCpuLine& out) {
    const QList<QByteArray> parts = line.simplified().split(' ');
    if (parts.size() < 5) {
        return false;
    }
    uint64_t vals[10]{};
    const int count = std::min<int>(parts.size() - 1, 10);
    for (int i = 0; i < count; ++i) {
        bool ok = false;
        vals[i] = parts[i + 1].toULongLong(&ok);
        if (!ok) {
            vals[i] = 0;
        }
    }
    uint64_t total = 0;
    for (int i = 0; i < count; ++i) {
        total += vals[i];
    }
    // idle (index 3) + iowait (index 4)
    const uint64_t idle = vals[3] + (count > 4 ? vals[4] : 0);
    out.total = total;
    out.idle = idle;
    return true;
}

std::optional<double> readCpuFrequencyMhz() {
    QDir cpuDir(QStringLiteral("/sys/devices/system/cpu"));
    const QStringList cpus = cpuDir.entryList({QStringLiteral("cpu[0-9]*")}, QDir::Dirs, QDir::Name);
    double sumKhz = 0.0;
    int count = 0;
    for (const QString& cpu : cpus) {
        bool ok = false;
        cpu.mid(3).toInt(&ok);
        if (!ok) {
            continue;
        }
        if (auto khz = readDouble(cpuDir.filePath(cpu + QStringLiteral("/cpufreq/scaling_cur_freq")), 1.0)) {
            if (*khz > 0.0) {
                sumKhz += *khz;
                ++count;
            }
        }
    }
    if (count > 0) {
        return (sumKhz / count) / 1000.0;
    }

    const QByteArray cpuinfoBytes = readAllBytes(QStringLiteral("/proc/cpuinfo"));
    if (!cpuinfoBytes.isEmpty()) {
        double sumMhz = 0.0;
        int mhzCount = 0;
        for (const QByteArray& line : cpuinfoBytes.split('\n')) {
            if (line.startsWith("cpu MHz")) {
                const int colon = line.indexOf(':');
                if (colon > 0) {
                    bool ok = false;
                    double v = QString::fromUtf8(line.mid(colon + 1)).trimmed().toDouble(&ok);
                    if (ok && v > 0.0) {
                        sumMhz += v;
                        ++mhzCount;
                    }
                }
            }
        }
        if (mhzCount > 0) {
            return sumMhz / mhzCount;
        }
    }
    return std::nullopt;
}

std::optional<double> readCpuTemperature() {
    QDir hwmonRoot(QStringLiteral("/sys/class/hwmon"));
    if (!hwmonRoot.exists()) {
        return std::nullopt;
    }

    static const QStringList kPreferred = {
        QStringLiteral("coretemp"),
        QStringLiteral("k10temp"),
        QStringLiteral("zenpower"),
        QStringLiteral("cpu_thermal"),
        QStringLiteral("acpitz"),
    };
    static const QStringList kNonCpu = {
        QStringLiteral("amdgpu"),
        QStringLiteral("radeon"),
        QStringLiteral("nouveau"),
        QStringLiteral("nvme"),
        QStringLiteral("BAT0"),
        QStringLiteral("BAT1"),
        QStringLiteral("ADP0"),
    };

    const QStringList hwmons = hwmonRoot.entryList({QStringLiteral("hwmon*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    std::vector<std::pair<int, QString>> ordered;
    for (const QString& hm : hwmons) {
        const QString dirPath = hwmonRoot.filePath(hm);
        const QString name = readText(dirPath + QStringLiteral("/name")).value_or(QString());
        int rank = kPreferred.indexOf(name);
        if (rank >= 0) {
            ordered.emplace_back(rank, dirPath);
        } else if (!kNonCpu.contains(name, Qt::CaseInsensitive)) {
            ordered.emplace_back(100, dirPath);
        }
    }
    std::sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });

    for (const auto& [rank, dirPath] : ordered) {
        Q_UNUSED(rank);
        QDir d(dirPath);
        const QStringList inputs = d.entryList({QStringLiteral("temp*_input")}, QDir::Files, QDir::Name);
        double maxPlausible = -1000.0;
        bool found = false;
        for (const QString& input : inputs) {
            if (auto c = readDouble(d.filePath(input), 1000.0)) {
                if (*c >= -10.0 && *c <= 130.0) {
                    maxPlausible = std::max(maxPlausible, *c);
                    found = true;
                }
            }
        }
        if (found) {
            return maxPlausible;
        }
    }
    return std::nullopt;
}

void readMemAndSwap(MemoryMetrics& mem, SwapMetrics& swap) {
    const QByteArray raw = readAllBytes(QStringLiteral("/proc/meminfo"));
    if (raw.isEmpty()) {
        return;
    }

    uint64_t memTotalKb = 0;
    uint64_t memAvailableKb = 0;
    uint64_t memFreeKb = 0;
    uint64_t buffersKb = 0;
    uint64_t cachedKb = 0;
    uint64_t sReclaimableKb = 0;
    uint64_t swapTotalKb = 0;
    uint64_t swapFreeKb = 0;
    bool hasMemAvailable = false;

    for (const QByteArray& line : raw.split('\n')) {
        const int colon = line.indexOf(':');
        if (colon <= 0) {
            continue;
        }
        const QByteArray key = line.left(colon);
        const QByteArray rest = line.mid(colon + 1).trimmed();
        const int space = rest.indexOf(' ');
        const QByteArray numPart = space > 0 ? rest.left(space) : rest;
        bool ok = false;
        const uint64_t val = numPart.toULongLong(&ok);
        if (!ok) {
            continue;
        }
        if (key == "MemTotal") memTotalKb = val;
        else if (key == "MemAvailable") { memAvailableKb = val; hasMemAvailable = true; }
        else if (key == "MemFree") memFreeKb = val;
        else if (key == "Buffers") buffersKb = val;
        else if (key == "Cached") cachedKb = val;
        else if (key == "SReclaimable") sReclaimableKb = val;
        else if (key == "SwapTotal") swapTotalKb = val;
        else if (key == "SwapFree") swapFreeKb = val;
    }

    if (!hasMemAvailable) {
        memAvailableKb = memFreeKb + buffersKb + cachedKb + sReclaimableKb;
    }
    memAvailableKb = std::min(memAvailableKb, memTotalKb);

    mem.total = memTotalKb * 1024ULL;
    mem.available = memAvailableKb * 1024ULL;
    mem.used = (memTotalKb >= memAvailableKb) ? (memTotalKb - memAvailableKb) * 1024ULL : 0ULL;
    mem.cached = (cachedKb + sReclaimableKb) * 1024ULL;
    mem.percent = mem.total > 0 ? fmt::clamp(static_cast<double>(mem.used) * 100.0 / static_cast<double>(mem.total)) : 0.0;

    swap.total = swapTotalKb * 1024ULL;
    swap.used = (swapTotalKb >= swapFreeKb) ? (swapTotalKb - swapFreeKb) * 1024ULL : 0ULL;
    swap.percent = swap.total > 0 ? fmt::clamp(static_cast<double>(swap.used) * 100.0 / static_cast<double>(swap.total)) : 0.0;
}

std::optional<QString> defaultInterface() {
    const QByteArray routeRaw = readAllBytes(QStringLiteral("/proc/net/route"));
    if (!routeRaw.isEmpty()) {
        const QList<QByteArray> lines = routeRaw.split('\n');
        int bestMetric = std::numeric_limits<int>::max();
        QString bestIface;
        for (int i = 1; i < lines.size(); ++i) {
            const QList<QByteArray> fields = lines[i].simplified().split(' ');
            if (fields.size() < 8 || fields[1] != "00000000") {
                continue;
            }
            bool okFlags = false;
            bool okMetric = false;
            const uint32_t flags = fields[3].toUInt(&okFlags, 16);
            const int metric = fields[6].toInt(&okMetric);
            if (okFlags && okMetric && (flags & 0x1U)) {
                if (metric < bestMetric) {
                    bestMetric = metric;
                    bestIface = QString::fromUtf8(fields[0]);
                }
            }
        }
        if (!bestIface.isEmpty()) {
            return bestIface;
        }
    }

    QDir netDir(QStringLiteral("/sys/class/net"));
    for (const QString& iface : netDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (iface == QStringLiteral("lo")) {
            continue;
        }
        if (readText(netDir.filePath(iface + QStringLiteral("/operstate"))).value_or(QString()) == QStringLiteral("up")) {
            return iface;
        }
    }
    return std::nullopt;
}

std::optional<double> hwmonValue(const QString& devicePath, const QString& prefix, double scale) {
    QDir hwmonRoot(devicePath + QStringLiteral("/hwmon"));
    if (!hwmonRoot.exists()) {
        return std::nullopt;
    }
    std::vector<std::pair<int, QString>> candidates;
    const QStringList hwmons = hwmonRoot.entryList({QStringLiteral("hwmon*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& hm : hwmons) {
        QDir hmDir(hwmonRoot.filePath(hm));
        const QStringList inputs = hmDir.entryList({prefix + QStringLiteral("*_input")}, QDir::Files, QDir::Name);
        for (const QString& input : inputs) {
            QString labelName = input;
            labelName.replace(QStringLiteral("_input"), QStringLiteral("_label"));
            const QString label = readText(hmDir.filePath(labelName)).value_or(QString()).toLower();
            const int rank = (label.contains(QStringLiteral("edge")) ||
                              label.contains(QStringLiteral("gpu")) ||
                              label.contains(QStringLiteral("junction")))
                                 ? 0
                                 : 1;
            candidates.emplace_back(rank, hmDir.filePath(input));
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });
    for (const auto& [rank, path] : candidates) {
        Q_UNUSED(rank);
        if (auto v = readDouble(path, scale)) {
            return v;
        }
    }
    return std::nullopt;
}

}  // namespace

QString cpuModelString() {
    static const QString cached = []() -> QString {
        const QByteArray raw = readAllBytes(QStringLiteral("/proc/cpuinfo"));
        for (const QByteArray& rawLine : raw.split('\n')) {
            const QString line = QString::fromUtf8(rawLine);
            const int colon = line.indexOf(QLatin1Char(':'));
            if (colon <= 0) {
                continue;
            }
            const QString key = line.left(colon).trimmed();
            const QString val = line.mid(colon + 1).trimmed();
            if ((key == QStringLiteral("model name") ||
                 key == QStringLiteral("Model") ||
                 key == QStringLiteral("Hardware")) &&
                !val.isEmpty()) {
                return val;
            }
        }
        struct utsname uts{};
        if (uname(&uts) == 0) {
            return QString::fromUtf8(uts.machine);
        }
        return QStringLiteral("Unknown CPU");
    }();
    return cached;
}

std::optional<QString> pciDeviceName(uint32_t vendorId, uint32_t deviceId) {
    static std::unordered_map<uint64_t, std::optional<QString>> cache;
    const uint64_t cacheKey = (static_cast<uint64_t>(vendorId) << 32) | deviceId;
    if (auto it = cache.find(cacheKey); it != cache.end()) {
        return it->second;
    }

    const QByteArray vendorPrefix = QStringLiteral("%1  ").arg(vendorId, 4, 16, QLatin1Char('0')).toLatin1();
    const QByteArray devicePrefix = QStringLiteral("\t%1  ").arg(deviceId, 4, 16, QLatin1Char('0')).toLatin1();
    static const QStringList kPaths = {
        QStringLiteral("/usr/share/misc/pci.ids"),
        QStringLiteral("/usr/share/hwdata/pci.ids"),
    };

    std::optional<QString> found;
    for (const QString& path : kPaths) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        bool inVendor = false;
        while (!file.atEnd()) {
            const QByteArray line = file.readLine();
            if (line.isEmpty() || line.startsWith('#') || line.trimmed().isEmpty()) {
                continue;
            }
            if (!line.startsWith('\t')) {
                if (inVendor) {
                    break;
                }
                inVendor = line.startsWith(vendorPrefix);
            } else if (inVendor && line.startsWith(devicePrefix)) {
                QString name = QString::fromUtf8(line.mid(devicePrefix.size())).trimmed();
                const int openBracket = name.indexOf(QLatin1Char('['));
                if (openBracket >= 0 && name.endsWith(QLatin1Char(']'))) {
                    name = name.mid(openBracket + 1, name.size() - openBracket - 2);
                }
                const int slash = name.indexOf(QStringLiteral(" / "));
                if (slash >= 0) {
                    name = name.left(slash);
                }
                name = name.trimmed();
                if (!name.isEmpty()) {
                    found = name;
                }
                break;
            }
        }
        break;
    }

    cache[cacheKey] = found;
    return found;
}

std::optional<ParsedProcStat> parseProcStatLine(const QByteArray& content) {
    const int openParen = content.indexOf('(');
    const int closeParen = content.lastIndexOf(')');
    if (openParen <= 0 || closeParen <= openParen) {
        return std::nullopt;
    }
    bool okPid = false;
    const int pid = content.left(openParen).trimmed().toInt(&okPid);
    if (!okPid) {
        return std::nullopt;
    }
    const QString comm = QString::fromUtf8(content.mid(openParen + 1, closeParen - openParen - 1));
    const QByteArray after = content.mid(closeParen + 1).trimmed();
    const QList<QByteArray> fields = after.split(' ');
    // fields[0] is state; utime is fields[11], stime is fields[12], rss is fields[21]
    if (fields.size() <= 21) {
        return std::nullopt;
    }
    bool okU = false, okS = false, okR = false;
    const uint64_t utime = fields[11].toULongLong(&okU);
    const uint64_t stime = fields[12].toULongLong(&okS);
    const uint64_t rss = fields[21].toULongLong(&okR);
    if (!okU || !okS || !okR) {
        return std::nullopt;
    }
    ParsedProcStat parsed;
    parsed.pid = pid;
    parsed.comm = comm;
    parsed.cpuTicks = utime + stime;
    parsed.rssPages = rss;
    return parsed;
}

// --- NvidiaCollector ---

struct NvidiaCollector::Impl {
    struct NvmlUtil {
        unsigned int gpu;
        unsigned int memory;
    };
    struct NvmlMem {
        unsigned long long total;
        unsigned long long free;
        unsigned long long used;
    };
    using NvmlDevice = void*;
    using FnInit = int (*)();
    using FnShutdown = int (*)();
    using FnCount = int (*)(unsigned int*);
    using FnHandle = int (*)(unsigned int, NvmlDevice*);
    using FnName = int (*)(NvmlDevice, char*, unsigned int);
    using FnUuid = int (*)(NvmlDevice, char*, unsigned int);
    using FnUtil = int (*)(NvmlDevice, NvmlUtil*);
    using FnMem = int (*)(NvmlDevice, NvmlMem*);
    using FnTemp = int (*)(NvmlDevice, int, unsigned int*);
    using FnPower = int (*)(NvmlDevice, unsigned int*);
    using FnFan = int (*)(NvmlDevice, unsigned int*);

    void* lib = nullptr;
    FnShutdown fnShutdown = nullptr;
    FnName fnName = nullptr;
    FnUuid fnUuid = nullptr;
    FnUtil fnUtil = nullptr;
    FnMem fnMem = nullptr;
    FnTemp fnTemp = nullptr;
    FnPower fnPower = nullptr;
    FnFan fnFan = nullptr;
    std::vector<NvmlDevice> handles;
    QString nvidiaSmiPath;
};

NvidiaCollector::NvidiaCollector() : m_impl(new Impl) {
    m_impl->lib = dlopen("libnvidia-ml.so.1", RTLD_LAZY);
    if (m_impl->lib) {
        auto fnInit = reinterpret_cast<Impl::FnInit>(dlsym(m_impl->lib, "nvmlInit_v2"));
        if (!fnInit) {
            fnInit = reinterpret_cast<Impl::FnInit>(dlsym(m_impl->lib, "nvmlInit"));
        }
        auto fnCount = reinterpret_cast<Impl::FnCount>(dlsym(m_impl->lib, "nvmlDeviceGetCount_v2"));
        auto fnHandle = reinterpret_cast<Impl::FnHandle>(dlsym(m_impl->lib, "nvmlDeviceGetHandleByIndex_v2"));
        m_impl->fnShutdown = reinterpret_cast<Impl::FnShutdown>(dlsym(m_impl->lib, "nvmlShutdown"));
        m_impl->fnName = reinterpret_cast<Impl::FnName>(dlsym(m_impl->lib, "nvmlDeviceGetName"));
        m_impl->fnUuid = reinterpret_cast<Impl::FnUuid>(dlsym(m_impl->lib, "nvmlDeviceGetUUID"));
        m_impl->fnUtil = reinterpret_cast<Impl::FnUtil>(dlsym(m_impl->lib, "nvmlDeviceGetUtilizationRates"));
        m_impl->fnMem = reinterpret_cast<Impl::FnMem>(dlsym(m_impl->lib, "nvmlDeviceGetMemoryInfo"));
        m_impl->fnTemp = reinterpret_cast<Impl::FnTemp>(dlsym(m_impl->lib, "nvmlDeviceGetTemperature"));
        m_impl->fnPower = reinterpret_cast<Impl::FnPower>(dlsym(m_impl->lib, "nvmlDeviceGetPowerUsage"));
        m_impl->fnFan = reinterpret_cast<Impl::FnFan>(dlsym(m_impl->lib, "nvmlDeviceGetFanSpeed"));

        if (fnInit && fnCount && fnHandle && fnInit() == 0) {
            unsigned int count = 0;
            if (fnCount(&count) == 0) {
                for (unsigned int i = 0; i < count; ++i) {
                    Impl::NvmlDevice dev = nullptr;
                    if (fnHandle(i, &dev) == 0 && dev != nullptr) {
                        m_impl->handles.push_back(dev);
                    }
                }
            }
        } else {
            dlclose(m_impl->lib);
            m_impl->lib = nullptr;
        }
    }
    if (!m_impl->lib) {
        m_impl->nvidiaSmiPath = QStandardPaths::findExecutable(QStringLiteral("nvidia-smi"));
    }
}

NvidiaCollector::~NvidiaCollector() {
    close();
    delete m_impl;
    m_impl = nullptr;
}

void NvidiaCollector::close() {
    if (!m_impl) {
        return;
    }
    if (m_impl->lib) {
        if (m_impl->fnShutdown) {
            m_impl->fnShutdown();
        }
        dlclose(m_impl->lib);
        m_impl->lib = nullptr;
    }
    m_impl->handles.clear();
}

QVector<GpuMetrics> NvidiaCollector::sample() {
    QVector<GpuMetrics> result;
    if (!m_impl) {
        return result;
    }

    if (m_impl->lib && !m_impl->handles.empty()) {
        for (size_t i = 0; i < m_impl->handles.size(); ++i) {
            auto dev = m_impl->handles[i];
            GpuMetrics gpu;
            gpu.vendor = QStringLiteral("NVIDIA");

            char buf[128]{};
            if (m_impl->fnName && m_impl->fnName(dev, buf, sizeof(buf)) == 0) {
                gpu.name = QString::fromUtf8(buf);
            } else {
                gpu.name = QStringLiteral("NVIDIA GPU %1").arg(i);
            }

            char uuidBuf[128]{};
            if (m_impl->fnUuid && m_impl->fnUuid(dev, uuidBuf, sizeof(uuidBuf)) == 0) {
                gpu.key = QString::fromUtf8(uuidBuf);
            } else {
                gpu.key = QString::number(i);
            }

            Impl::NvmlUtil util{};
            if (m_impl->fnUtil && m_impl->fnUtil(dev, &util) == 0) {
                gpu.percent = fmt::clamp(static_cast<double>(util.gpu));
            }
            Impl::NvmlMem mem{};
            if (m_impl->fnMem && m_impl->fnMem(dev, &mem) == 0) {
                gpu.memory_used = mem.used;
                gpu.memory_total = mem.total;
            }
            unsigned int temp = 0;
            if (m_impl->fnTemp && m_impl->fnTemp(dev, 0, &temp) == 0) {
                gpu.temperature = static_cast<double>(temp);
            }
            unsigned int powerMw = 0;
            if (m_impl->fnPower && m_impl->fnPower(dev, &powerMw) == 0) {
                gpu.power_watts = static_cast<double>(powerMw) / 1000.0;
            }
            unsigned int fan = 0;
            if (m_impl->fnFan && m_impl->fnFan(dev, &fan) == 0) {
                gpu.fan_percent = fmt::clamp(static_cast<double>(fan));
            }
            result.append(gpu);
        }
        return result;
    }

    if (m_impl->nvidiaSmiPath.isEmpty()) {
        return result;
    }

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    proc.setProcessEnvironment(env);
    proc.start(
        m_impl->nvidiaSmiPath,
        {
            QStringLiteral("--query-gpu=index,name,utilization.gpu,memory.used,memory.total,temperature.gpu,power.draw,fan.speed,uuid"),
            QStringLiteral("--format=csv,noheader,nounits"),
        });
    if (!proc.waitForFinished(800) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        if (proc.state() != QProcess::NotRunning) {
            proc.kill();
            proc.waitForFinished(200);
        }
        return result;
    }

    const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QStringList fields = line.split(QLatin1Char(','));
        if (fields.size() < 9) {
            continue;
        }
        auto parseNum = [&](int idx) -> std::optional<double> {
            bool ok = false;
            double v = fields[idx].trimmed().toDouble(&ok);
            return (ok && std::isfinite(v)) ? std::optional<double>(v) : std::nullopt;
        };
        GpuMetrics gpu;
        gpu.key = fields[8].trimmed().isEmpty() ? fields[0].trimmed() : fields[8].trimmed();
        gpu.name = fields[1].trimmed().isEmpty() ? QStringLiteral("NVIDIA GPU %1").arg(fields[0].trimmed()) : fields[1].trimmed();
        gpu.vendor = QStringLiteral("NVIDIA");
        if (auto p = parseNum(2)) gpu.percent = fmt::clamp(*p);
        if (auto mu = parseNum(3)) gpu.memory_used = static_cast<uint64_t>(*mu * 1024.0 * 1024.0);
        if (auto mt = parseNum(4)) gpu.memory_total = static_cast<uint64_t>(*mt * 1024.0 * 1024.0);
        gpu.temperature = parseNum(5);
        gpu.power_watts = parseNum(6);
        if (auto f = parseNum(7)) gpu.fan_percent = fmt::clamp(*f);
        result.append(gpu);
    }
    return result;
}

// --- DrmCollector ---

QVector<GpuMetrics> DrmCollector::sample(bool skipNvidia) {
    QVector<GpuMetrics> result;
    QDir drmDir(QStringLiteral("/sys/class/drm"));
    const QStringList cards = drmDir.entryList({QStringLiteral("card[0-9]*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);

    for (const QString& card : cards) {
        bool okCardNum = false;
        card.mid(4).toInt(&okCardNum);
        if (!okCardNum) {
            continue;
        }
        const QString devicePath = drmDir.filePath(card + QStringLiteral("/device"));
        QFileInfo devInfo(devicePath);
        if (!devInfo.exists()) {
            continue;
        }
        auto vendorOpt = readUint64(devicePath + QStringLiteral("/vendor"));
        if (!vendorOpt.has_value()) {
            continue;
        }
        const uint32_t vendorId = static_cast<uint32_t>(*vendorOpt);
        QString vendor;
        if (vendorId == 0x1002U) vendor = QStringLiteral("AMD");
        else if (vendorId == 0x8086U) vendor = QStringLiteral("Intel");
        else if (vendorId == 0x10DEU) vendor = QStringLiteral("NVIDIA");
        else vendor = QStringLiteral("PCI 0x%1").arg(vendorId, 4, 16, QLatin1Char('0'));

        if (skipNvidia && vendor == QStringLiteral("NVIDIA")) {
            continue;
        }

        auto pciOpt = readUint64(devicePath + QStringLiteral("/device"));
        GpuMetrics gpu;
        gpu.key = QFileInfo(devInfo.canonicalFilePath()).fileName();
        gpu.vendor = vendor;

        if (auto busy = readDouble(devicePath + QStringLiteral("/gpu_busy_percent"), 1.0)) {
            gpu.percent = fmt::clamp(*busy);
        }
        gpu.memory_used = readUint64(devicePath + QStringLiteral("/mem_info_vram_used"));
        gpu.memory_total = readUint64(devicePath + QStringLiteral("/mem_info_vram_total"));
        gpu.temperature = hwmonValue(devicePath, QStringLiteral("temp"), 1000.0);
        gpu.power_watts = hwmonValue(devicePath, QStringLiteral("power"), 1000000.0);

        QString driver = QFileInfo(QFileInfo(devicePath + QStringLiteral("/driver")).canonicalFilePath()).fileName();
        std::optional<QString> marketing = pciOpt.has_value()
                                               ? pciDeviceName(vendorId, static_cast<uint32_t>(*pciOpt))
                                               : std::nullopt;
        if (marketing.has_value()) {
            gpu.name = QStringLiteral("%1 %2").arg(vendor, *marketing);
        } else {
            const QString pciText = pciOpt.has_value()
                                        ? QStringLiteral("0x%1").arg(static_cast<uint32_t>(*pciOpt), 4, 16, QLatin1Char('0'))
                                        : QStringLiteral("unknown");
            gpu.name = QStringLiteral("%1 %2 (%3)").arg(vendor, driver.isEmpty() ? QStringLiteral("GPU") : driver.toUpper(), pciText);
        }

        result.append(gpu);
    }

    return result;
}

// --- NetworkCollector ---

NetworkMetrics NetworkCollector::sample(double monotonicNow) {
    struct NetDevCounters {
        uint64_t rx = 0;
        uint64_t tx = 0;
    };
    std::unordered_map<std::string, NetDevCounters> counters;

    const QByteArray devRaw = readAllBytes(QStringLiteral("/proc/net/dev"));
    if (!devRaw.isEmpty()) {
        const QList<QByteArray> lines = devRaw.split('\n');
        for (int i = 2; i < lines.size(); ++i) {
            const QByteArray& line = lines[i];
            const int colon = line.indexOf(':');
            if (colon <= 0) {
                continue;
            }
            const std::string iface = line.left(colon).trimmed().toStdString();
            const QList<QByteArray> fields = line.mid(colon + 1).simplified().split(' ');
            if (fields.size() >= 10) {
                bool okRx = false, okTx = false;
                const uint64_t rx = fields[0].toULongLong(&okRx);
                const uint64_t tx = fields[8].toULongLong(&okTx);
                if (okRx && okTx) {
                    counters[iface] = {rx, tx};
                }
            }
        }
    }

    const auto ifaceOpt = defaultInterface();
    if (!ifaceOpt.has_value()) {
        return {QStringLiteral("未连接"), 0.0, 0.0, 0, 0, false};
    }
    const std::string ifaceKey = ifaceOpt->toStdString();
    auto it = counters.find(ifaceKey);
    if (it == counters.end()) {
        return {QStringLiteral("未连接"), 0.0, 0.0, 0, 0, false};
    }

    const auto cur = it->second;
    double rxRate = 0.0;
    double txRate = 0.0;
    if (auto prevIt = m_previous.find(ifaceKey); prevIt != m_previous.end()) {
        const double elapsed = monotonicNow - prevIt->second.timestamp;
        if (elapsed > 0.0 && cur.rx >= prevIt->second.rx && cur.tx >= prevIt->second.tx) {
            rxRate = static_cast<double>(cur.rx - prevIt->second.rx) / elapsed;
            txRate = static_cast<double>(cur.tx - prevIt->second.tx) / elapsed;
        }
    }
    m_previous[ifaceKey] = {monotonicNow, cur.rx, cur.tx};
    for (auto pit = m_previous.begin(); pit != m_previous.end();) {
        if (counters.find(pit->first) == counters.end()) {
            pit = m_previous.erase(pit);
        } else {
            ++pit;
        }
    }

    const QString operstate = readText(QStringLiteral("/sys/class/net/%1/operstate").arg(*ifaceOpt)).value_or(QString());
    const bool isUp = (operstate == QStringLiteral("up") || operstate == QStringLiteral("unknown"));

    return {
        *ifaceOpt,
        std::max(0.0, rxRate),
        std::max(0.0, txRate),
        cur.rx,
        cur.tx,
        isUp,
    };
}

// --- MetricsSampler ---

MetricsSampler::MetricsSampler(bool enableDBus) : m_battery(QStringLiteral("/sys"), enableDBus) {
    qRegisterMetaType<MetricSnapshot>("MetricSnapshot");
    double dummyPct = 0.0;
    QVector<double> dummyCores;
    sampleCpu(dummyPct, dummyCores);
    m_lastProcMonotonic = monotonicSeconds();
    MemoryMetrics mem;
    SwapMetrics swap;
    readMemAndSwap(mem, swap);
    sampleProcesses(m_lastProcMonotonic, mem.total);
}

MetricsSampler::~MetricsSampler() {
    close();
}

void MetricsSampler::close() {
    m_nvidia.close();
    m_battery.close();
}

void MetricsSampler::sampleCpu(double& outPercent, QVector<double>& outCores) {
    outPercent = 0.0;
    outCores.clear();

    const QByteArray raw = readAllBytes(QStringLiteral("/proc/stat"));
    if (raw.isEmpty()) {
        return;
    }

    std::vector<CpuTimes> newCores;
    for (const QByteArray& line : raw.split('\n')) {
        if (line.isEmpty()) {
            continue;
        }
        if (!line.startsWith("cpu")) {
            break;
        }
        StatCpuLine parsed;
        if (!parseCpuStatRow(line, parsed)) {
            continue;
        }
        if (line.startsWith("cpu ")) {
            const uint64_t dTotal = parsed.total >= m_prevTotalCpu.total ? parsed.total - m_prevTotalCpu.total : 0;
            const uint64_t dIdle = parsed.idle >= m_prevTotalCpu.idle ? parsed.idle - m_prevTotalCpu.idle : 0;
            if (m_prevTotalCpu.total > 0 && dTotal > 0) {
                const uint64_t busy = dTotal > dIdle ? dTotal - dIdle : 0;
                outPercent = fmt::clamp(static_cast<double>(busy) * 100.0 / static_cast<double>(dTotal));
            }
            m_prevTotalCpu = {parsed.total, parsed.idle};
        } else {
            const size_t idx = newCores.size();
            double corePct = 0.0;
            if (idx < m_prevCoreCpu.size() && m_prevCoreCpu[idx].total > 0) {
                const uint64_t dTotal = parsed.total >= m_prevCoreCpu[idx].total ? parsed.total - m_prevCoreCpu[idx].total : 0;
                const uint64_t dIdle = parsed.idle >= m_prevCoreCpu[idx].idle ? parsed.idle - m_prevCoreCpu[idx].idle : 0;
                if (dTotal > 0) {
                    const uint64_t busy = dTotal > dIdle ? dTotal - dIdle : 0;
                    corePct = fmt::clamp(static_cast<double>(busy) * 100.0 / static_cast<double>(dTotal));
                }
            }
            outCores.append(corePct);
            newCores.push_back({parsed.total, parsed.idle});
        }
    }
    m_prevCoreCpu = std::move(newCores);
}

QVector<ProcessMetrics> MetricsSampler::sampleProcesses(double monotonicNow, uint64_t memTotalBytes) {
    const double elapsed = monotonicNow - m_lastProcMonotonic;
    const long clkTck = std::max(1L, sysconf(_SC_CLK_TCK));
    const long pageSize = std::max(4096L, sysconf(_SC_PAGESIZE));

    QDir procDir(QStringLiteral("/proc"));
    const QStringList entries = procDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);

    std::unordered_map<int, ProcPrev> nextMap;
    QVector<ProcessMetrics> list;
    list.reserve(128);

    for (const QString& entry : entries) {
        bool okPid = false;
        const int pid = entry.toInt(&okPid);
        if (!okPid || pid <= 0) {
            continue;
        }
        QFile statFile(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!statFile.open(QIODevice::ReadOnly)) {
            continue;
        }
        const auto parsed = parseProcStatLine(statFile.readAll());
        if (!parsed.has_value()) {
            continue;
        }
        nextMap[pid] = {parsed->cpuTicks};

        double cpuPct = 0.0;
        if (elapsed > 0.05) {
            if (auto prevIt = m_prevProcs.find(pid); prevIt != m_prevProcs.end()) {
                if (parsed->cpuTicks >= prevIt->second.cpuTicks) {
                    const double deltaSec = static_cast<double>(parsed->cpuTicks - prevIt->second.cpuTicks) / static_cast<double>(clkTck);
                    cpuPct = std::max(0.0, (deltaSec / elapsed) * 100.0);
                }
            }
        }

        const uint64_t memBytes = parsed->rssPages * static_cast<uint64_t>(pageSize);
        const double memPct = memTotalBytes > 0
                                  ? std::max(0.0, static_cast<double>(memBytes) * 100.0 / static_cast<double>(memTotalBytes))
                                  : 0.0;

        QString procName = readText(QStringLiteral("/proc/%1/comm").arg(pid)).value_or(parsed->comm);
        if (procName.isEmpty()) {
            procName = QStringLiteral("未知进程");
        }
        if (procName.size() > 48) {
            procName.truncate(48);
        }

        list.append({pid, procName, cpuPct, memPct, memBytes});
    }

    m_prevProcs = std::move(nextMap);
    m_lastProcMonotonic = monotonicNow;

    std::sort(list.begin(), list.end(), [](const ProcessMetrics& a, const ProcessMetrics& b) {
        if (a.cpu_percent != b.cpu_percent) {
            return a.cpu_percent > b.cpu_percent;
        }
        return a.memory_percent > b.memory_percent;
    });
    if (list.size() > 40) {
        list.resize(40);
    }
    return list;
}

MetricSnapshot MetricsSampler::sample() {
    MetricSnapshot snap;
    snap.sampled_at = wallTimeSeconds();
    snap.monotonic_at = monotonicSeconds();

    struct utsname uts{};
    if (uname(&uts) == 0) {
        snap.hostname = QString::fromUtf8(uts.nodename);
        snap.kernel = QString::fromUtf8(uts.release);
    }

    if (auto uptimeStr = readText(QStringLiteral("/proc/uptime"))) {
        const QString first = uptimeStr->split(QLatin1Char(' '), Qt::SkipEmptyParts).value(0);
        bool ok = false;
        double u = first.toDouble(&ok);
        if (ok && u >= 0.0) {
            snap.uptime = u;
        }
    }

    sampleCpu(snap.cpu_percent, snap.cpu_per_core);
    snap.cpu_frequency_mhz = readCpuFrequencyMhz();
    snap.cpu_temperature = readCpuTemperature();

    if (auto loadStr = readText(QStringLiteral("/proc/loadavg"))) {
        const QStringList parts = loadStr->split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (int i = 0; i < 3 && i < parts.size(); ++i) {
            bool ok = false;
            double v = parts[i].toDouble(&ok);
            if (ok) {
                snap.load_average[static_cast<size_t>(i)] = v;
            }
        }
    }

    readMemAndSwap(snap.memory, snap.swap);
    snap.network = m_network.sample(snap.monotonic_at);
    snap.battery = m_battery.sample();

    QVector<GpuMetrics> gpus = m_nvidia.sample();
    const bool hasNvidia = !gpus.isEmpty();
    gpus.append(m_drm.sample(hasNvidia));
    snap.gpus = std::move(gpus);

    ++m_processTick;
    if (m_processTick == 1 || m_processTick % 2 == 0) {
        m_cachedProcesses = sampleProcesses(snap.monotonic_at, snap.memory.total);
    }
    snap.processes = m_cachedProcesses;

    return snap;
}

static QJsonObject gpuToJson(const GpuMetrics& g) {
    QJsonObject obj;
    obj.insert(QStringLiteral("key"), g.key);
    obj.insert(QStringLiteral("name"), g.name);
    obj.insert(QStringLiteral("vendor"), g.vendor);
    obj.insert(QStringLiteral("percent"), optDouble(g.percent));
    obj.insert(QStringLiteral("memory_used"), optUint64(g.memory_used));
    obj.insert(QStringLiteral("memory_total"), optUint64(g.memory_total));
    obj.insert(QStringLiteral("temperature"), optDouble(g.temperature));
    obj.insert(QStringLiteral("power_watts"), optDouble(g.power_watts));
    obj.insert(QStringLiteral("fan_percent"), optDouble(g.fan_percent));
    return obj;
}

static QJsonObject batteryToJson(const BatteryMetrics& b, bool includePeripherals) {
    QJsonObject obj;
    obj.insert(QStringLiteral("present"), b.present);
    obj.insert(QStringLiteral("name"), b.name);
    obj.insert(QStringLiteral("status"), b.status);
    obj.insert(QStringLiteral("ac_online"), b.ac_online);
    obj.insert(QStringLiteral("ac_name"), b.ac_name);
    obj.insert(QStringLiteral("percent"), optDouble(b.percent));
    obj.insert(QStringLiteral("energy_now_wh"), optDouble(b.energy_now_wh));
    obj.insert(QStringLiteral("energy_full_wh"), optDouble(b.energy_full_wh));
    obj.insert(QStringLiteral("energy_design_wh"), optDouble(b.energy_design_wh));
    obj.insert(QStringLiteral("power_watts"), optDouble(b.power_watts));
    obj.insert(QStringLiteral("voltage_volts"), optDouble(b.voltage_volts));
    obj.insert(QStringLiteral("voltage_design_volts"), optDouble(b.voltage_design_volts));
    obj.insert(QStringLiteral("current_amps"), optDouble(b.current_amps));
    obj.insert(QStringLiteral("health_percent"), optDouble(b.health_percent));
    obj.insert(QStringLiteral("cycle_count"), optInt(b.cycle_count));
    obj.insert(QStringLiteral("temperature_c"), optDouble(b.temperature_c));
    obj.insert(QStringLiteral("time_remaining_sec"), optInt64(b.time_remaining_sec));
    obj.insert(QStringLiteral("charge_mode"), b.charge_mode);
    obj.insert(QStringLiteral("available_charge_modes"), QJsonArray::fromStringList(b.available_charge_modes));
    obj.insert(QStringLiteral("conservation_mode"), optBool(b.conservation_mode));
    obj.insert(QStringLiteral("platform_profile"), b.platform_profile);
    obj.insert(QStringLiteral("available_profiles"), QJsonArray::fromStringList(b.available_profiles));
    obj.insert(QStringLiteral("usb_charging"), optBool(b.usb_charging));
    obj.insert(QStringLiteral("manufacturer"), b.manufacturer);
    obj.insert(QStringLiteral("model_name"), b.model_name);
    obj.insert(QStringLiteral("serial_number"), b.serial_number);
    obj.insert(QStringLiteral("technology"), b.technology);

    if (includePeripherals) {
        QJsonArray pArr;
        for (const auto& p : b.peripherals) {
            QJsonObject po;
            po.insert(QStringLiteral("path"), p.path);
            po.insert(QStringLiteral("name"), p.name);
            po.insert(QStringLiteral("vendor"), p.vendor);
            po.insert(QStringLiteral("kind"), p.kind);
            po.insert(QStringLiteral("percent"), optDouble(p.percent));
            po.insert(QStringLiteral("state"), p.state);
            pArr.append(po);
        }
        obj.insert(QStringLiteral("peripherals"), pArr);
    }
    return obj;
}

QByteArray snapshotToJson(const MetricSnapshot& s, bool compact) {
    QJsonObject memObj;
    memObj.insert(QStringLiteral("percent"), s.memory.percent);
    memObj.insert(QStringLiteral("used"), static_cast<double>(s.memory.used));
    memObj.insert(QStringLiteral("total"), static_cast<double>(s.memory.total));
    memObj.insert(QStringLiteral("available"), static_cast<double>(s.memory.available));
    memObj.insert(QStringLiteral("cached"), static_cast<double>(s.memory.cached));

    QJsonObject swapObj;
    swapObj.insert(QStringLiteral("percent"), s.swap.percent);
    swapObj.insert(QStringLiteral("used"), static_cast<double>(s.swap.used));
    swapObj.insert(QStringLiteral("total"), static_cast<double>(s.swap.total));

    QJsonObject netObj;
    netObj.insert(QStringLiteral("interface"), s.network.interface);
    netObj.insert(QStringLiteral("rx_rate"), s.network.rx_rate);
    netObj.insert(QStringLiteral("tx_rate"), s.network.tx_rate);
    netObj.insert(QStringLiteral("rx_total"), static_cast<double>(s.network.rx_total));
    netObj.insert(QStringLiteral("tx_total"), static_cast<double>(s.network.tx_total));
    netObj.insert(QStringLiteral("is_up"), s.network.is_up);

    QJsonArray loadArr{s.load_average[0], s.load_average[1], s.load_average[2]};

    if (compact) {
        double maxCore = 0.0;
        for (double v : s.cpu_per_core) {
            maxCore = std::max(maxCore, v);
        }
        QJsonObject cpuObj;
        cpuObj.insert(QStringLiteral("percent"), s.cpu_percent);
        cpuObj.insert(QStringLiteral("temperature"), optDouble(s.cpu_temperature));
        cpuObj.insert(QStringLiteral("frequency_mhz"), optDouble(s.cpu_frequency_mhz));
        cpuObj.insert(QStringLiteral("max_core"), maxCore);
        cpuObj.insert(QStringLiteral("load"), loadArr);

        QJsonObject root;
        root.insert(QStringLiteral("sampled_at"), s.sampled_at);
        root.insert(QStringLiteral("hostname"), s.hostname);
        root.insert(QStringLiteral("uptime"), s.uptime);
        root.insert(QStringLiteral("cpu"), cpuObj);
        root.insert(QStringLiteral("gpu"), s.primaryGpu().has_value() ? QJsonValue(gpuToJson(*s.primaryGpu())) : QJsonValue(QJsonValue::Null));
        root.insert(QStringLiteral("memory"), memObj);
        root.insert(QStringLiteral("swap"), swapObj);
        root.insert(QStringLiteral("network"), netObj);
        root.insert(QStringLiteral("battery"), batteryToJson(s.battery, false));
        return QJsonDocument(root).toJson(QJsonDocument::Compact);
    }

    QJsonArray coresArr;
    for (double v : s.cpu_per_core) {
        coresArr.append(v);
    }
    QJsonArray gpusArr;
    for (const auto& g : s.gpus) {
        gpusArr.append(gpuToJson(g));
    }
    QJsonArray procsArr;
    for (const auto& p : s.processes) {
        QJsonObject po;
        po.insert(QStringLiteral("pid"), p.pid);
        po.insert(QStringLiteral("name"), p.name);
        po.insert(QStringLiteral("cpu_percent"), p.cpu_percent);
        po.insert(QStringLiteral("memory_percent"), p.memory_percent);
        po.insert(QStringLiteral("memory_bytes"), static_cast<double>(p.memory_bytes));
        procsArr.append(po);
    }

    QJsonObject root;
    root.insert(QStringLiteral("sampled_at"), s.sampled_at);
    root.insert(QStringLiteral("monotonic_at"), s.monotonic_at);
    root.insert(QStringLiteral("hostname"), s.hostname);
    root.insert(QStringLiteral("kernel"), s.kernel);
    root.insert(QStringLiteral("uptime"), s.uptime);
    root.insert(QStringLiteral("cpu_percent"), s.cpu_percent);
    root.insert(QStringLiteral("cpu_per_core"), coresArr);
    root.insert(QStringLiteral("cpu_frequency_mhz"), optDouble(s.cpu_frequency_mhz));
    root.insert(QStringLiteral("cpu_temperature"), optDouble(s.cpu_temperature));
    root.insert(QStringLiteral("load_average"), loadArr);
    root.insert(QStringLiteral("memory"), memObj);
    root.insert(QStringLiteral("swap"), swapObj);
    root.insert(QStringLiteral("network"), netObj);
    root.insert(QStringLiteral("battery"), batteryToJson(s.battery, true));
    root.insert(QStringLiteral("gpus"), gpusArr);
    root.insert(QStringLiteral("processes"), procsArr);

    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

}  // namespace zenith
