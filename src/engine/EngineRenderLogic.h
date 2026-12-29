#pragma once
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace lwe {

struct EngineEffects {
    float brightness = 1.0f;
    float contrast = 1.0f;
    float saturation = 1.0f;
    float vignette = 0.0f;
};

class EngineRenderLogic {
public:
    static EngineEffects parseEffectsJson(const QString& json);
    static bool isObjectDisabled(const QString& name, const QStringList& disabled);
    static QString normalizeSceneType(const QString& path, const QString& detectedType);
    static QVariantMap applySwitchCommand(const QVariantMap& state, const QJsonObject& cmd);
};

} // namespace lwe
