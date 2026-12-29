#include "core/AutostartManager.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace lwe {

QString AutostartManager::autostartDir() {
    const QString override = qEnvironmentVariable("LWE_AUTOSTART_DIR");
    if (!override.isEmpty()) return override;
    return QDir(qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + "/.config")).filePath("autostart");
}

QString AutostartManager::desktopFilePath() {
    return QDir(autostartDir()).filePath("linux-wallpaper-engine.desktop");
}

bool AutostartManager::isEnabled() {
    return QFileInfo::exists(desktopFilePath());
}

static QString quoteExecPath(const QString& exe) {
    QString escaped = exe;
    escaped.replace("\"", "\\\"");
    return "\"" + escaped + "\"";
}

QString AutostartManager::buildDesktopContent(bool startInBackground, const QString& executablePath) {
    QString exec = quoteExecPath(executablePath) + " --autostart";
    if (startInBackground) exec += " --hidden";
    QString content;
    content += "[Desktop Entry]\n";
    content += "Type=Application\n";
    content += "Name=Linux Wallpaper Engine\n";
    content += "Comment=Apply Wallpaper Engine wallpapers on Linux\n";
    content += "Exec=" + exec + "\n";
    content += "Icon=linux-wallpaper-engine\n";
    content += "Terminal=false\n";
    content += "X-GNOME-Autostart-enabled=true\n";
    content += "Categories=Utility;\n";
    return content;
}

bool AutostartManager::setEnabled(bool enabled, bool startInBackground, const QString& executablePath) {
    const QString path = desktopFilePath();
    if (!enabled) {
        if (!QFileInfo::exists(path)) return true;
        return QFile::remove(path);
    }
    QDir().mkpath(autostartDir());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    const QByteArray bytes = buildDesktopContent(startInBackground, executablePath).toUtf8();
    if (file.write(bytes) != bytes.size()) return false;
    return file.commit();
}

} // namespace lwe
