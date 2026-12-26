#include "backend/EngineBackend.h"
#include <QFileInfo>

namespace lwe {

EngineBackend::EngineBackend(AppConfig config) : m_config(std::move(config)) {}

bool EngineBackend::isAvailable(QString* reason) const {
    const QFileInfo fi(m_config.engineBinary);
    if (!fi.exists()) {
        if (reason) *reason = QStringLiteral("engine binary not found: ") + m_config.engineBinary;
        return false;
    }
    if (!fi.isExecutable()) {
        if (reason) *reason = QStringLiteral("engine binary is not executable: ") + m_config.engineBinary;
        return false;
    }
    if (reason) reason->clear();
    return true;
}

QStringList EngineBackend::buildArgs(const LaunchOptions& opt) const {
    QStringList args;
    if (!m_config.assetsDir.isEmpty()) {
        args << "--assets-dir" << m_config.assetsDir;
    }
    args << opt.wallpaperPath;
    if (!opt.screenRoot.isEmpty()) {
        args << "--screen-root" << opt.screenRoot;
        args << "--layer" << (opt.layer.isEmpty() ? QStringLiteral("background") : opt.layer);
    }
    if (!opt.scaling.isEmpty()) args << "--scaling" << opt.scaling;
    if (opt.fps > 0) args << "--fps" << QString::number(opt.fps);
    if (opt.muted) args << "--silent";
    else if (opt.volume != 100) args << "--volume" << QString::number(opt.volume);
    if (opt.noAudioProcessing) args << "--no-audio-processing";
    if (!opt.audioDevice.isEmpty()) args << "--audio-device" << opt.audioDevice;
    if (!opt.transition.isEmpty()) args << "--transition" << opt.transition;
    if (opt.transitionDurationMs > 0) args << "--transition-duration" << QString::number(opt.transitionDurationMs);
    if (!opt.transitionMode.isEmpty()) args << "--transition-mode" << opt.transitionMode;

    for (auto it = opt.properties.constBegin(); it != opt.properties.constEnd(); ++it) {
        args << "--set-property" << (it.key() + "=" + it.value().toString());
    }
    return args;
}

EngineSwitchRequest EngineBackend::toSwitchRequest(const LaunchOptions& opt) const {
    EngineSwitchRequest r;
    r.path = opt.wallpaperPath;
    r.properties = opt.properties;
    r.transition = opt.transition;
    r.transitionDurationMs = opt.transitionDurationMs;
    r.transitionMode = opt.transitionMode;
    r.scaling = opt.scaling;
    r.hasVolume = true;
    r.volume = static_cast<float>(opt.volume);
    r.hasMuted = true;
    r.muted = opt.muted;
    r.audioDevice = opt.audioDevice;
    r.hasAudioProcessing = true;
    r.audioProcessing = !opt.noAudioProcessing;
    if (opt.fps > 0) { r.hasFps = true; r.fps = opt.fps; }
    return r;
}

QString EngineBackend::controlKeyFor(const LaunchOptions& opt) const {
    return ControlClient::controlKey(opt.screenRoot, opt.screenRoot.isEmpty() ? QString() : opt.layer);
}

} // namespace lwe
