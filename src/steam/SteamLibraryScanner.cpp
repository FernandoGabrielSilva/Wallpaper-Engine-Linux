#include "steam/SteamLibraryScanner.h"
#include "core/Logger.h"
#include <QDir>
#include <QFileInfo>

namespace lwe {

SteamLibraryScanner::SteamLibraryScanner(QStringList workshopRoots)
    : m_roots(std::move(workshopRoots)) {}

bool SteamLibraryScanner::looksLikeWallpaperDir(const QString& path) {
    const QDir dir(path);
    return dir.exists() && QFileInfo::exists(dir.filePath("project.json"));
}

QVector<WallpaperProject> SteamLibraryScanner::scan() const {
    QVector<WallpaperProject> out;
    for (const QString& root : m_roots) {
        const QDir dir(root);
        if (!dir.exists()) {
            Logger::warn("steam", "workshop root not found (skipping): " + root);
            continue;
        }
        Logger::info("steam", "scanning workshop root: " + root);
        const auto entries = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto& entry : entries) {
            if (!looksLikeWallpaperDir(entry.absoluteFilePath())) continue;
            auto project = WallpaperProject::fromProjectJson(entry.absoluteFilePath(), true);
            if (project.type == WallpaperType::Application) {
                Logger::info("steam", "skipping unsupported application wallpaper: " + project.path);
                continue;
            }
            if (project.valid) out.push_back(std::move(project));
        }
        Logger::info("steam", "found " + QString::number(out.size()) + " wallpaper(s) so far");
    }
    return out;
}

} // namespace lwe
