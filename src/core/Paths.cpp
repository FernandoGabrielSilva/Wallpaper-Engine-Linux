#include "core/Paths.h"
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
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

QStringList Paths::parseLibraryFolders(const QByteArray& vdf) {
    QStringList paths;
    static const QRegularExpression pairRe(R"VDF("([^"\\]*)"\s+"((?:[^"\\]|\\.)*)")VDF");
    const QStringList lines = QString::fromUtf8(vdf).split('\n');
    for (const QString& line : lines) {
        const auto m = pairRe.match(line);
        if (!m.hasMatch()) continue;
        if (m.captured(1).compare("path", Qt::CaseInsensitive) != 0) continue;
        QString value = m.captured(2);
        value.replace(R"(\\)", "\\").replace(R"(\")", "\"");
        value = value.trimmed();
        if (!value.isEmpty() && !paths.contains(value)) paths.append(value);
    }
    return paths;
}

QStringList Paths::defaultWorkshopRoots() {
    QStringList libraries;
    const QString primary = defaultSteamRoot();
    libraries.append(primary);
    const QStringList vdfFiles = {
        QDir(primary).filePath("steamapps/libraryfolders.vdf"),
        QDir::homePath() + "/.steam/steam/steamapps/libraryfolders.vdf",
    };
    for (const QString& vdf : vdfFiles) {
        QFile f(vdf);
        if (!f.open(QIODevice::ReadOnly)) continue;
        for (const auto& lib : parseLibraryFolders(f.readAll())) {
            if (!libraries.contains(lib)) libraries.append(lib);
        }
    }
    QStringList roots;
    for (const auto& lib : libraries) {
        const QString root = QDir(lib).filePath("steamapps/workshop/content/431960");
        if (!roots.contains(root)) roots.append(root);
    }
    return roots;
}

QString Paths::findAssetsDirIn(const QStringList& roots) {
    for (const QString& root : roots) {
        if (root.isEmpty()) continue;
        const QString candidate = QDir(root).filePath("steamapps/common/wallpaper_engine/assets");
        if (QDir(candidate).exists()) return candidate;
    }
    return {};
}

QString Paths::defaultAssetsDir() {
    QStringList libraries;
    const QString primary = defaultSteamRoot();
    libraries.append(primary);
    const QStringList vdfFiles = {
        QDir(primary).filePath("steamapps/libraryfolders.vdf"),
        QDir::homePath() + "/.steam/steam/steamapps/libraryfolders.vdf",
    };
    for (const QString& vdf : vdfFiles) {
        QFile f(vdf);
        if (!f.open(QIODevice::ReadOnly)) continue;
        for (const auto& lib : parseLibraryFolders(f.readAll())) {
            if (!libraries.contains(lib)) libraries.append(lib);
        }
    }
    const QString found = findAssetsDirIn(libraries);
    if (!found.isEmpty()) return found;
    const QString local = QDir(primary).filePath("steamapps/common/wallpaper_engine/assets");
    if (QDir(local).exists()) return local;
    return {};
}

} // namespace lwe
