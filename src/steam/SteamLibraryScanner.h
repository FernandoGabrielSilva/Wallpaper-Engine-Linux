#pragma once
#include "core/WallpaperProject.h"
#include <QStringList>
#include <QVector>

namespace lwe {

class SteamLibraryScanner {
public:
    explicit SteamLibraryScanner(QStringList workshopRoots = {});

    // Scans configured roots. Read-only; never modifies workshop files.
    QVector<WallpaperProject> scan() const;
    QStringList roots() const { return m_roots; }

    static bool looksLikeWallpaperDir(const QString& path);

private:
    QStringList m_roots;
};

} // namespace lwe
