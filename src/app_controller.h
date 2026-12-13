#pragma once

#include "dashboard.h"
#include "hud.h"
#include "metrics.h"
#include "power_control.h"

#include <QApplication>
#include <QLocalServer>
#include <QMutex>
#include <QSocketNotifier>
#include <QThread>
#include <QWaitCondition>

namespace zenith {

class SamplerThread : public QThread {
    Q_OBJECT
public:
    explicit SamplerThread(double intervalSeconds = 1.0, QObject* parent = nullptr);
    void triggerImmediateSample();
    void stopThread();

signals:
    void snapshotReady(const zenith::MetricSnapshot& snapshot);
    void samplingError(const QString& message);

protected:
    void run() override;

private:
    double m_intervalSeconds = 1.0;
    QMutex m_waitMutex;
    QWaitCondition m_waitCond;
    bool m_wakeRequested = false;
};

class InstanceServer : public QLocalServer {
    Q_OBJECT
public:
    explicit InstanceServer(const QString& name, QObject* parent = nullptr);
    bool startServer();

signals:
    void showRequested();
    void quitRequested();

private:
    QString m_name;
    void acceptConnections();
};

bool sendToInstance(const QString& name, const QByteArray& message);

class ZenithController : public QObject {
    Q_OBJECT
public:
    ZenithController(QApplication* app, bool background, QObject* parent = nullptr);

    void showDashboard();
    void showBatteryPage();
    void hideDashboard();
    void refreshTheme();
    void cycleAppearance();
    void quit();

private:
    QApplication* m_app = nullptr;
    bool m_quitting = false;
    DashboardWindow* m_window = nullptr;
    HudWindow* m_hud = nullptr;
    TrayController* m_tray = nullptr;
    SamplerThread* m_sampler = nullptr;
    PowerController* m_powerControl = nullptr;

    void onSnapshot(const MetricSnapshot& snapshot);
    void shutdownSampler();
};

// Unix signal handling via socketpair + QSocketNotifier
bool installUnixSignalHandlers(ZenithController* controller);

}  // namespace zenith
