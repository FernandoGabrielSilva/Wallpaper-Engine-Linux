#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace lwe {

enum class WallpaperType { Unknown, Scene, Video, Web, Application, Image };

QString wallpaperTypeName(WallpaperType type);
WallpaperType wallpaperTypeFromString(const QString& s);

struct WallpaperProject {
    QString id;           // workshop id (folder name) or generated
    QString path;         // absolute path to project folder/file
    QString title;
    QString description;
    QString author;
    QString preview;      // absolute path to preview image/gif if found
    QString file;         // main file (e.g. scene.json, video.mp4, index.html)
    WallpaperType type = WallpaperType::Unknown;
    QStringList tags;
    QString contentRating;
    bool isWorkshop = false;
    bool valid = false;

    static WallpaperProject fromProjectJson(const QString& projectDir, bool workshop = false);
    QJsonObject toJson() const;
};

} // namespace lwe
