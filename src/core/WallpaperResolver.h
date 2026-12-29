#pragma once
#include "core/WallpaperProject.h"
#include <QMap>
#include <QString>

namespace lwe {

struct ResolvedWallpaper {
    QString sourcePath;
    QString projectDir;
    QString projectJson;
    QString mainFile;
    QString absoluteMainFile;
    WallpaperType type = WallpaperType::Unknown;
    bool valid = false;
    QString reason;
};

class WallpaperResolver {
public:
    static ResolvedWallpaper resolve(const QString& path);
    static QString projectJsonFor(const QString& path);
    static QMap<QString, QString> propertyDefaultsFor(const QString& path);
};

} // namespace lwe
