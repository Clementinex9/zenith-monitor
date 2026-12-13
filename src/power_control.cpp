#include "power_control.h"
#include "formatters.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <iostream>

namespace zenith {

namespace {

bool writeSysfsString(const QString& path, const QByteArray& value, QString* errorOut = nullptr) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = file.errorString();
        }
        return false;
    }
    const qint64 n = file.write(value);
    const bool flushed = file.flush();
    file.close();
    if (n != value.size() || !flushed) {
        if (errorOut) {
            *errorOut = file.errorString();
        }
        return false;
    }
    return true;
}

QString readTrimmed(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).trimmed();
}

QString parseActiveChargeMode(const QString& raw) {
    const int open = raw.indexOf(QLatin1Char('['));
    const int close = raw.indexOf(QLatin1Char(']'), open + 1);
    if (open >= 0 && close > open + 1) {
        return raw.mid(open + 1, close - open - 1).trimmed();
    }
    return {};
}

QString findIdeapadNodePath(const QString& attr) {
    QDir dir(QStringLiteral("/sys/bus/platform/drivers/ideapad_acpi"));
    if (!dir.exists()) {
        return {};
    }
    const QStringList entries = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& entry : entries) {
        if (entry == QStringLiteral("module")) {
            continue;
        }
        const QString p = dir.filePath(entry + QLatin1Char('/') + attr);
        if (QFileInfo::exists(p)) {
            return p;
        }
    }
    return {};
}

bool tryDirectChargeMode(const QString& batName, const QString& mode, QString* errorOut = nullptr) {
    const QString batDir = QStringLiteral("/sys/class/power_supply/") + batName;
    if (readTrimmed(batDir + QStringLiteral("/type")) != QStringLiteral("Battery")) {
        if (errorOut) *errorOut = QStringLiteral("未找到目标电池设备");
        return false;
    }
    const QString chargeTypesPath = batDir + QStringLiteral("/charge_types");
    // Some IdeaPad firmware blocks switching from Long_Life to Fast unless conservation_mode=0 first.
    if (mode != QStringLiteral("Long_Life")) {
        const QString consPath = findIdeapadNodePath(QStringLiteral("conservation_mode"));
        if (!consPath.isEmpty() && readTrimmed(consPath) == QStringLiteral("1")) {
            writeSysfsString(consPath, "0\n");
        }
    }
    return writeSysfsString(chargeTypesPath, mode.toUtf8() + '\n', errorOut);
}

bool tryUPowerChargeThreshold(const QString& batName, bool enableThreshold) {
    QDBusInterface iface(
        QStringLiteral("org.freedesktop.UPower"),
        QStringLiteral("/org/freedesktop/UPower/devices/battery_") + batName,
        QStringLiteral("org.freedesktop.UPower.Device"),
        QDBusConnection::systemBus());
    if (!iface.isValid()) {
        return false;
    }
    QDBusReply<void> reply = iface.call(QStringLiteral("EnableChargeThreshold"), enableThreshold);
    return reply.isValid();
}

bool tryUPowerPowerProfile(const QString& upowerProfile) {
    QDBusInterface props(
        QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
        QStringLiteral("/org/freedesktop/UPower/PowerProfiles"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QDBusConnection::systemBus());
    if (!props.isValid()) {
        return false;
    }
    QDBusReply<void> reply = props.call(
        QStringLiteral("Set"),
        QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
        QStringLiteral("ActiveProfile"),
        QVariant::fromValue(QDBusVariant(upowerProfile)));
    return reply.isValid();
}

}  // namespace

PowerController::PowerController(QObject* parent) : QObject(parent) {}

bool PowerController::isValidBatteryName(const QString& batName) {
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_+-]{1,32}$"));
    return re.match(batName).hasMatch();
}

bool PowerController::isValidChargeMode(const QString& mode) {
    return mode == QStringLiteral("Fast") ||
           mode == QStringLiteral("Standard") ||
           mode == QStringLiteral("Long_Life");
}

bool PowerController::isValidProfile(const QString& profile) {
    return profile == QStringLiteral("low-power") ||
           profile == QStringLiteral("power-saver") ||
           profile == QStringLiteral("balanced") ||
           profile == QStringLiteral("performance");
}

