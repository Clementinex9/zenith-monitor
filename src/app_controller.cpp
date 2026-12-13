#include "app_controller.h"
#include "runtime.h"
#include "theme.h"

#include <QLocalSocket>
#include <QMutexLocker>
#include <QStyleHints>
#include <chrono>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

namespace zenith {

namespace {

int g_sigFd[2] = {-1, -1};

void unixSignalHandler(int) {
    char byte = 1;
    if (g_sigFd[0] >= 0) {
        const ssize_t ignored = ::write(g_sigFd[0], &byte, sizeof(byte));
        (void)ignored;
    }
}

}  // namespace

// --- SamplerThread ---

SamplerThread::SamplerThread(double intervalSeconds, QObject* parent)
    : QThread(parent), m_intervalSeconds(std::max(0.25, intervalSeconds)) {}

void SamplerThread::triggerImmediateSample() {
    QMutexLocker locker(&m_waitMutex);
    m_wakeRequested = true;
    m_waitCond.wakeAll();
}

void SamplerThread::stopThread() {
    requestInterruption();
    QMutexLocker locker(&m_waitMutex);
    m_wakeRequested = true;
    m_waitCond.wakeAll();
}

void SamplerThread::run() {
    MetricsSampler sampler(true);
    using Clock = std::chrono::steady_clock;
    auto nextDeadline = Clock::now();
    const auto step = std::chrono::duration_cast<Clock::duration>(
        std::chrono::duration<double>(m_intervalSeconds));

    while (!isInterruptionRequested()) {
        try {
            emit snapshotReady(sampler.sample());
        } catch (const std::exception& exc) {
            emit samplingError(QString::fromUtf8(exc.what()));
        } catch (...) {
            emit samplingError(QStringLiteral("Unknown sampling error"));
        }

        nextDeadline += step;
        const auto now = Clock::now();
        if (nextDeadline <= now) {
            nextDeadline = now + step;
        }
        const auto remainingMs = std::max<int64_t>(
            1,
            std::chrono::duration_cast<std::chrono::milliseconds>(nextDeadline - Clock::now()).count());

        QMutexLocker locker(&m_waitMutex);
        if (!isInterruptionRequested() && !m_wakeRequested) {
            m_waitCond.wait(&m_waitMutex, static_cast<unsigned long>(remainingMs));
        }
        if (m_wakeRequested) {
            m_wakeRequested = false;
            nextDeadline = Clock::now();
        }
    }
    sampler.close();
}

// --- InstanceServer ---

InstanceServer::InstanceServer(const QString& name, QObject* parent)
    : QLocalServer(parent), m_name(name) {
    connect(this, &QLocalServer::newConnection, this, &InstanceServer::acceptConnections);
}

bool InstanceServer::startServer() {
    QLocalServer::removeServer(m_name);
    return listen(m_name);
}

void InstanceServer::acceptConnections() {
    while (hasPendingConnections()) {
        QLocalSocket* client = nextPendingConnection();
        auto handleRead = [this, client]() {
            const QByteArray msg = client->readAll().trimmed();
            if (msg == "show") {
                emit showRequested();
            } else if (msg == "quit") {
                emit quitRequested();
            }
            client->disconnectFromServer();
            client->deleteLater();
        };
        connect(client, &QLocalSocket::readyRead, this, handleRead);
        if (client->bytesAvailable() > 0) {
            handleRead();
        }
    }
}

bool sendToInstance(const QString& name, const QByteArray& message) {
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(280)) {
        return false;
    }
    socket.write(message);
    socket.flush();
    socket.waitForBytesWritten(200);
    socket.disconnectFromServer();
    return true;
}

// --- ZenithController ---

