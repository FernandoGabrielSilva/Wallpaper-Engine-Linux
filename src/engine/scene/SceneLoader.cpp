#include "SceneLoader.h"
#include <QJsonDocument>
#include <algorithm>

namespace lwe {

static QStringList splitVec(const QJsonValue& v) {
    if (v.isArray()) { QStringList out; for (const auto& it : v.toArray()) out << it.toVariant().toString(); return out; }
    return v.toString().trimmed().split(' ', Qt::SkipEmptyParts);
}
static double vecN(const QJsonValue& v, int idx, double def=0.0) {
    const QStringList parts = splitVec(v);
    if (idx < 0 || idx >= parts.size()) return def;
    bool ok=false; const double n = parts[idx].toDouble(&ok); return ok ? n : def;
}

ScenePoint SceneLoader::mapOriginToItem(double originX, double originY, double sizeX, double sizeY,
                                        double scaleX, double scaleY, double sceneWidth, double sceneHeight) {
    const double w = sizeX * scaleX;
    const double h = sizeY * scaleY;
    // WE origin is center in scene space, Y-up. Qt item is top-left, Y-down.
    return { originX - w / 2.0, (sceneHeight - originY) - h / 2.0 };
}

double SceneLoader::sampleScalarKeyframes(const QJsonArray& frames, double timeSeconds, double defaultValue) {
    if (frames.isEmpty()) return defaultValue;
    struct K { double t=0; double v=0; };
    QVector<K> ks;
    for (const auto& v : frames) {
        const QJsonObject o = v.toObject();
        K k;
        k.t = o.value("time").toDouble(0.0);
        if (o.value("value").isDouble()) k.v = o.value("value").toDouble();
        else k.v = vecN(o.value("value"), 0, defaultValue);
        ks.push_back(k);
    }
    std::sort(ks.begin(), ks.end(), [](auto a, auto b){ return a.t < b.t; });
    if (timeSeconds <= ks.first().t) return ks.first().v;
    if (timeSeconds >= ks.last().t) return ks.last().v;
    for (int i=0;i+1<ks.size();++i) {
        if (timeSeconds >= ks[i].t && timeSeconds <= ks[i+1].t) {
            const double span = ks[i+1].t - ks[i].t;
            if (span <= 0.000001) return ks[i+1].v;
            const double a = (timeSeconds - ks[i].t) / span;
            return ks[i].v + (ks[i+1].v - ks[i].v) * a;
        }
    }
    return ks.last().v;
}

SceneDocument SceneLoader::load(const QByteArray& sceneJsonBytes, const QVariantMap& projectProperties) {
    SceneDocument doc;
    const QJsonObject root = QJsonDocument::fromJson(sceneJsonBytes).object();
    const QJsonArray objects = root.value("objects").toArray();

    double maxX = 1920, maxY = 1080;
    for (const auto& v : objects) {
        const QJsonObject o = v.toObject();
        const double ox = vecN(o.value("origin"), 0, 0);
        const double oy = vecN(o.value("origin"), 1, 0);
        const double w = vecN(o.value("size"), 0, 0) * vecN(o.value("scale"), 0, 1);
        const double h = vecN(o.value("size"), 1, 0) * vecN(o.value("scale"), 1, 1);
        maxX = std::max(maxX, ox + w/2.0);
        maxY = std::max(maxY, oy + h/2.0);
    }
    doc.width = (maxX > 1900 && maxX < 1940) ? 1920 : std::max(1.0, maxX);
    doc.height = (maxY > 1060 && maxY < 1100) ? 1080 : std::max(1.0, maxY);

    for (const auto& v : objects) {
        const QJsonObject o = v.toObject();
        SceneLayer layer;
        layer.id = QString::number(o.value("id").toInt());
        layer.name = o.value("name").toString();
        layer.image = o.value("image").toString();
        layer.originX = vecN(o.value("origin"), 0, 0);
        layer.originY = vecN(o.value("origin"), 1, 0);
        layer.sizeX = vecN(o.value("size"), 0, 0);
        layer.sizeY = vecN(o.value("size"), 1, 0);
        layer.scaleX = vecN(o.value("scale"), 0, 1);
        layer.scaleY = vecN(o.value("scale"), 1, 1);
        layer.alpha = o.value("alpha").toDouble(1.0);

        const QJsonValue vis = o.value("visible");
        if (vis.isBool()) layer.visible = vis.toBool(true);
        else if (vis.isObject()) {
            const QJsonObject vo = vis.toObject();
            const QString userKey = vo.value("user").toString();
            const bool def = vo.value("value").toBool(true);
            if (!userKey.isEmpty() && projectProperties.contains(userKey)) {
                layer.visible = projectProperties.value(userKey).toBool();
            } else {
                layer.visible = def;
            }
        } else {
            layer.visible = true;
        }
        doc.layers.push_back(layer);
    }
    return doc;
}

} // namespace lwe
