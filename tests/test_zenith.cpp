#include "battery.h"
#include "dashboard.h"
#include "formatters.h"
#include "metrics.h"
#include "power_control.h"
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace zenith;

class ZenithTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        Q_INIT_RESOURCE(resources);
    }

    void testFormatters() {
        QCOMPARE(fmt::clamp(120.0), 100.0);
        QCOMPARE(fmt::clamp(-5.0), 0.0);
        QCOMPARE(fmt::formatPercent(std::nullopt), QStringLiteral("--"));
        QCOMPARE(fmt::formatPercent(42.6), QStringLiteral("43%"));
        QCOMPARE(fmt::formatBytes(1536), QStringLiteral("1.5 KiB"));
        QCOMPARE(fmt::formatRateAxis(1024.0 * 1024.0), QStringLiteral("1 MiB/s"));
        QCOMPARE(fmt::formatRateCompact(1536.0), QStringLiteral("1.5K/s"));
        QCOMPARE(fmt::formatTemperature(59.4), QStringLiteral("59°C"));
        QCOMPARE(fmt::formatFrequency(2400.0), QStringLiteral("2.40 GHz"));
        QCOMPARE(fmt::formatFrequency(800.0), QStringLiteral("800 MHz"));
        QCOMPARE(fmt::formatWatts(18.96, true, true), QStringLiteral("+19.0 W"));
        QCOMPARE(fmt::formatWatts(8.44, true, false), QStringLiteral("-8.4 W"));
        QCOMPARE(fmt::formatEnergyWh(50.09), QStringLiteral("50.1 Wh"));
        QCOMPARE(fmt::formatVoltage(16.046), QStringLiteral("16.05 V"));
        QCOMPARE(fmt::formatCurrent(1.184), QStringLiteral("1.18 A"));
        QCOMPARE(fmt::formatEta(5656), QStringLiteral("1小时 34分钟"));
        QCOMPARE(fmt::formatEta(45), QStringLiteral("< 1分钟"));
        QCOMPARE(fmt::chargeModeLabel(QStringLiteral("Standard")), QStringLiteral("标准"));
        QCOMPARE(fmt::platformProfileLabel(QStringLiteral("performance")), QStringLiteral("高性能"));
        QCOMPARE(fmt::cpuModelName(QStringLiteral("AMD Ryzen 7 5800H with Radeon Graphics")), QStringLiteral("AMD Ryzen 7 5800H"));
    }

    void testProcStatParsingWithSpacesAndParens() {
        const QByteArray sample =
            "4321 (Web Content (Isolated) 1) S 100 100 100 0 -1 4194304 "
            "100 0 10 0 150 50 0 0 20 0 4 0 12345 104857600 2048 18446744073709551615";
        const auto parsed = parseProcStatLine(sample);
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->pid, 4321);
        QCOMPARE(parsed->comm, QStringLiteral("Web Content (Isolated) 1"));
        QCOMPARE(parsed->cpuTicks, static_cast<uint64_t>(200));
        QCOMPARE(parsed->rssPages, static_cast<uint64_t>(2048));
    }

    void testMockSysfsEnergyBattery() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path();
        QDir().mkpath(root + QStringLiteral("/class/power_supply/ADP0"));
        QDir().mkpath(root + QStringLiteral("/class/power_supply/BAT0"));
        QDir().mkpath(root + QStringLiteral("/bus/platform/drivers/ideapad_acpi/VPC2004:00"));
        QDir().mkpath(root + QStringLiteral("/firmware/acpi"));

        auto writeF = [&](const QString& rel, const QByteArray& val) {
            QFile f(root + rel);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(val);
        };

        writeF(QStringLiteral("/class/power_supply/ADP0/type"), "Mains\n");
        writeF(QStringLiteral("/class/power_supply/ADP0/online"), "1\n");

        writeF(QStringLiteral("/class/power_supply/BAT0/type"), "Battery\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/present"), "1\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/status"), "Charging\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/energy_now"), "20000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/energy_full"), "50000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/energy_full_design"), "60000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/power_now"), "20000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/voltage_now"), "16000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/voltage_min_design"), "15440000\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/cycle_count"), "187\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/charge_types"), "Fast [Standard] Long_Life\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/manufacturer"), "Sunwoda\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/model_name"), "L19D4PH3\n");
        writeF(QStringLiteral("/class/power_supply/BAT0/technology"), "Li-poly\n");
        writeF(QStringLiteral("/bus/platform/drivers/ideapad_acpi/VPC2004:00/conservation_mode"), "1\n");
        writeF(QStringLiteral("/bus/platform/drivers/ideapad_acpi/VPC2004:00/usb_charging"), "1\n");
        writeF(QStringLiteral("/firmware/acpi/platform_profile"), "balanced\n");
        writeF(QStringLiteral("/firmware/acpi/platform_profile_choices"), "low-power balanced performance\n");

        BatteryCollector collector(root, false);
        const BatteryMetrics b = collector.sample();
        QVERIFY(b.present);
        QVERIFY(b.ac_online);
        QCOMPARE(b.status, QStringLiteral("Charging"));
        QVERIFY(qAbs(b.percent.value_or(0.0) - 40.0) < 0.01);
        QVERIFY(qAbs(b.health_percent.value_or(0.0) - 83.3333) < 0.01);
        QVERIFY(qAbs(b.power_watts.value_or(0.0) - 20.0) < 0.01);
        QVERIFY(qAbs(b.current_amps.value_or(0.0) - 1.25) < 0.01);
        QCOMPARE(b.cycle_count.value_or(-1), 187);
        QCOMPARE(b.charge_mode, QStringLiteral("Standard"));
        QCOMPARE(b.available_charge_modes, QStringList({QStringLiteral("Fast"), QStringLiteral("Standard"), QStringLiteral("Long_Life")}));
        QCOMPARE(b.conservation_mode.value_or(false), true);
        QCOMPARE(b.usb_charging.value_or(false), true);
        QCOMPARE(b.platform_profile, QStringLiteral("balanced"));
        QCOMPARE(b.available_profiles, QStringList({QStringLiteral("low-power"), QStringLiteral("balanced"), QStringLiteral("performance")}));
        QCOMPARE(b.time_remaining_sec.value_or(0), static_cast<int64_t>(5400));
    }

    void testPowerControlValidationAndSwitch() {
        QVERIFY(PowerController::isValidBatteryName(QStringLiteral("BAT0")));
        QVERIFY(PowerController::isValidBatteryName(QStringLiteral("BAT_1-main")));
        QVERIFY(!PowerController::isValidBatteryName(QStringLiteral("../ADP0")));
        QVERIFY(!PowerController::isValidBatteryName(QStringLiteral("BAT0/foo")));
        QVERIFY(!PowerController::isValidBatteryName(QString()));

        QVERIFY(PowerController::isValidChargeMode(QStringLiteral("Fast")));
        QVERIFY(PowerController::isValidChargeMode(QStringLiteral("Standard")));
        QVERIFY(PowerController::isValidChargeMode(QStringLiteral("Long_Life")));
        QVERIFY(!PowerController::isValidChargeMode(QStringLiteral("Overcharge")));

        QVERIFY(PowerController::isValidProfile(QStringLiteral("low-power")));
        QVERIFY(PowerController::isValidProfile(QStringLiteral("power-saver")));
        QVERIFY(PowerController::isValidProfile(QStringLiteral("balanced")));
        QVERIFY(PowerController::isValidProfile(QStringLiteral("performance")));
        QVERIFY(!PowerController::isValidProfile(QStringLiteral("turbo")));

        QCOMPARE(PowerController::toUPowerProfileName(QStringLiteral("low-power")), QStringLiteral("power-saver"));
        QCOMPARE(PowerController::toUPowerProfileName(QStringLiteral("balanced")), QStringLiteral("balanced"));
        QCOMPARE(PowerController::toUPowerProfileName(QStringLiteral("performance")), QStringLiteral("performance"));

        AppleSwitch sw;
        QVERIFY(!sw.isSwitchOn());
        sw.setCheckedSilent(true, false);
        QVERIFY(sw.isSwitchOn());
        sw.setCheckedSilent(false, false);
        QVERIFY(!sw.isSwitchOn());
    }

    void testMockSysfsChargeBasedBattery() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path();
        QDir().mkpath(root + QStringLiteral("/class/power_supply/BAT1"));
        QDir().mkpath(root + QStringLiteral("/class/power_supply/hid-mouse"));

        auto writeF = [&](const QString& rel, const QByteArray& val) {
            QFile f(root + rel);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(val);
        };

        // Device-scoped peripheral in sysfs must NOT pollute main battery
        writeF(QStringLiteral("/class/power_supply/hid-mouse/type"), "Battery\n");
        writeF(QStringLiteral("/class/power_supply/hid-mouse/scope"), "Device\n");
        writeF(QStringLiteral("/class/power_supply/hid-mouse/capacity"), "95\n");

        // Charge-based system battery (uAh / uA)
        writeF(QStringLiteral("/class/power_supply/BAT1/type"), "Battery\n");
        writeF(QStringLiteral("/class/power_supply/BAT1/status"), "Discharging\n");
        writeF(QStringLiteral("/class/power_supply/BAT1/voltage_now"), "12000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT1/charge_now"), "2000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT1/charge_full"), "4000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT1/charge_full_design"), "5000000\n");
        writeF(QStringLiteral("/class/power_supply/BAT1/current_now"), "1000000\n");

        BatteryCollector collector(root, false);
        const BatteryMetrics b = collector.sample();
        QVERIFY(b.present);
        QCOMPARE(b.name, QStringLiteral("BAT1"));
        QVERIFY(qAbs(b.energy_now_wh.value_or(0.0) - 24.0) < 0.01);
        QVERIFY(qAbs(b.energy_full_wh.value_or(0.0) - 48.0) < 0.01);
        QVERIFY(qAbs(b.power_watts.value_or(0.0) - 12.0) < 0.01);
        QVERIFY(qAbs(b.percent.value_or(0.0) - 50.0) < 0.01);
        QCOMPARE(b.time_remaining_sec.value_or(0), static_cast<int64_t>(7200));
    }

    void testSnapshotJsonAndDashboardRendering() {
        MetricSnapshot snap;
        snap.sampled_at = 1797145000.0;
        snap.monotonic_at = 123.0;
        snap.hostname = QStringLiteral("test-host");
        snap.kernel = QStringLiteral("7.0.0-test");
        snap.uptime = 3665.0;
        snap.cpu_percent = 34.5;
        snap.cpu_per_core = {12.0, 56.0, 24.0, 44.0};
        snap.cpu_frequency_mhz = 3200.0;
        snap.cpu_temperature = 58.0;
        snap.load_average = {1.12, 0.94, 0.80};
        snap.memory = {42.0, 4000000000ULL, 10000000000ULL, 6000000000ULL, 1500000000ULL};
        snap.swap = {10.0, 500000000ULL, 5000000000ULL};
        snap.network = {QStringLiteral("wlp1s0"), 125000.0, 42000.0, 9000000ULL, 3000000ULL, true};
        snap.battery.present = true;
        snap.battery.name = QStringLiteral("BAT0");
        snap.battery.status = QStringLiteral("Charging");
        snap.battery.ac_online = true;
        snap.battery.percent = 45.0;
        snap.battery.power_watts = 19.2;
        snap.battery.health_percent = 82.1;
        snap.battery.cycle_count = 187;
        snap.battery.charge_mode = QStringLiteral("Fast");
        snap.battery.available_charge_modes = {QStringLiteral("Fast"), QStringLiteral("Standard"), QStringLiteral("Long_Life")};
        snap.battery.platform_profile = QStringLiteral("balanced");
        snap.battery.available_profiles = {QStringLiteral("low-power"), QStringLiteral("balanced"), QStringLiteral("performance")};
        snap.battery.usb_charging = true;
        snap.gpus.append({QStringLiteral("0"), QStringLiteral("AMD Radeon Vega"), QStringLiteral("AMD"), 22.0, 1024ULL, 2048ULL, 52.0, 5.0, std::nullopt});
        snap.processes.append({101, QStringLiteral("zenith-monitor"), 3.2, 0.4, 40000000ULL});

        const QByteArray compactJson = snapshotToJson(snap, true);
        const QJsonDocument doc = QJsonDocument::fromJson(compactJson);
        QVERIFY(doc.isObject());
        const QJsonObject obj = doc.object();
        QVERIFY(obj.contains(QStringLiteral("cpu")));
        QVERIFY(obj.contains(QStringLiteral("gpu")));
        QVERIFY(obj.contains(QStringLiteral("memory")));
        QVERIFY(obj.contains(QStringLiteral("swap")));
        QVERIFY(obj.contains(QStringLiteral("network")));
        QVERIFY(obj.contains(QStringLiteral("battery")));
        QCOMPARE(obj.value(QStringLiteral("battery")).toObject().value(QStringLiteral("cycle_count")).toInt(), 187);

        theme::setAppearanceMode(theme::AppearanceMode::Dark, false);
        DashboardWindow win;
        win.setSnapshot(snap);
        win.switchToPage(1);
        win.applyTheme();

        theme::setAppearanceMode(theme::AppearanceMode::Light, false);
        win.setSnapshot(snap);
        win.switchToPage(0);
        win.applyTheme();
    }
};

QTEST_MAIN(ZenithTests)
#include "test_zenith.moc"
