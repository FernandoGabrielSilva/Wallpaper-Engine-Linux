#pragma once
#include "backend/ControlClient.h"
#include "core/Config.h"
#include <QString>
#include <QStringList>

namespace lwe {

struct LaunchOptions {
    QString wallpaperPath;
    QString screenRoot;     // empty = windowed
    QString layer = "background"; // Wayland layer
    QString scaling = "fit";
    int fps = 0;
    int volume = 100;
    bool muted = false;
    bool noAudioProcessing = false;
    QString audioDevice;
    QString transition = "fade";
    int transitionDurationMs = 1000;
    QString transitionMode = "freeze";
    QVariantMap properties;
};

class EngineBackend {
public:
    explicit EngineBackend(AppConfig config);

    QString binary() const { return m_config.engineBinary; }
    bool isAvailable(QString* reason = nullptr) const;

    QStringList buildArgs(const LaunchOptions& opt) const;
    EngineSwitchRequest toSwitchRequest(const LaunchOptions& opt) const;
    QString controlKeyFor(const LaunchOptions& opt) const;

    const AppConfig& config() const { return m_config; }
    void setConfig(const AppConfig& cfg) { m_config = cfg; }

private:
    AppConfig m_config;
};

} // namespace lwe