QString PowerController::toUPowerProfileName(const QString& profile) {
    if (profile == QStringLiteral("low-power") || profile == QStringLiteral("power-saver")) {
        return QStringLiteral("power-saver");
    }
    if (profile == QStringLiteral("balanced")) {
        return QStringLiteral("balanced");
    }
    if (profile == QStringLiteral("performance")) {
        return QStringLiteral("performance");
    }
    return {};
}

void PowerController::finish(bool ok, bool cancelled, const QString& message) {
    m_busy = false;
    emit operationFinished(ok, cancelled, message);
}

void PowerController::runPkexec(const QStringList& applyArgs, const QString& successMessage, const QString& failPrefix) {
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        finish(false, false, QStringLiteral("系统缺少 pkexec 授权工具"));
        return;
    }
    const QString exePath = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    if (exePath.isEmpty()) {
        finish(false, false, QStringLiteral("无法定位当前可执行文件路径"));
        return;
    }

    auto* proc = new QProcess(this);
    QStringList args;
    args << exePath << QStringLiteral("--apply-power") << applyArgs;

    connect(proc, &QProcess::finished, this, [this, proc, successMessage, failPrefix](int exitCode, QProcess::ExitStatus status) {
        const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        if (status == QProcess::NormalExit && exitCode == 0) {
            finish(true, false, successMessage);
            return;
        }
        // pkexec uses 126 when authentication dialog is dismissed by user, 127 when not authorized/found
        if (exitCode == 126) {
            finish(false, true, QStringLiteral("已取消系统授权"));
            return;
        }
        finish(false, false, stderrText.isEmpty() ? QStringLiteral("%1（退出码 %2）").arg(failPrefix).arg(exitCode) : QStringLiteral("%1：%2").arg(failPrefix, stderrText));
    });

    proc->start(pkexec, args);
}

void PowerController::setChargeMode(const QString& batName, const QString& mode, const QString& currentMode) {
    if (m_busy) {
        return;
    }
    const QString primaryBat = batName.section(QLatin1Char('+'), 0, 0).trimmed();
    if (!isValidBatteryName(primaryBat) || !isValidChargeMode(mode)) {
        emit operationFinished(false, false, QStringLiteral("不支持的充电档位参数"));
        return;
    }
    if (mode == currentMode) {
        return;
    }

    m_busy = true;
    const QString label = fmt::chargeModeLabel(mode);
    emit operationStarted(QStringLiteral("正在切换为「%1」…").arg(label));

    // Fast direct write if permissions allow (e.g. udev rule installed)
    if (tryDirectChargeMode(primaryBat, mode)) {
        finish(true, false, QStringLiteral("已切换为%1充电模式").arg(label));
        return;
    }

    // Passwordless UPower D-Bus fallback for Long_Life <-> Standard transitions
    const bool canUseThreshold =
        (mode == QStringLiteral("Long_Life")) ||
        (mode == QStringLiteral("Standard") && currentMode == QStringLiteral("Long_Life"));
    if (canUseThreshold && tryUPowerChargeThreshold(primaryBat, mode == QStringLiteral("Long_Life"))) {
        QTimer::singleShot(140, this, [this, primaryBat, mode, label]() {
            const QString active = parseActiveChargeMode(
                readTrimmed(QStringLiteral("/sys/class/power_supply/%1/charge_types").arg(primaryBat)));
            if (active == mode) {
                finish(true, false, QStringLiteral("已切换为%1充电模式").arg(label));
            } else {
                runPkexec(
                    {QStringLiteral("charge-mode"), primaryBat, mode},
                    QStringLiteral("已切换为%1充电模式").arg(label),
                    QStringLiteral("切换充电模式失败"));
            }
        });
        return;
    }

    runPkexec(
        {QStringLiteral("charge-mode"), primaryBat, mode},
        QStringLiteral("已切换为%1充电模式").arg(label),
        QStringLiteral("切换充电模式失败"));
}

