#include "EngineRenderLogic.h"
#include <QFileInfo>
#include <QJsonDocument>

namespace lwe {

EngineEffects EngineRenderLogic::parseEffectsJson(const QString& json) {
    EngineEffects fx;
    if (json.trimmed().isEmpty()) return fx;
    const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
    if (o.isEmpty()) return fx;
    if (o.contains("brightness")) fx.brightness = float(o.value("brightness").toDouble(fx.brightness));
    if (o.contains("contrast")) fx.contrast = float(o.value("contrast").toDouble(fx.contrast));
    if (o.contains("saturation")) fx.saturation = float(o.value("saturation").toDouble(fx.saturation));
    if (o.contains("vignette")) fx.vignette = float(o.value("vignette").toDouble(fx.vignette));
    return fx;
}

bool EngineRenderLogic::isObjectDisabled(const QString& name, const QStringList& disabled) {
    for (const QString& d : disabled) {
        if (d.trimmed().compare(name.trimmed(), Qt::CaseInsensitive) == 0) return true;
    }
    return false;
}

QString EngineRenderLogic::normalizeSceneType(const QString& path, const QString& detectedType) {
    if (!detectedType.isEmpty() && detectedType != "unknown") return detectedType;
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "pkg") return "scene";
    return "unknown";
}

QVariantMap EngineRenderLogic::applySwitchCommand(const QVariantMap& state, const QJsonObject& cmd) {
    QVariantMap out = state;
    if (cmd.contains("path")) out["source"] = cmd.value("path").toString();
    if (cmd.contains("muted")) out["muted"] = cmd.value("muted").toBool();
    if (cmd.contains("volume")) out["volume"] = cmd.value("volume").toDouble();
    if (cmd.contains("fps")) out["fps"] = cmd.value("fps").toInt();
    return out;
}

} // namespace lwe
