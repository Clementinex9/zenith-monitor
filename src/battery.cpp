#include "battery.h"
#include "formatters.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QVariantMap>
#include <atomic>
#include <cmath>
#include <unistd.h>

namespace zenith {

namespace {

std::atomic<uint64_t> g_dbusCounter{0};

std::optional<QString> readTextFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return std::nullopt;
    }
    const QString text = QString::fromUtf8(file.readAll()).trimmed();
    if (text.isEmpty()) {
        return std::nullopt;
    }
    return text;
}

std::optional<double> readScaledDouble(const QString& path, double scale = 1.0) {
    const auto text = readTextFile(path);
    if (!text.has_value()) {
        return std::nullopt;
    }
    bool ok = false;
    const double val = text->toDouble(&ok);
    if (!ok || !std::isfinite(val)) {
        return std::nullopt;
    }
    return val / scale;
}

std::optional<int> readInt(const QString& path) {
    const auto text = readTextFile(path);
    if (!text.has_value()) {
        return std::nullopt;
    }
    bool ok = false;
    const int val = text->toInt(&ok, 0);
    if (!ok) {
        return std::nullopt;
    }
    return val;
}

QString parseActiveBracketToken(const QString& raw) {
    const int open = raw.indexOf(QLatin1Char('['));
    const int close = raw.indexOf(QLatin1Char(']'), open + 1);
    if (open >= 0 && close > open + 1) {
        return raw.mid(open + 1, close - open - 1).trimmed();
    }
    const QStringList parts = raw.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    return parts.isEmpty() ? QString() : parts.first().trimmed();
}

QStringList parseChargeModeChoices(const QString& raw) {
    QStringList choices;
    const QStringList parts = raw.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (QString token : parts) {
        token.remove(QLatin1Char('['));
        token.remove(QLatin1Char(']'));
        token = token.trimmed();
        if (!token.isEmpty() && !choices.contains(token)) {
            choices.append(token);
        }
    }
    return choices;
}

bool isSysfsWritable(const QString& path) {
    return ::access(path.toUtf8().constData(), W_OK) == 0;
}

QString mapUPowerDeviceType(uint typeVal) {
    switch (typeVal) {
        case 5:
            return QStringLiteral("mouse");
        case 6:
            return QStringLiteral("keyboard");
        case 12:
            return QStringLiteral("gaming");
        case 14:
            return QStringLiteral("pen");
        case 17:
        case 18:
        case 19:
            return QStringLiteral("headset");
        default:
            return QStringLiteral("device");
    }
}

QString mapUPowerState(uint stateVal) {
    switch (stateVal) {
        case 1:
            return QStringLiteral("Charging");
        case 2:
            return QStringLiteral("Discharging");
        case 3:
            return QStringLiteral("Empty");
        case 4:
            return QStringLiteral("Full");
        case 5:
            return QStringLiteral("Pending charge");
        case 6:
            return QStringLiteral("Pending discharge");
        default:
            return QStringLiteral("Unknown");
    }
}