ZenithController::ZenithController(QApplication* app, bool background, QObject* parent)
    : QObject(parent), m_app(app) {
    m_window = new DashboardWindow();
    m_hud = new HudWindow();
    m_tray = new TrayController(m_hud, this);
    m_sampler = new SamplerThread(1.0, this);
    m_powerControl = new PowerController(this);

    connect(m_sampler, &SamplerThread::snapshotReady, this, &ZenithController::onSnapshot);
    connect(m_window, &DashboardWindow::hideRequested, this, &ZenithController::hideDashboard);
    connect(m_window, &DashboardWindow::quitRequested, this, &ZenithController::quit);
    connect(m_window, &DashboardWindow::appearanceToggleRequested, this, &ZenithController::cycleAppearance);

    connect(m_window, &DashboardWindow::chargeModeRequested, m_powerControl, &PowerController::setChargeMode);
    connect(m_window, &DashboardWindow::powerProfileRequested, m_powerControl, &PowerController::setPowerProfile);
    connect(m_window, &DashboardWindow::usbChargingRequested, m_powerControl, &PowerController::setUsbCharging);

    connect(m_powerControl, &PowerController::operationStarted, this, [this](const QString& label) {
        m_window->setPowerControlBusy(true, label, QStringLiteral("cpu"));
    });
    connect(m_powerControl, &PowerController::operationFinished, this, [this](bool ok, bool cancelled, const QString& msg) {
        m_window->showPowerControlFeedback(ok, cancelled, msg);
        if (ok) {
            m_sampler->triggerImmediateSample();
        }
    });

    connect(m_hud, &HudWindow::activated, this, &ZenithController::showDashboard);
    connect(m_tray, &TrayController::showDashboard, this, &ZenithController::showDashboard);
    connect(m_tray, &TrayController::showBatteryPage, this, &ZenithController::showBatteryPage);
    connect(m_tray, &TrayController::quitRequested, this, &ZenithController::quit);

    connect(m_app, &QCoreApplication::aboutToQuit, this, &ZenithController::shutdownSampler);
    connect(m_app->styleHints(), &QStyleHints::colorSchemeChanged, this, &ZenithController::refreshTheme);

    m_tray->start();
    m_sampler->start();
    if (!background) {
        showDashboard();
    }
}

void ZenithController::refreshTheme() {
    if (theme::refreshFromSystem()) {
        m_app->setStyleSheet(theme::stylesheet());
        m_window->applyTheme();
        m_hud->applyTheme();
    }
}

void ZenithController::cycleAppearance() {
    const auto cur = theme::appearanceMode();
    theme::AppearanceMode next = theme::AppearanceMode::Light;
    if (cur == theme::AppearanceMode::System) next = theme::AppearanceMode::Light;
    else if (cur == theme::AppearanceMode::Light) next = theme::AppearanceMode::Dark;
    else next = theme::AppearanceMode::System;

    theme::setAppearanceMode(next, true);
    m_app->setStyleSheet(theme::stylesheet());
    m_window->applyTheme();
    m_hud->applyTheme();
}

void ZenithController::onSnapshot(const MetricSnapshot& snapshot) {
    m_window->setSnapshot(snapshot);
    m_hud->setSnapshot(snapshot);
    m_tray->setSnapshot(snapshot);
    runtime::writeRuntimeSnapshot(snapshot);
}

void ZenithController::showDashboard() {
    m_window->showAndActivate();
}

void ZenithController::showBatteryPage() {
    m_window->switchToPage(1);
    m_window->showAndActivate();
}

void ZenithController::hideDashboard() {
    m_window->hide();
}

void ZenithController::quit() {
    if (m_quitting) {
        return;
    }
    m_quitting = true;
    m_tray->hideTray();
    m_hud->hide();
    m_window->hide();
    shutdownSampler();
    m_app->quit();
}

void ZenithController::shutdownSampler() {
    if (m_sampler && m_sampler->isRunning()) {
        m_sampler->stopThread();
        m_sampler->wait(2500);
    }
    runtime::clearRuntimeSnapshot();
}

bool installUnixSignalHandlers(ZenithController* controller) {
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, g_sigFd) != 0) {
        return false;
    }
    auto* notifier = new QSocketNotifier(g_sigFd[1], QSocketNotifier::Read, controller);
    QObject::connect(notifier, &QSocketNotifier::activated, controller, [controller, notifier]() {
        notifier->setEnabled(false);
        char buf[16];
        const ssize_t ignored = ::read(g_sigFd[1], buf, sizeof(buf));
        (void)ignored;
        controller->quit();
        notifier->setEnabled(true);
    });

    struct sigaction sa{};
    sa.sa_handler = unixSignalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGTERM, &sa, nullptr);
    return true;
}

}  // namespace zenith
