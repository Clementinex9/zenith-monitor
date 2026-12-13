#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

namespace zenith {

class PowerController : public QObject {
    Q_OBJECT
public:
    explicit PowerController(QObject* parent = nullptr);

    [[nodiscard]] bool isBusy() const { return m_busy; }

    void setChargeMode(const QString& batName, const QString& mode, const QString& currentMode);
    void setPowerProfile(const QString& profile);
    void setUsbCharging(bool enabled);

    // Validation & privileged execution helpers (used by --apply-power and unit tests)
    static bool isValidBatteryName(const QString& batName);
    static bool isValidChargeMode(const QString& mode);
    static bool isValidProfile(const QString& profile);
    static QString toUPowerProfileName(const QString& profile);
    static int executePrivilegedApply(const QStringList& args);

signals:
    void operationStarted(const QString& label);
    void operationFinished(bool ok, bool cancelled, const QString& message);

private:
    bool m_busy = false;

    void runPkexec(const QStringList& applyArgs, const QString& successMessage, const QString& failPrefix);
    void finish(bool ok, bool cancelled, const QString& message);
};

}  // namespace zenith
