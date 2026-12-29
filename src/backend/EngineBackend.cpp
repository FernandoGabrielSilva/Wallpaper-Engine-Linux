#include "backend/EngineBackend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace lwe {

EngineBackend::EngineBackend(AppConfig config) : m_config(std::move(config)) {}

bool EngineBackend::isNative() const {
    return m_config.renderEngine.trimmed().toLower() != "external";
}

QString EngineBackend::binary() const {
    return isNative() ? resolvedBinary() : m_config.engineBinary;
}

QString EngineBackend::resolvedBinary() const {
    if (!isNative()) return m_config.engineBinary;
    if (!m_config.nativeEngineBinary.trimmed().isEmpty()) return m_config.nativeEngineBinary.trimmed();

    const QString appDir = QCoreApplication::applicationDirPath();
    const QString local = QDir(appDir).filePath("lwe-engine");
    if (QFileInfo::exists(local) && QFileInfo(local).isExecutable()) return local;

    const QString inPath = QStandardPaths::findExecutable("lwe-engine");
    if (!inPath.isEmpty()) return inPath;
    return local;
}

bool EngineBackend::isAvailable(QString* reason) const {
    const QString bin = binary();
    const QFileInfo fi(bin);
    if (!fi.exists()) {
        if (reason) *reason = QStringLiteral("engine binary not found: ") + bin;
        return false;
    }
    if (!fi.isExecutable()) {
        if (reason) *reason = QStringLiteral("engine binary is not executable: ") + bin;
        return false;
    }
    if (reason) reason->clear();
    return true;
}

QStringList EngineBackend::buildExternalArgs(const LaunchOptions& opt) const {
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

QStringList EngineBackend::buildNativeArgs(const LaunchOptions& opt) const {
    QStringList args;
    args << opt.wallpaperPath;
    if (!opt.screenRoot.isEmpty()) {
        args << "--screen-root" << opt.screenRoot;
        args << "--layer" << (opt.layer.isEmpty() ? QStringLiteral("background") : opt.layer);
    } else {
        args << "--window";
        args << "--width" << QString::number(opt.windowWidth);
        args << "--height" << QString::number(opt.windowHeight);
    }
    if (!opt.scaling.isEmpty()) args << "--scaling" << opt.scaling;
    if (opt.fps > 0) args << "--fps" << QString::number(opt.fps);
    if (opt.muted) args << "--silent";
    else args << "--volume" << QString::number(opt.volume);
    if (!opt.audioDevice.isEmpty()) args << "--audio-device" << opt.audioDevice;
    args << "--audio-sensitivity" << QString::number(opt.audioSensitivity);
    if (!opt.transition.isEmpty()) args << "--transition" << opt.transition;
    if (opt.transitionDurationMs > 0) args << "--transition-duration" << QString::number(opt.transitionDurationMs);
    if (!opt.transitionMode.isEmpty()) args << "--transition-mode" << opt.transitionMode;
    if (!opt.effectsJson.isEmpty()) args << "--effects" << opt.effectsJson;
    for (auto it = opt.properties.constBegin(); it != opt.properties.constEnd(); ++it)
        args << "--set-property" << (it.key() + "=" + it.value().toString());
    for (const QString& name : opt.disableObjects)
        args << "--disable-object" << name;
    return args;
}

QStringList EngineBackend::buildArgs(const LaunchOptions& opt) const {
    return isNative() ? buildNativeArgs(opt) : buildExternalArgs(opt);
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
