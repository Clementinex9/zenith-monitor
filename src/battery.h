#pragma once

#include <QString>
#include <QVector>
#include <cstdint>
#include <optional>

namespace zenith {

struct PeripheralBattery {
    QString path;
    QString name;
    QString vendor;
    QString kind;  // mouse, keyboard, headset, gaming, pen, device
    std::optional<double> percent;
    QString state;
};

struct BatteryMetrics {
    bool present = false;
    QString name;
    QString status;  // Charging, Discharging, Full, Not charging, Unknown
    bool ac_online = false;
    QString ac_name;

    std::optional<double> percent;
    std::optional<double> energy_now_wh;
    std::optional<double> energy_full_wh;
    std::optional<double> energy_design_wh;
    std::optional<double> power_watts;
    std::optional<double> voltage_volts;
    std::optional<double> voltage_design_volts;
    std::optional<double> current_amps;
    std::optional<double> health_percent;
    std::optional<int> cycle_count;
    std::optional<double> temperature_c;
    std::optional<int64_t> time_remaining_sec;

    QString charge_mode;
    QStringList available_charge_modes;
    bool charge_writable = false;
    std::optional<bool> conservation_mode;
    QString platform_profile;
    QStringList available_profiles;
    std::optional<bool> usb_charging;
    bool usb_charging_writable = false;

    QString manufacturer;
    QString model_name;
    QString serial_number;
    QString technology;

    QVector<PeripheralBattery> peripherals;

    [[nodiscard]] double signedPowerWatts() const;
};

class BatteryCollector {
public:
    explicit BatteryCollector(QString sysRoot = QStringLiteral("/sys"), bool enableDBus = true);
    ~BatteryCollector();

    BatteryMetrics sample();
    void close();

private:
    QString m_sysRoot;
    bool m_enableDBus = true;
    int m_tick = 0;
    QVector<PeripheralBattery> m_cachedPeripherals;
    std::optional<int64_t> m_upowerTimeRemaining;
    QString m_dbusConnName;

    void queryUPower();
};

}  // namespace zenith
