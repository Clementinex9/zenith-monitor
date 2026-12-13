#include "runtime.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <sys/stat.h>
#include <unistd.h>

namespace zenith::runtime {

QString runtimeDirectory() {
    QString base = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (base.isEmpty()) {
        base = QStringLiteral("/tmp/zenith-monitor-%1").arg(static_cast<qulonglong>(getuid()));
    }
    const QString dirPath = base + QStringLiteral("/zenith-monitor");
    QDir().mkpath(dirPath);
    chmod(dirPath.toUtf8().constData(), 0700);
    return dirPath;
}

void writeRuntimeSnapshot(const MetricSnapshot& snapshot) {
    const QString dir = runtimeDirectory();
    const QString target = dir + QStringLiteral("/snapshot.json");
    const QString temp = dir + QStringLiteral("/.snapshot.json.tmp");

    QFile file(temp);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return;
    }
    const QByteArray data = snapshotToJson(snapshot, true);
    const qint64 written = file.write(data);
    file.close();
    if (written != data.size()) {
        QFile::remove(temp);
        return;
    }
    chmod(temp.toUtf8().constData(), 0600);
    if (::rename(temp.toUtf8().constData(), target.toUtf8().constData()) != 0) {
        QFile::remove(temp);
    }
}

void clearRuntimeSnapshot() {
    QFile::remove(runtimeDirectory() + QStringLiteral("/snapshot.json"));
}

bool shellExtensionActive() {
    const QString marker = runtimeDirectory() + QStringLiteral("/shell-extension.json");
    QFile file(marker);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return false;
    }
    const qint64 pid = doc.object().value(QStringLiteral("pid")).toInteger(-1);
    if (pid <= 0) {
        return false;
    }
    QFile commFile(QStringLiteral("/proc/%1/comm").arg(pid));
    if (!commFile.open(QIODevice::ReadOnly)) {
        return false;
    }
    return QString::fromUtf8(commFile.readAll()).trimmed() == QStringLiteral("gnome-shell");
}

QString autostartPath() {
    QString configHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (configHome.isEmpty()) {
        configHome = QDir::homePath() + QStringLiteral("/.config");
    }
    return configHome + QStringLiteral("/autostart/") + QLatin1String(kDesktopId);
}

bool autostartEnabled() {
    return QFileInfo::exists(autostartPath());
}

bool setAutostart(bool enabled) {
    const QString target = autostartPath();
    if (!enabled) {
        return !QFileInfo::exists(target) || QFile::remove(target);
    }

    QFileInfo info(target);
    QDir().mkpath(info.absolutePath());

    QString execBin = QStringLiteral("zenith-monitor");
    const QString appPath = QCoreApplication::applicationFilePath();
    if (!appPath.isEmpty() && appPath.startsWith(QDir::homePath())) {
        execBin = appPath;
    }

    const QByteArray content = QStringLiteral(
                                   "[Desktop Entry]\n"
                                   "Type=Application\n"
                                   "Name=Zenith Monitor\n"
                                   "Comment=Ubuntu real-time performance monitor\n"
                                   "Exec=%1 --background\n"
                                   "Icon=io.github.zenithmonitor.ZenithMonitor\n"
                                   "Terminal=false\n"
                                   "X-GNOME-Autostart-enabled=true\n")
                                   .arg(execBin)
                                   .toUtf8();

    QFile file(target);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const qint64 written = file.write(content);
    file.close();
    return written == content.size();
}

}  // namespace zenith::runtime
