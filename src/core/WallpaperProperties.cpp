#include "core/WallpaperProperties.h"
#include "core/Logger.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace lwe {

QString WallpaperProperties::valueAsString(const QJsonValue& value) {
    if (value.isString()) return value.toString();
    if (value.isBool()) return value.toBool() ? "true" : "false";
    if (value.isDouble()) return QString::number(value.toDouble(), 'g', 17);
    return {};
}

QString WallpaperProperties::valueForType(const QString& type, const QJsonValue& value) {
    const QString t = type.trimmed().toLower();
    if (t == "text" && !value.isString()) return QString(); // editor label, not a value
    return valueAsString(value);
}

bool WallpaperProperties::loadProject(const QString& projectJsonPath) {
    m_defs.clear();
    QFile f(projectJsonPath);
    if (!f.open(QIODevice::ReadOnly)) {
        Logger::warn("properties", "cannot open project.json: " + projectJsonPath);
        return false;
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return false;
    const QJsonObject general = doc.object().value("general").toObject();
    const QJsonObject props = general.value("properties").toObject();
    for (auto it = props.begin(); it != props.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        if (o.isEmpty()) continue;
        WallpaperPropertyDef def;
        def.key = it.key();
        def.type = o.value("type").toString();
        const QString t = def.type.trimmed().toLower();
        if (t == "group" || t == "text") continue; // layout labels, not editable values
        def.label = o.value("text").toString();
        def.condition = o.value("condition").toString();
        def.min = o.value("min").toDouble(0.0);
        def.max = o.value("max").toDouble(0.0);
        def.step = o.value("step").toDouble(0.0);
        def.value = valueForType(def.type, o.value("value"));
        const QJsonArray options = o.value("options").toArray();
        for (const auto& opt : options) {
            const QJsonObject oo = opt.toObject();
            def.options.push_back({valueAsString(oo.value("value")), valueAsString(oo.value("label"))});
        }
        m_defs.push_back(std::move(def));
    }
    Logger::info("properties", "loaded " + QString::number(m_defs.size()) + " property definition(s) from " + projectJsonPath);
    return true;
}

} // namespace lwe
