#include "core/WallpaperProject.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace lwe {

QString wallpaperTypeName(WallpaperType type) {
    switch (type) {
    case WallpaperType::Scene: return "scene";
    case WallpaperType::Video: return "video";
    case WallpaperType::Web: return "web";
    case WallpaperType::Application: return "application";
    case WallpaperType::Image: return "image";
    case WallpaperType::Unknown: return "unknown";
    }
    return "unknown";
}

WallpaperType wallpaperTypeFromString(const QString& s) {
    const QString t = s.trimmed().toLower();
    if (t == "scene") return WallpaperType::Scene;
    if (t == "video") return WallpaperType::Video;
    if (t == "web") return WallpaperType::Web;
    if (t == "application") return WallpaperType::Application;
    if (t == "image" || t == "gif") return WallpaperType::Image;
    return WallpaperType::Unknown;
}

static QString findPreview(const QDir& dir, const QJsonObject& obj) {
    const QString fromJson = obj.value("preview").toString();
    if (!fromJson.isEmpty()) {
        const QString p = dir.filePath(fromJson);
        if (QFileInfo::exists(p)) return p;
    }
    const QStringList candidates = {"preview.jpg", "preview.png", "preview.gif", "preview.jpeg"};
    for (const auto& c : candidates) {
        const QString p = dir.filePath(c);
        if (QFileInfo::exists(p)) return p;
    }
    return {};
}

WallpaperProject WallpaperProject::fromProjectJson(const QString& projectDir, bool workshop) {
    WallpaperProject p;
    p.path = QFileInfo(projectDir).absoluteFilePath();
    p.isWorkshop = workshop;
    p.id = QDir(projectDir).dirName();

    const QString projectFile = QDir(projectDir).filePath("project.json");
    QFile f(projectFile);
    if (!f.open(QIODevice::ReadOnly)) {
        // Not a valid WE project folder; may still be a direct video file.
        return p;
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return p;
    const QJsonObject o = doc.object();

    p.title = o.value("title").toString();
    p.description = o.value("description").toString();
    // "author" is not always present; workshop metadata sometimes uses other fields.
    p.author = o.value("author").toString();
    p.file = o.value("file").toString();
    p.type = wallpaperTypeFromString(o.value("type").toString());
    p.contentRating = o.value("contentrating").toString();
    p.preview = findPreview(QDir(projectDir), o);

    const auto tags = o.value("tags").toArray();
    for (const auto& t : tags) {
        const QString s = t.toString().trimmed();
        if (!s.isEmpty()) p.tags.push_back(s);
    }

    // Fallback type detection from main file.
    if (p.type == WallpaperType::Unknown && !p.file.isEmpty()) {
        const QString lower = p.file.toLower();
        if (lower.endsWith(".mp4") || lower.endsWith(".webm") || lower.endsWith(".mkv") || lower.endsWith(".avi") || lower.endsWith(".mov"))
            p.type = WallpaperType::Video;
        else if (lower.endsWith(".html") || lower.endsWith(".htm"))
            p.type = WallpaperType::Web;
        else if (lower.endsWith(".json") || lower.endsWith(".pkg"))
            p.type = WallpaperType::Scene;
        else if (lower.endsWith(".exe"))
            p.type = WallpaperType::Application;
    }

    p.valid = !p.title.isEmpty() || !p.file.isEmpty() || QFileInfo::exists(QDir(projectDir).filePath("scene.json"));
    if (p.title.isEmpty()) p.title = p.id;
    return p;
}

QJsonObject WallpaperProject::toJson() const {
    QJsonObject o;
    o["id"] = id;
    o["path"] = path;
    o["title"] = title;
    o["description"] = description;
    o["author"] = author;
    o["preview"] = preview;
    o["file"] = file;
    o["type"] = wallpaperTypeName(type);
    o["contentrating"] = contentRating;
    o["is_workshop"] = isWorkshop;
    o["valid"] = valid;
    QJsonArray arr;
    for (const auto& t : tags) arr.append(t);
    o["tags"] = arr;
    return o;
}

} // namespace lwe
