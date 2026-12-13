#include "app_controller.h"
#include "dashboard.h"
#include "hud.h"
#include "metrics.h"
#include "power_control.h"
#include "runtime.h"
#include "theme.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <cmath>
#include <iostream>
#include <thread>
#include <unistd.h>

namespace {

int printSnapshot(bool compact) {
    zenith::MetricsSampler sampler(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    const zenith::MetricSnapshot snap = sampler.sample();
    std::cout << zenith::snapshotToJson(snap, compact).constData() << '\n';
    sampler.close();
    return 0;
}

int renderPreviews(QApplication& app, const QString& outDir) {
    QDir().mkpath(outDir);

    zenith::MetricsSampler sampler(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(160));
    zenith::MetricSnapshot base = sampler.sample();

    // Sanitize host-identifying & private process details for documentation screenshots
    base.hostname = QStringLiteral("zenith-ubuntu");
    base.uptime = 4 * 3600 + 28 * 60;
    if (base.battery.present) {
        base.battery.serial_number = QStringLiteral("SN-DEMO-8420");
    } else {
        base.battery.present = true;
        base.battery.name = QStringLiteral("BAT0");
        base.battery.status = QStringLiteral("Charging");
        base.battery.ac_online = true;
        base.battery.ac_name = QStringLiteral("ADP0");
        base.battery.percent = 58.0;
        base.battery.energy_now_wh = 29.0;
        base.battery.energy_full_wh = 50.1;
        base.battery.energy_design_wh = 61.0;
        base.battery.power_watts = 19.5;
        base.battery.health_percent = 82.1;
        base.battery.cycle_count = 187;
        base.battery.charge_mode = QStringLiteral("Standard");
        base.battery.available_charge_modes = {QStringLiteral("Fast"), QStringLiteral("Standard"), QStringLiteral("Long_Life")};
        base.battery.platform_profile = QStringLiteral("balanced");
        base.battery.available_profiles = {QStringLiteral("low-power"), QStringLiteral("balanced"), QStringLiteral("performance")};
        base.battery.usb_charging = true;
        base.battery.serial_number = QStringLiteral("SN-DEMO-8420");
    }
    base.processes = {
        {2140, QStringLiteral("gnome-shell"), 18.4, 3.2, 448ULL * 1024 * 1024},
        {3412, QStringLiteral("firefox"), 14.2, 5.8, 812ULL * 1024 * 1024},
        {4891, QStringLiteral("clangd"), 11.6, 4.1, 574ULL * 1024 * 1024},
        {5104, QStringLiteral("zenith-monitor"), 2.4, 0.3, 42ULL * 1024 * 1024},
        {1820, QStringLiteral("pipewire"), 1.8, 0.2, 28ULL * 1024 * 1024},
        {2980, QStringLiteral("cmake"), 1.5, 0.6, 84ULL * 1024 * 1024},
        {1422, QStringLiteral("Xwayland"), 1.1, 0.8, 112ULL * 1024 * 1024},
        {1105, QStringLiteral("systemd-journald"), 0.4, 0.3, 46ULL * 1024 * 1024},
        {1654, QStringLiteral("NetworkManager"), 0.2, 0.2, 24ULL * 1024 * 1024},
        {1288, QStringLiteral("upowerd"), 0.1, 0.1, 14ULL * 1024 * 1024},
        {982, QStringLiteral("dbus-daemon"), 0.1, 0.1, 12ULL * 1024 * 1024},
        {1, QStringLiteral("systemd"), 0.0, 0.1, 16ULL * 1024 * 1024},
    };

    zenith::DashboardWindow win;
    win.resize(1240, 820);

    zenith::HudWindow hud;

    // Push realistic animated history points while hidden so gauges & charts snap cleanly
    for (int i = 0; i < 48; ++i) {
        zenith::MetricSnapshot s = base;
        const double wave = std::sin(i * 0.28);
        const double wave2 = std::cos(i * 0.21);
        s.cpu_percent = std::clamp(base.cpu_percent + 18.0 + wave * 12.0, 2.0, 96.0);
        if (!s.gpus.isEmpty()) {
            s.gpus[0].percent = std::clamp(s.gpus[0].percent.value_or(18.0) + 12.0 + wave2 * 10.0, 1.0, 95.0);
        }
        s.memory.percent = std::clamp(base.memory.percent + wave * 1.8, 5.0, 95.0);
        s.network.rx_rate = std::max(1024.0, (180000.0 + wave * 120000.0 + (i % 7 == 0 ? 420000.0 : 0.0)));
        s.network.tx_rate = std::max(512.0, (48000.0 + wave2 * 26000.0));
        if (s.battery.present) {
            const double pw = s.battery.power_watts.value_or(18.5);
            s.battery.power_watts = std::max(4.0, pw + wave * 2.4);
        }
        win.setSnapshot(s);
        hud.setSnapshot(s);
    }

    auto captureWidget = [&](QWidget* w, const QString& filename) {
        w->ensurePolished();
        app.processEvents();
        const QPixmap pm = w->grab();
        pm.save(outDir + QLatin1Char('/') + filename, "PNG");
    };

    // Light mode captures
    zenith::theme::setAppearanceMode(zenith::theme::AppearanceMode::Light, false);
    app.setStyleSheet(zenith::theme::stylesheet());
    win.applyTheme();
    hud.applyTheme();

    win.switchToPage(0, false);
    captureWidget(&win, QStringLiteral("overview_light.png"));
    win.switchToPage(1, false);
    captureWidget(&win, QStringLiteral("battery_light.png"));
    win.switchToPage(2, false);
    captureWidget(&win, QStringLiteral("processes_light.png"));

    hud.setExpanded(true, false);
    captureWidget(&hud, QStringLiteral("hud_light.png"));

    // Dark mode captures
    zenith::theme::setAppearanceMode(zenith::theme::AppearanceMode::Dark, false);
    app.setStyleSheet(zenith::theme::stylesheet());
    win.applyTheme();
    hud.applyTheme();

    win.switchToPage(0, false);
    captureWidget(&win, QStringLiteral("overview_dark.png"));
    win.switchToPage(1, false);
    captureWidget(&win, QStringLiteral("battery_dark.png"));
    win.switchToPage(2, false);
    captureWidget(&win, QStringLiteral("processes_dark.png"));

    hud.setExpanded(true, false);
    captureWidget(&hud, QStringLiteral("hud_dark.png"));

    sampler.close();
    return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
    Q_INIT_RESOURCE(resources);
    QStringList rawArgs;
    rawArgs.reserve(argc);
    for (int i = 0; i < argc; ++i) {
        rawArgs.append(QString::fromLocal8Bit(argv[i]));
    }

    // Handle privileged --apply-power helper immediately without GUI initialization
    if (argc >= 2 && rawArgs[1] == QStringLiteral("--apply-power")) {
        QCoreApplication coreApp(argc, argv);
        return zenith::PowerController::executePrivilegedApply(rawArgs.mid(2));
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Zenith Monitor — Apple-styled C++ real-time performance & battery monitor"));
    parser.addHelpOption();
    QCommandLineOption bgOpt(QStringLiteral("background"), QStringLiteral("Start in the top HUD / tray without opening the dashboard"));
    QCommandLineOption snapOpt(QStringLiteral("snapshot"), QStringLiteral("Print one JSON snapshot and exit"));
    QCommandLineOption compactOpt(QStringLiteral("compact"), QStringLiteral("With --snapshot, print compact top-HUD JSON"));
    QCommandLineOption quitOpt(QStringLiteral("quit"), QStringLiteral("Ask the running instance to exit"));
    QCommandLineOption previewOpt(QStringLiteral("render-preview"), QStringLiteral("Render preview PNG screenshots to directory and exit"), QStringLiteral("dir"));
    parser.addOption(bgOpt);
    parser.addOption(snapOpt);
    parser.addOption(compactOpt);
    parser.addOption(quitOpt);
    parser.addOption(previewOpt);
    parser.process(rawArgs);

    if (parser.isSet(snapOpt)) {
        return printSnapshot(parser.isSet(compactOpt));
    }

    const QString serverName = QStringLiteral("zenith-monitor-%1").arg(static_cast<qulonglong>(getuid()));
    if (parser.isSet(quitOpt)) {
        QCoreApplication coreApp(argc, argv);
        return zenith::sendToInstance(serverName, "quit") ? 0 : 1;
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Zenith Monitor"));
    app.setApplicationDisplayName(QStringLiteral("Zenith Monitor"));
    app.setOrganizationName(QStringLiteral("ZenithMonitor"));
    app.setDesktopFileName(QLatin1String(zenith::runtime::kAppId));
    app.setQuitOnLastWindowClosed(false);
    app.setStyle(QStringLiteral("Fusion"));
    app.setStyleSheet(zenith::theme::stylesheet());
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/icon.svg")));

    if (parser.isSet(previewOpt)) {
        return renderPreviews(app, parser.value(previewOpt));
    }

    const bool background = parser.isSet(bgOpt);
    if (zenith::sendToInstance(serverName, background ? QByteArray("ping") : QByteArray("show"))) {
        return 0;
    }

    zenith::InstanceServer server(serverName);
    if (!server.startServer()) {
        std::cerr << "Zenith Monitor: 无法创建单实例通信端点\n";
    }

    zenith::ZenithController controller(&app, background);
    QObject::connect(&server, &zenith::InstanceServer::showRequested, &controller, &zenith::ZenithController::showDashboard);
    QObject::connect(&server, &zenith::InstanceServer::quitRequested, &controller, &zenith::ZenithController::quit);
    zenith::installUnixSignalHandlers(&controller);

    const int rc = app.exec();
    server.close();
    return rc;
}