std::optional<double> readBatteryHwmonTemp(const QString& batDir) {
    QDir hwmonRoot(batDir + QStringLiteral("/hwmon"));
    if (!hwmonRoot.exists()) {
        return std::nullopt;
    }
    const QStringList hwmons = hwmonRoot.entryList({QStringLiteral("hwmon*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& hm : hwmons) {
        QDir hmDir(hwmonRoot.filePath(hm));
        const QStringList inputs = hmDir.entryList({QStringLiteral("temp*_input")}, QDir::Files, QDir::Name);
        for (const QString& in : inputs) {
            if (auto temp = readScaledDouble(hmDir.filePath(in), 1000.0)) {
                if (*temp >= -20.0 && *temp <= 110.0) {
                    return temp;
                }
            }
        }
    }
    return std::nullopt;
}

}  // namespace

double BatteryMetrics::signedPowerWatts() const {
    if (!power_watts.has_value()) {
        return 0.0;
    }
    if (status == QStringLiteral("Charging")) {
        return *power_watts;
    }
    if (status == QStringLiteral("Discharging")) {
        return -(*power_watts);
    }
    return 0.0;
}

BatteryCollector::BatteryCollector(QString sysRoot, bool enableDBus)
    : m_sysRoot(std::move(sysRoot)), m_enableDBus(enableDBus) {}

BatteryCollector::~BatteryCollector() {
    close();
}

void BatteryCollector::close() {
    if (!m_dbusConnName.isEmpty()) {
        QDBusConnection::disconnectFromBus(m_dbusConnName);
        m_dbusConnName.clear();
    }
}

void BatteryCollector::queryUPower() {
    if (!m_enableDBus) {
        return;
    }
    if (m_dbusConnName.isEmpty()) {
        m_dbusConnName = QStringLiteral("zenith-upower-%1")
                             .arg(g_dbusCounter.fetch_add(1, std::memory_order_relaxed));
        QDBusConnection conn = QDBusConnection::connectToBus(QDBusConnection::SystemBus, m_dbusConnName);
        if (!conn.isConnected()) {
            QDBusConnection::disconnectFromBus(m_dbusConnName);
            m_dbusConnName.clear();
            return;
        }
    }

    QDBusConnection conn(m_dbusConnName);
    if (!conn.isConnected()) {
        return;
    }

    QDBusInterface upower(
        QStringLiteral("org.freedesktop.UPower"),
        QStringLiteral("/org/freedesktop/UPower"),
        QStringLiteral("org.freedesktop.UPower"),
        conn);
    if (!upower.isValid()) {
        return;
    }

    QDBusReply<QList<QDBusObjectPath>> enumReply = upower.call(QStringLiteral("EnumerateDevices"));
    if (!enumReply.isValid()) {
        return;
    }

    QVector<PeripheralBattery> peripherals;
    std::optional<int64_t> upowerEta;

    for (const QDBusObjectPath& objPath : enumReply.value()) {
        const QString path = objPath.path();
        if (path.endsWith(QStringLiteral("/DisplayDevice"))) {
            continue;
        }
        QDBusInterface propsIface(
            QStringLiteral("org.freedesktop.UPower"),
            path,
            QStringLiteral("org.freedesktop.DBus.Properties"),
            conn);
        if (!propsIface.isValid()) {
            continue;
        }
        QDBusReply<QVariantMap> propsReply =
            propsIface.call(QStringLiteral("GetAll"), QStringLiteral("org.freedesktop.UPower.Device"));
        if (!propsReply.isValid()) {
            continue;
        }
        const QVariantMap props = propsReply.value();
        const bool isPresent = props.value(QStringLiteral("IsPresent")).toBool();
        if (!isPresent) {
            continue;
        }
        const bool isPowerSupply = props.value(QStringLiteral("PowerSupply")).toBool();
        const uint typeVal = props.value(QStringLiteral("Type")).toUInt();

        if (isPowerSupply && typeVal == 2 && !upowerEta.has_value()) {
            const uint stateVal = props.value(QStringLiteral("State")).toUInt();
            const qint64 ttf = props.value(QStringLiteral("TimeToFull")).toLongLong();
            const qint64 tte = props.value(QStringLiteral("TimeToEmpty")).toLongLong();
            if (stateVal == 1 && ttf > 0) {
                upowerEta = ttf;
            } else if (stateVal == 2 && tte > 0) {
                upowerEta = tte;
            }
            continue;
        }

        if (!isPowerSupply && typeVal >= 3) {
            const QVariant pctVar = props.value(QStringLiteral("Percentage"));
            if (!pctVar.isValid()) {
                continue;
            }
            PeripheralBattery pb;
            pb.path = path;
            pb.vendor = props.value(QStringLiteral("Vendor")).toString().trimmed();
            const QString model = props.value(QStringLiteral("Model")).toString().trimmed();
            const QString native = props.value(QStringLiteral("NativePath")).toString().trimmed();
            if (!pb.vendor.isEmpty() && !model.isEmpty() &&
                !model.startsWith(pb.vendor, Qt::CaseInsensitive)) {
                pb.name = QStringLiteral("%1 %2").arg(pb.vendor, model);
            } else if (!model.isEmpty()) {
                pb.name = model;
            } else if (!pb.vendor.isEmpty()) {
                pb.name = pb.vendor;
            } else {
                pb.name = native.isEmpty() ? QStringLiteral("无线外设") : native;
            }
            pb.kind = mapUPowerDeviceType(typeVal);
            pb.percent = fmt::clamp(pctVar.toDouble());
            pb.state = mapUPowerState(props.value(QStringLiteral("State")).toUInt());
            peripherals.append(pb);
        }
    }

    m_cachedPeripherals = peripherals;
    m_upowerTimeRemaining = upowerEta;
}

BatteryMetrics BatteryCollector::sample() {
    BatteryMetrics out;
    ++m_tick;
    if (m_tick == 1 || m_tick % 15 == 0) {
        queryUPower();
    }
    out.peripherals = m_cachedPeripherals;

    QDir psDir(m_sysRoot + QStringLiteral("/class/power_supply"));
    if (!psDir.exists()) {
        return out;
    }

    const QStringList entries = psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);

    double totalEnergyNowWh = 0.0;
    double totalEnergyFullWh = 0.0;
    double totalEnergyDesignWh = 0.0;
    double totalPowerW = 0.0;
    bool hasEnergyNow = false;
    bool hasEnergyFull = false;
    bool hasEnergyDesign = false;
    bool hasPower = false;

    double fallbackCapSum = 0.0;
    int fallbackCapCount = 0;

    int batCount = 0;
    QStringList batNames;

    for (const QString& entry : entries) {
        const QString base = psDir.filePath(entry);
        const QString type = readTextFile(base + QStringLiteral("/type")).value_or(QString());

        if (type == QStringLiteral("Mains")) {
            const int online = readInt(base + QStringLiteral("/online")).value_or(0);
            if (online == 1) {
                out.ac_online = true;
                out.ac_name = entry;
            } else if (out.ac_name.isEmpty()) {
                out.ac_name = entry;
            }
            continue;
        }

        if (type != QStringLiteral("Battery")) {
            continue;
        }

        // Skip device-scoped batteries (HID mice, styluses, etc.)
        const QString scope = readTextFile(base + QStringLiteral("/scope")).value_or(QString());
        if (scope.compare(QStringLiteral("Device"), Qt::CaseInsensitive) == 0) {
            continue;
        }
        const int presentFlag = readInt(base + QStringLiteral("/present")).value_or(1);
        if (presentFlag == 0) {
            continue;
        }

        ++batCount;
        batNames.append(entry);
        out.present = true;

        const QString status = readTextFile(base + QStringLiteral("/status")).value_or(QStringLiteral("Unknown"));
        if (out.status.isEmpty() || status == QStringLiteral("Charging") || status == QStringLiteral("Discharging")) {
            out.status = status;
        }

        auto vNow = readScaledDouble(base + QStringLiteral("/voltage_now"), 1e6);
        auto vDesign = readScaledDouble(base + QStringLiteral("/voltage_min_design"), 1e6);
        if (!vDesign.has_value()) {
            vDesign = readScaledDouble(base + QStringLiteral("/voltage_max_design"), 1e6);
        }
        const double refV = vNow.value_or(vDesign.value_or(0.0));

        if (!out.voltage_volts.has_value() && vNow.has_value()) {
            out.voltage_volts = vNow;
        }
        if (!out.voltage_design_volts.has_value() && vDesign.has_value()) {
            out.voltage_design_volts = vDesign;
        }

        auto eNow = readScaledDouble(base + QStringLiteral("/energy_now"), 1e6);
        auto eFull = readScaledDouble(base + QStringLiteral("/energy_full"), 1e6);
        auto eDesign = readScaledDouble(base + QStringLiteral("/energy_full_design"), 1e6);

        if (!eNow.has_value() && refV > 0.1) {
            if (auto cNow = readScaledDouble(base + QStringLiteral("/charge_now"), 1e6)) {
                eNow = (*cNow) * refV;
            }
        }
        if (!eFull.has_value() && refV > 0.1) {
            if (auto cFull = readScaledDouble(base + QStringLiteral("/charge_full"), 1e6)) {
                eFull = (*cFull) * refV;
            }
        }
        if (!eDesign.has_value() && refV > 0.1) {
            if (auto cDesign = readScaledDouble(base + QStringLiteral("/charge_full_design"), 1e6)) {
                eDesign = (*cDesign) * refV;
            }
        }

        if (eNow.has_value()) {
            totalEnergyNowWh += std::max(0.0, *eNow);
            hasEnergyNow = true;
        }
        if (eFull.has_value()) {
            totalEnergyFullWh += std::max(0.0, *eFull);
            hasEnergyFull = true;
        }
        if (eDesign.has_value()) {
            totalEnergyDesignWh += std::max(0.0, *eDesign);
            hasEnergyDesign = true;
        }

        auto pNow = readScaledDouble(base + QStringLiteral("/power_now"), 1e6);
        auto curNow = readScaledDouble(base + QStringLiteral("/current_now"), 1e6);
        if (!pNow.has_value() && curNow.has_value() && refV > 0.1) {
            pNow = std::abs(*curNow) * refV;
        }
        if (pNow.has_value()) {
            totalPowerW += std::abs(*pNow);
            hasPower = true;
        }
        if (!out.current_amps.has_value() && curNow.has_value()) {
            out.current_amps = std::abs(*curNow);
        }

        if (auto cap = readScaledDouble(base + QStringLiteral("/capacity"), 1.0)) {
            fallbackCapSum += fmt::clamp(*cap);
            ++fallbackCapCount;
        }

        if (!out.cycle_count.has_value()) {
            if (auto cc = readInt(base + QStringLiteral("/cycle_count")); cc.has_value() && *cc >= 0) {
                out.cycle_count = cc;
            }
        }

        if (!out.temperature_c.has_value()) {
            if (auto t = readScaledDouble(base + QStringLiteral("/temp"), 10.0); t.has_value() && *t >= -20.0 && *t <= 110.0) {
                out.temperature_c = t;
            } else {
                out.temperature_c = readBatteryHwmonTemp(base);
            }
        }

        if (out.charge_mode.isEmpty()) {
            const QString ctPath = base + QStringLiteral("/charge_types");
            if (auto ct = readTextFile(ctPath)) {
                out.charge_mode = parseActiveBracketToken(*ct);
                out.available_charge_modes = parseChargeModeChoices(*ct);
                out.charge_writable = isSysfsWritable(ctPath);
            }
        }
        if (!out.conservation_mode.has_value()) {
            if (auto thresh = readInt(base + QStringLiteral("/charge_control_end_threshold"))) {
                out.conservation_mode = (*thresh < 100);
            }
        }
        if (out.manufacturer.isEmpty()) {
            out.manufacturer = readTextFile(base + QStringLiteral("/manufacturer")).value_or(QString());
        }
        if (out.model_name.isEmpty()) {
            out.model_name = readTextFile(base + QStringLiteral("/model_name")).value_or(QString());
        }
        if (out.serial_number.isEmpty()) {
            out.serial_number = readTextFile(base + QStringLiteral("/serial_number")).value_or(QString());
        }
        if (out.technology.isEmpty()) {
            out.technology = readTextFile(base + QStringLiteral("/technology")).value_or(QString());
        }
    }

    out.name = batNames.join(QStringLiteral(" + "));

    if (hasEnergyNow) {
        out.energy_now_wh = totalEnergyNowWh;
    }
    if (hasEnergyFull) {
        out.energy_full_wh = totalEnergyFullWh;
    }
    if (hasEnergyDesign) {
        out.energy_design_wh = totalEnergyDesignWh;
    }
    if (hasPower) {
        out.power_watts = totalPowerW;
    }
    if (!out.current_amps.has_value() && out.power_watts.has_value() && out.voltage_volts.has_value() && *out.voltage_volts > 1.0) {
        out.current_amps = (*out.power_watts) / (*out.voltage_volts);
    }

    if (hasEnergyNow && hasEnergyFull && totalEnergyFullWh > 0.1) {
        out.percent = fmt::clamp(totalEnergyNowWh / totalEnergyFullWh * 100.0);
    } else if (fallbackCapCount > 0) {
        out.percent = fmt::clamp(fallbackCapSum / fallbackCapCount);
    }
    if (out.status == QStringLiteral("Full") && out.percent.has_value() && *out.percent >= 99.0) {
        out.percent = 100.0;
    }

    if (hasEnergyFull && hasEnergyDesign && totalEnergyDesignWh > 0.1) {
        out.health_percent = fmt::clamp(totalEnergyFullWh / totalEnergyDesignWh * 100.0);
    }

    if (out.power_watts.has_value() && *out.power_watts > 0.3 && hasEnergyNow) {
        if (out.status == QStringLiteral("Charging") && hasEnergyFull && totalEnergyFullWh > totalEnergyNowWh) {
            out.time_remaining_sec = static_cast<int64_t>((totalEnergyFullWh - totalEnergyNowWh) / (*out.power_watts) * 3600.0);
        } else if (out.status == QStringLiteral("Discharging") && totalEnergyNowWh > 0.0) {
            out.time_remaining_sec = static_cast<int64_t>(totalEnergyNowWh / (*out.power_watts) * 3600.0);
        }
    }
    if (!out.time_remaining_sec.has_value() && m_upowerTimeRemaining.has_value()) {
        out.time_remaining_sec = m_upowerTimeRemaining;
    }

    // IdeaPad / ACPI conservation mode, USB charging & platform profile
    QDir ideapadDir(m_sysRoot + QStringLiteral("/bus/platform/drivers/ideapad_acpi"));
    if (ideapadDir.exists()) {
        const QStringList devs = ideapadDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString& dev : devs) {
            if (dev == QStringLiteral("module")) {
                continue;
            }
            if (auto cm = readInt(ideapadDir.filePath(dev + QStringLiteral("/conservation_mode")))) {
                out.conservation_mode = (*cm != 0);
            }
            const QString usbPath = ideapadDir.filePath(dev + QStringLiteral("/usb_charging"));
            if (auto uc = readInt(usbPath)) {
                out.usb_charging = (*uc != 0);
                out.usb_charging_writable = isSysfsWritable(usbPath);
            }
            if (out.conservation_mode.has_value() || out.usb_charging.has_value()) {
                break;
            }
        }
    }

    out.platform_profile = readTextFile(m_sysRoot + QStringLiteral("/firmware/acpi/platform_profile")).value_or(QString());
    if (auto choices = readTextFile(m_sysRoot + QStringLiteral("/firmware/acpi/platform_profile_choices"))) {
        out.available_profiles = choices->split(QLatin1Char(' '), Qt::SkipEmptyParts);
    }

    return out;
}

}  // namespace zenith
