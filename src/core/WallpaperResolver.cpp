#include "core/WallpaperResolver.h"
#include "core/PkgMaterializer.h"
#include "core/WallpaperProperties.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace lwe {

static WallpaperType typeFromExtension(const QString& path) {
    const QString ext = QFileInfo(path).suffix().trimmed().toLower();
    if (ext == "mp4" || ext == "webm" || ext == "mkv" || ext == "avi" || ext == "mov") return WallpaperType::Video;
    if (ext == "html" || ext == "htm") return WallpaperType::Web;
    if (ext == "pkg") return WallpaperType::Scene;
    if (ext == "jpg" || ext == "jpeg" || ext == "png" || ext == "gif" || ext == "bmp" || ext == "webp") return WallpaperType::Image;
    if (ext == "json") return WallpaperType::Scene;
    if (ext == "exe") return WallpaperType::Application;
    return WallpaperType::Unknown;
}

static QString normalizeAbs(const QString& path) {
    return QFileInfo(path).absoluteFilePath();
}

QString WallpaperResolver::projectJsonFor(const QString& path) {
    const QFileInfo info(path);
    if (!info.exists()) return {};
    if (info.isDir()) {
        const QString pj = QDir(info.absoluteFilePath()).filePath("project.json");
        return QFileInfo::exists(pj) ? normalizeAbs(pj) : QString();
    }
    if (info.suffix().compare("pkg", Qt::CaseInsensitive) == 0) {
        QString err;
        const QString dir = PkgMaterializer::materialize(info.absoluteFilePath(), &err);
        if (dir.isEmpty()) return {};
        const QString pj = QDir(dir).filePath("project.json");
        return QFileInfo::exists(pj) ? normalizeAbs(pj) : QString();
    }
    if (info.fileName().compare("project.json", Qt::CaseInsensitive) == 0)
        return normalizeAbs(info.absoluteFilePath());
    const QString sibling = QDir(info.absolutePath()).filePath("project.json");
    if (QFileInfo::exists(sibling)) return normalizeAbs(sibling);
    return {};
}

ResolvedWallpaper WallpaperResolver::resolve(const QString& path) {
    ResolvedWallpaper out;
    out.sourcePath = path;
    const QFileInfo info(path);
    if (!info.exists()) {
        out.reason = "path does not exist";
        return out;
    }

    if (info.isDir()) {
        out.projectDir = normalizeAbs(info.absoluteFilePath());
        const QString pj = QDir(out.projectDir).filePath("project.json");
        if (!QFileInfo::exists(pj)) {
            out.reason = "project.json not found";
            return out;
        }
        out.projectJson = normalizeAbs(pj);
        const WallpaperProject project = WallpaperProject::fromProjectJson(out.projectDir, false);
        out.type = project.type;
        out.mainFile = project.file;
        if (!project.file.isEmpty()) out.absoluteMainFile = normalizeAbs(QDir(out.projectDir).filePath(project.file));
        if (out.absoluteMainFile.isEmpty() || !QFileInfo::exists(out.absoluteMainFile)) {
            out.reason = "main file not found";
            out.valid = false;
            return out;
        }
        out.valid = project.valid || out.type != WallpaperType::Unknown;
        if (!out.valid) out.reason = "unsupported wallpaper project";
        return out;
    }

    // File path.
    if (info.suffix().compare("pkg", Qt::CaseInsensitive) == 0) {
        QString err;
        const QString dir = PkgMaterializer::materialize(info.absoluteFilePath(), &err);
        if (dir.isEmpty()) {
            out.reason = err.isEmpty() ? "failed to materialize pkg" : err;
            out.type = WallpaperType::Scene;
            return out;
        }
        out.projectDir = normalizeAbs(dir);
        const QString pj = QDir(out.projectDir).filePath("project.json");
        if (!QFileInfo::exists(pj)) {
            out.type = WallpaperType::Scene;
            out.reason = "project.json not found in pkg";
            return out;
        }
        out.projectJson = normalizeAbs(pj);
        const WallpaperProject project = WallpaperProject::fromProjectJson(out.projectDir, false);
        out.type = project.type == WallpaperType::Unknown ? WallpaperType::Scene : project.type;
        out.mainFile = project.file;
        if (!project.file.isEmpty()) out.absoluteMainFile = normalizeAbs(QDir(out.projectDir).filePath(project.file));
        out.valid = !out.absoluteMainFile.isEmpty() && QFileInfo::exists(out.absoluteMainFile);
        if (!out.valid && out.reason.isEmpty()) out.reason = "main file not found in pkg";
        return out;
    }
    if (info.fileName().compare("project.json", Qt::CaseInsensitive) == 0) {
        out.projectDir = normalizeAbs(info.absolutePath());
        out.projectJson = normalizeAbs(info.absoluteFilePath());
        const WallpaperProject project = WallpaperProject::fromProjectJson(out.projectDir, false);
        out.type = project.type;
        out.mainFile = project.file;
        if (!project.file.isEmpty()) out.absoluteMainFile = normalizeAbs(QDir(out.projectDir).filePath(project.file));
        out.valid = !out.absoluteMainFile.isEmpty() && QFileInfo::exists(out.absoluteMainFile);
        if (!out.valid) out.reason = "main file not found";
        return out;
    }

    out.projectDir = normalizeAbs(info.absolutePath());
    out.projectJson = projectJsonFor(info.absoluteFilePath());
    out.mainFile = info.fileName();
    out.absoluteMainFile = normalizeAbs(info.absoluteFilePath());
    out.type = typeFromExtension(info.absoluteFilePath());

    if (!out.projectJson.isEmpty()) {
        const WallpaperProject project = WallpaperProject::fromProjectJson(out.projectDir, false);
        // If project.json points to this same file (or same dir), prefer its type.
        if (!project.file.isEmpty()) {
            const QString projectMain = normalizeAbs(QDir(out.projectDir).filePath(project.file));
            if (projectMain == out.absoluteMainFile && project.type != WallpaperType::Unknown)
                out.type = project.type;
        } else if (project.type != WallpaperType::Unknown) {
            out.type = project.type;
        }
    }

    out.valid = out.type != WallpaperType::Unknown && QFileInfo::exists(out.absoluteMainFile);
    if (!out.valid && out.reason.isEmpty()) out.reason = "unsupported wallpaper file";
    return out;
}

QMap<QString, QString> WallpaperResolver::propertyDefaultsFor(const QString& path) {
    QMap<QString, QString> defaults;
    const QString pj = projectJsonFor(path);
    if (pj.isEmpty()) return defaults;
    WallpaperProperties props;
    if (!props.loadProject(pj)) return defaults;
    const auto defs = props.all();
    for (const auto& def : defs) {
        defaults.insert(def.key, def.value);
    }
    return defaults;
}

} // namespace lwe
