#include "SceneDocument.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace lwe {

static QStringList splitVec(const QJsonValue& v) {
    if (v.isArray()) {
        QStringList out;
        for (const auto& it : v.toArray()) out << it.toVariant().toString();
        return out;
    }
    return v.toString().trimmed().split(' ', Qt::SkipEmptyParts);
}
static double vecN(const QJsonValue& v, int idx, double def=0.0) {
    const QStringList parts = splitVec(v);
    if (idx < 0 || idx >= parts.size()) return def;
    bool ok=false; const double n = parts[idx].toDouble(&ok); return ok ? n : def;
}

static QString resolveTextureFile(const QString& sceneDir, const QString& materialPath) {
    // materialPath like materials/dark000.json
    QFile f(QDir(sceneDir).filePath(materialPath));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject mat = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonArray passes = mat.value("passes").toArray();
    for (const auto& p : passes) {
        const QJsonArray textures = p.toObject().value("textures").toArray();
        for (const auto& t : textures) {
            const QString name = t.toString().trimmed();
            if (name.isEmpty()) continue;
            // try materials/<name>.tex/png/jpg
            const QString base = QDir(sceneDir).filePath("materials/" + name);
            for (const QString& ext : {".tex", ".png", ".jpg", ".jpeg", ".gif", ".webp"}) {
                if (QFileInfo::exists(base + ext)) return QFileInfo(base + ext).absoluteFilePath();
            }
            // sometimes texture already has ext or relative path
            const QString direct = QDir(sceneDir).filePath(name);
            if (QFileInfo::exists(direct)) return QFileInfo(direct).absoluteFilePath();
            if (QFileInfo::exists(base)) return QFileInfo(base).absoluteFilePath();
        }
    }
    return {};
}

static QString resolveObjectImage(const QString& sceneDir, const QJsonObject& obj) {
    const QString image = obj.value("image").toString().trimmed();
    if (image.isEmpty()) return {};
    const QString direct = QDir(sceneDir).filePath(image);
    if (QFileInfo::exists(direct)) {
        // image can be model json
        if (direct.endsWith(".json", Qt::CaseInsensitive)) {
            QFile mf(direct);
            if (mf.open(QIODevice::ReadOnly)) {
                const QJsonObject model = QJsonDocument::fromJson(mf.readAll()).object();
                const QString mat = model.value("material").toString().trimmed();
                if (!mat.isEmpty()) return resolveTextureFile(sceneDir, mat);
            }
            return {};
        }
        return QFileInfo(direct).absoluteFilePath();
    }
    return {};
}

bool SceneFileLoader::load(const QString& sceneJsonPath, QString* error) {
    m_layers.clear();
    QFile f(sceneJsonPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("cannot open scene.json: ") + f.errorString();
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QString sceneDir = QFileInfo(sceneJsonPath).absolutePath();

    // Infer scene size from objects extents.
    double maxX = 1920, maxY = 1080;
    const QJsonArray objects = root.value("objects").toArray();
    for (const auto& v : objects) {
        const QJsonObject o = v.toObject();
        const double ox = vecN(o.value("origin"), 0, 0);
        const double oy = vecN(o.value("origin"), 1, 0);
        const double sx = vecN(o.value("scale"), 0, 1);
        const double sy = vecN(o.value("scale"), 1, 1);
        const double w = vecN(o.value("size"), 0, 0) * sx;
        const double h = vecN(o.value("size"), 1, 0) * sy;
        maxX = std::max(maxX, ox + w/2.0);
        maxY = std::max(maxY, oy + h/2.0);
    }
    // Round to common sizes
    if (maxX > 1900 && maxX < 1940) m_sceneWidth = 1920; else m_sceneWidth = std::max(1.0, maxX);
    if (maxY > 1060 && maxY < 1100) m_sceneHeight = 1080; else m_sceneHeight = std::max(1.0, maxY);

    for (const auto& v : objects) {
        const QJsonObject o = v.toObject();
        const QString name = o.value("name").toString();
        const double ox = vecN(o.value("origin"), 0, 0);
        const double oy = vecN(o.value("origin"), 1, 0);
        const double sx = vecN(o.value("scale"), 0, 1);
        const double sy = vecN(o.value("scale"), 1, 1);
        const double w = vecN(o.value("size"), 0, 0) * sx;
        const double h = vecN(o.value("size"), 1, 0) * sy;
        if (w <= 0 || h <= 0) continue;

        SceneLayer layer;
        layer.name = name;
        layer.imageFile = resolveObjectImage(sceneDir, o);
        layer.width = w;
        layer.height = h;
        // WE coords: origin is center, y goes up. Map to Qt (y down).
        layer.x = ox - w / 2.0;
        layer.y = (m_sceneHeight - oy) - h / 2.0;
        layer.opacity = o.contains("alpha") ? o.value("alpha").toDouble(1.0) : 1.0;
        // Angles are in radians in WE scene files (x,y,z) - use z for 2D rotation.
        layer.rotation = vecN(o.value("angles"), 2, 0.0) * 180.0 / 3.14159265358979323846;
        // Size already bakes scale; keep visual scale neutral.
        layer.scale = 1.0;

        const QJsonValue vis = o.value("visible");
        if (vis.isBool()) layer.visible = vis.toBool(true);
        else if (vis.isObject()) layer.visible = vis.toObject().value("value").toBool(true); // default value; property binding later
        else layer.visible = true;

        m_layers.push_back(layer);
    }
    return true;
}

} // namespace lwe
