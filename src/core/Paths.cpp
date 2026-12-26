#include "core/Paths.h"
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace lwe {

static QString xdgOr(const char* env, const QString& fallback) {
    const QString v = qEnvironmentVariable(env);
    if (!v.isEmpty()) return v;
    return fallback;
}

QString Paths::configDir() {
    return QDir(xdgOr("XDG_CONFIG_HOME", QDir::homePath() + "/.config")).filePath("linux-wallpaper-engine");
}
QString Paths::configFile() {
    const QString override = qEnvironmentVariable("LWE_CONFIG_FILE");
    if (!override.isEmpty()) return override;
    return QDir(configDir()).filePath("config.json");
}
QString Paths::dataDir() {
    return QDir(xdgOr("XDG_DATA_HOME", QDir::homePath() + "/.local/share")).filePath("linux-wallpaper-engine");
}
QString Paths::cacheDir() {
    return QDir(xdgOr("XDG_CACHE_HOME", QDir::homePath() + "/.cache")).filePath("linux-wallpaper-engine");
}
QString Paths::runtimeDir() {
    const QString run = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!run.isEmpty()) return QDir(run).filePath("linux-wallpaper-engine");
    return "/tmp/linux-wallpaper-engine";
}
QString Paths::controlSocketDir() {
    const QString run = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!run.isEmpty()) return QDir(run).filePath("linux-wallpaperengine");
    return "/tmp/linux-wallpaperengine";
}
QString Paths::controlSocketPath(const QString& key) {
    return QDir(controlSocketDir()).filePath(key + ".sock");
}

QString Paths::defaultEngineBinary() {
    // Prefer the known local build when present; otherwise rely on PATH.
    const QString local = QDir::homePath() + "/Aplicativos/linux-wallpaperengine-mpris/bin/release/linux-wallpaperengine";
    if (QFileInfo::exists(local) && QFileInfo(local).isExecutable()) return local;
    const QString inPath = QStandardPaths::findExecutable("linux-wallpaperengine");
    if (!inPath.isEmpty()) return inPath;
    return local; // return the expected path even if missing, for diagnostics
}

QString Paths::defaultSteamRoot() {
    return QDir::homePath() + "/.local/share/Steam";
}

QStringList Paths::defaultWorkshopRoots() {
    // Default Wallpaper Engine workshop content dir; additional library roots can be added later.
    return {QDir(defaultSteamRoot()).filePath("steamapps/workshop/content/431960")};
}

} // namespace lwe