void PowerController::setPowerProfile(const QString& profile) {
    if (m_busy) {
        return;
    }
    if (!isValidProfile(profile)) {
        emit operationFinished(false, false, QStringLiteral("不支持的性能档位"));
        return;
    }
    m_busy = true;
    const QString acpiProfile = (profile == QStringLiteral("power-saver")) ? QStringLiteral("low-power") : profile;
    const QString label = fmt::platformProfileLabel(acpiProfile);
    emit operationStarted(QStringLiteral("正在切换性能模式为「%1」…").arg(label));

    const QString upowerProfile = toUPowerProfileName(profile);
    if (!upowerProfile.isEmpty() && tryUPowerPowerProfile(upowerProfile)) {
        finish(true, false, QStringLiteral("性能模式已切换为%1").arg(label));
        return;
    }

    const QString path = QStringLiteral("/sys/firmware/acpi/platform_profile");
    if (writeSysfsString(path, acpiProfile.toUtf8() + '\n')) {
        finish(true, false, QStringLiteral("性能模式已切换为%1").arg(label));
        return;
    }

    runPkexec(
        {QStringLiteral("power-profile"), acpiProfile},
        QStringLiteral("性能模式已切换为%1").arg(label),
        QStringLiteral("切换性能模式失败"));
}

void PowerController::setUsbCharging(bool enabled) {
    if (m_busy) {
        return;
    }
    m_busy = true;
    emit operationStarted(enabled ? QStringLiteral("正在开启关机 USB 供电…") : QStringLiteral("正在关闭关机 USB 供电…"));

    const QString path = findIdeapadNodePath(QStringLiteral("usb_charging"));
    if (path.isEmpty()) {
        finish(false, false, QStringLiteral("当前硬件不支持关机 USB 供电控制"));
        return;
    }
    const QByteArray payload = enabled ? "1\n" : "0\n";
    if (writeSysfsString(path, payload)) {
        finish(true, false, enabled ? QStringLiteral("已开启关机 USB 供电") : QStringLiteral("已关闭关机 USB 供电"));
        return;
    }

    runPkexec(
        {QStringLiteral("usb-charging"), enabled ? QStringLiteral("1") : QStringLiteral("0")},
        enabled ? QStringLiteral("已开启关机 USB 供电") : QStringLiteral("已关闭关机 USB 供电"),
        QStringLiteral("修改关机 USB 供电失败"));
}

int PowerController::executePrivilegedApply(const QStringList& args) {
    if (args.isEmpty()) {
        std::cerr << "Missing --apply-power action\n";
        return 2;
    }
    const QString& action = args[0];

    if (action == QStringLiteral("charge-mode")) {
        if (args.size() != 3) {
            std::cerr << "Invalid charge-mode arguments\n";
            return 2;
        }
        const QString& batName = args[1];
        const QString& mode = args[2];
        if (!isValidBatteryName(batName) || !isValidChargeMode(mode)) {
            std::cerr << "Rejected charge-mode parameter\n";
            return 2;
        }
        QString err;
        if (!tryDirectChargeMode(batName, mode, &err)) {
            std::cerr << err.toUtf8().constData() << '\n';
            return 1;
        }
        return 0;
    }

    if (action == QStringLiteral("usb-charging")) {
        if (args.size() != 2 || (args[1] != QStringLiteral("0") && args[1] != QStringLiteral("1"))) {
            std::cerr << "Invalid usb-charging argument\n";
            return 2;
        }
        const QString path = findIdeapadNodePath(QStringLiteral("usb_charging"));
        if (path.isEmpty()) {
            std::cerr << "usb_charging node not found\n";
            return 1;
        }
        QString err;
        if (!writeSysfsString(path, args[1].toUtf8() + '\n', &err)) {
            std::cerr << err.toUtf8().constData() << '\n';
            return 1;
        }
        return 0;
    }

    if (action == QStringLiteral("power-profile")) {
        if (args.size() != 2 || !isValidProfile(args[1])) {
            std::cerr << "Invalid power-profile argument\n";
            return 2;
        }
        const QString acpiProfile = (args[1] == QStringLiteral("power-saver")) ? QStringLiteral("low-power") : args[1];
        QString err;
        if (!writeSysfsString(QStringLiteral("/sys/firmware/acpi/platform_profile"), acpiProfile.toUtf8() + '\n', &err)) {
            std::cerr << err.toUtf8().constData() << '\n';
            return 1;
        }
        return 0;
    }

    std::cerr << "Unknown --apply-power action\n";
    return 2;
}

}  // namespace zenith
