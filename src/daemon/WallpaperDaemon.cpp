#include "daemon/WallpaperDaemon.h"
#include "backend/ControlClient.h"
#include "core/AutostartManager.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include "core/PlaylistScheduler.h"
#include "core/WallpaperResolver.h"
#include "daemon/PauseRules.h"
#include "steam/SteamLibraryScanner.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <QProcess>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

namespace lwe {

WallpaperDaemon::WallpaperDaemon(AppConfig config, QObject* parent)
    : QObject(parent), m_config(std::move(config)) {
    detectMonitors();
    connect(&m_hyprlandIpc, &HyprlandIpc::fullscreenChanged, this, &WallpaperDaemon::onFullscreenChanged);
    connect(&m_hyprlandIpc, &HyprlandIpc::fullscreenMonitorChanged, this, &WallpaperDaemon::onFullscreenMonitorChanged);
    connect(&m_hyprlandIpc, &HyprlandIpc::activeWindowChanged, this,
            [this](const QString& windowClass) { m_activeWindowClass = windowClass; });
    connect(&m_hyprlandIpc, &HyprlandIpc::monitorsChanged, this, &WallpaperDaemon::handleMonitorTopologyChange);
    m_hyprlandIpc.start();
    m_powerTimer.setInterval(5000);
    connect(&m_powerTimer, &QTimer::timeout, this, [this]() {
        refreshPowerState();
        refreshHyprlandState();
    });
    m_powerTimer.start();
    refreshPowerState();
    QTimer::singleShot(0, this, [this]() { refreshHyprlandState(); });
    setStatus("ready");
}

WallpaperDaemon::~WallpaperDaemon() {
    // Stop managed engine processes so quitting the app never orphans them.
    // External instances reached via handoff are not ours to stop.
    for (auto& [_, slot] : m_slots) {
        if (slot->process && slot->process->ownsProcess()) slot->process->stop();
    }
}

void WallpaperDaemon::setStatus(const QString& s) {
    if (m_status == s) return;
    m_status = s;
    Logger::info("daemon", s);
    emit statusChanged(m_status);
}

int WallpaperDaemon::activeCount() const {
    int count = 0;
    for (const auto& [_, slot] : m_slots) {
        if (slot->process && slot->process->isActive()) ++count;
    }
    return count;
}

void WallpaperDaemon::notifyActiveCount() {
    emit activeCountChanged(activeCount());
    emit activeWallpapersChanged();
}

QVariantMap WallpaperDaemon::activeWallpapers() const {
    QVariantMap out;
    for (const auto& [output, slot] : m_slots) {
        if (slot->process && slot->process->isActive() && !slot->currentWallpaper.isEmpty()) {
            out.insert(output.isEmpty() ? QStringLiteral("window") : output, slot->currentWallpaper);
        }
    }
    return out;
}

MonitorSlot* WallpaperDaemon::slotFor(const QString& output) {
    auto it = m_slots.find(output);
    if (it == m_slots.end()) {
        auto slot = std::make_unique<MonitorSlot>();
        slot->output = output;
        slot->process = std::make_unique<WallpaperProcess>(EngineBackend(m_config), this);
        connect(slot->process.get(), &WallpaperProcess::stopped, this,
                [this, output](int code) { onEngineStopped(output, code); });
        auto [ins, _] = m_slots.emplace(output, std::move(slot));
        it = ins;
    }
    return it->second.get();
}

void WallpaperDaemon::saveConfig() {
    Config::save(m_config);
}

void WallpaperDaemon::recordHistory(const QString& path) {
    if (path.isEmpty()) return;
    m_config.history.removeAll(path);
    m_config.history.prepend(path);
    while (m_config.history.size() > AppConfig::kMaxHistory) m_config.history.removeLast();
    emit historyChanged(m_config.history);
}

bool WallpaperDaemon::scanLibrary() {
    setStatus("scanning Steam Workshop library...");
    SteamLibraryScanner scanner(m_config.workshopRoots);
    m_wallpapers = scanner.scan();
    setStatus(QString("found %1 wallpaper(s)").arg(m_wallpapers.size()));
    emit wallpapersChanged();
    return true;
}

QStringList WallpaperDaemon::detectMonitors() {
    const auto mons = MonitorManager::detect();
    m_monitorIds.clear();
    QStringList names;
    for (const auto& m : mons) {
        names.push_back(m.name);
        if (m.id >= 0) m_monitorIds.insert(m.id, m.name);
    }
    if (names != m_monitorNames) {
        m_monitorNames = names;
        emit monitorsChanged();
    }
    if (m_monitorNames.isEmpty()) {
        Logger::warn("daemon", "no outputs detected; use manual output name or window mode");
    } else {
        Logger::info("daemon", "outputs: " + m_monitorNames.join(", "));
    }
    return m_monitorNames;
}

bool WallpaperDaemon::loadProperties(const QString& wallpaperPath) {
    m_currentPropertiesWallpaper = wallpaperPath;
    const QString projectFile = WallpaperResolver::projectJsonFor(wallpaperPath);
    WallpaperProperties props;
    if (projectFile.isEmpty() || !props.loadProject(projectFile)) {
        m_propertyModel.setDefinitions({}, {});
        return false;
    }
    m_propertyModel.setDefinitions(props.all(), m_config.wallpaperProperties.value(wallpaperPath));
    return true;
}

void WallpaperDaemon::syncPropertiesLive() {
    const EngineBackend backend(m_config);
    QStringList updated;
    for (const auto& [output, slot] : m_slots) {
        if (slot->currentWallpaper != m_currentPropertiesWallpaper) continue;
        const LaunchOptions opt = makeLaunchOptions(m_currentPropertiesWallpaper, output);
        QString err;
        if (ControlClient::tryHandoff(backend.controlKeyFor(opt), backend.toSwitchRequest(opt), &err)) {
            updated << (output.isEmpty() ? QStringLiteral("window") : output);
        } else {
            Logger::warn("daemon", "live property sync unavailable on " +
                                       (output.isEmpty() ? QStringLiteral("window") : output) + ": " + err);
        }
    }
    if (!updated.isEmpty()) {
        setStatus("propriedade aplicada em " + updated.join(", "));
    }
}

bool WallpaperDaemon::setProperty(const QString& key, const QString& value) {
    if (m_currentPropertiesWallpaper.isEmpty() || key.isEmpty()) return false;
    if (!m_propertyModel.setValueByKey(key, value)) return false;
    QVariantMap overrides = m_config.wallpaperProperties.value(m_currentPropertiesWallpaper);
    overrides.insert(key, value);
    m_config.wallpaperProperties.insert(m_currentPropertiesWallpaper, overrides);
    saveConfig();
    syncPropertiesLive();
    return true;
}

QVariantMap WallpaperDaemon::currentProperties() const {
    if (m_currentPropertiesWallpaper.isEmpty()) return {};
    QVariantMap all = m_config.wallpaperProperties.value(m_currentPropertiesWallpaper);
    for (int i = 0; i < m_propertyModel.rowCount(); ++i) {
        const QString key = m_propertyModel.keyAt(i);
        if (!all.contains(key)) all.insert(key, m_propertyModel.valueAt(i));
    }
    return all;
}

QVariantMap WallpaperDaemon::settings() const {
    QVariantMap s;
    s["engineBinary"] = m_config.engineBinary;
    s["nativeEngineBinary"] = m_config.nativeEngineBinary;
    s["renderEngine"] = m_config.renderEngine;
    s["assetsDir"] = m_config.assetsDir;
    s["workshopRoots"] = m_config.workshopRoots.join('\n');
    s["scalingMode"] = m_config.scalingMode;
    s["fpsLimit"] = m_config.fpsLimit;
    s["volume"] = m_config.volume;
    s["muted"] = m_config.muted;
    s["noAudioProcessing"] = m_config.noAudioProcessing;
    s["pauseOnFullscreen"] = m_config.pauseOnFullscreen;
    s["pauseOnFullscreenApps"] = m_config.pauseOnFullscreenApps.join('\n');
    s["pauseOnMaximized"] = m_config.pauseOnMaximized;
    s["fullscreenMode"] = m_config.fullscreenMode;
    s["pauseOnBattery"] = m_config.pauseOnBattery;
    s["fpsOnBattery"] = m_config.fpsOnBattery;
    s["idlePauseSeconds"] = m_config.idlePauseSeconds;
    s["pauseOnLock"] = m_config.pauseOnLock;
    s["restoreOnHotplug"] = m_config.restoreOnHotplug;
    s["autoRestartEngine"] = m_config.autoRestartEngine;
    s["audioDevice"] = m_config.audioDevice;
    s["automuteOthers"] = m_config.automuteOthers;
    s["audioSensitivity"] = m_config.audioSensitivity;
    s["showTrayIcon"] = m_config.showTrayIcon;
    s["minimizeToTray"] = m_config.minimizeToTray;
    s["closeToTray"] = m_config.closeToTray;
    s["startWithSystem"] = m_config.startWithSystem;
    s["startInBackground"] = m_config.startInBackground;
    s["restoreOnStartup"] = m_config.restoreOnStartup;
    s["transition"] = m_config.transition;
    s["transitionDurationMs"] = m_config.transitionDurationMs;
    s["transitionMode"] = m_config.transitionMode;
    s["pageSize"] = m_config.pageSize;
    s["activePlaylist"] = m_config.activePlaylist;
    s["playlistRunning"] = m_config.playlistRunning;
    return s;
}

bool WallpaperDaemon::updateSettings(const QVariantMap& patch) {
    if (patch.contains("engineBinary")) {
        const QString v = patch.value("engineBinary").toString().trimmed();
        if (!v.isEmpty()) m_config.engineBinary = v;
    }
    if (patch.contains("assetsDir")) m_config.assetsDir = patch.value("assetsDir").toString().trimmed();
    if (patch.contains("workshopRoots")) {
        QStringList roots;
        const auto raw = patch.value("workshopRoots").toString().split(QRegularExpression("[\n,]"),
                                                                       Qt::SkipEmptyParts);
        for (const auto& r : raw) {
            const QString t = r.trimmed();
            if (!t.isEmpty()) roots.push_back(t);
        }
        if (!roots.isEmpty()) m_config.workshopRoots = roots;
    }
    if (patch.contains("scalingMode")) {
        const QString v = patch.value("scalingMode").toString();
        if (v == "default" || v == "fit" || v == "fill" || v == "stretch") m_config.scalingMode = v;
    }
    if (patch.contains("fpsLimit")) m_config.fpsLimit = qBound(0, patch.value("fpsLimit").toInt(), 240);
    if (patch.contains("volume")) m_config.volume = qBound(0, patch.value("volume").toInt(), 100);
    if (patch.contains("muted")) m_config.muted = patch.value("muted").toBool();
    if (patch.contains("noAudioProcessing")) m_config.noAudioProcessing = patch.value("noAudioProcessing").toBool();
    if (patch.contains("pauseOnFullscreen")) {
        m_config.pauseOnFullscreen = patch.value("pauseOnFullscreen").toBool();
        if (!m_config.pauseOnFullscreen) {
            m_fullscreenGlobal = false;
            m_fullscreenPausedOutputs.clear();
            if (m_paused) setPaused(false);
            else refreshAllSlotPauses();
        }
    }
    if (patch.contains("pauseOnFullscreenApps")) {
        QStringList apps;
        const auto raw = patch.value("pauseOnFullscreenApps").toString()
                             .split(QRegularExpression("[\n,]"), Qt::SkipEmptyParts);
        for (const auto& a : raw) {
            const QString t = a.trimmed();
            if (!t.isEmpty() && !apps.contains(t)) apps.push_back(t);
        }
        m_config.pauseOnFullscreenApps = apps;
    }
    if (patch.contains("pauseOnBattery")) {
        m_config.pauseOnBattery = patch.value("pauseOnBattery").toBool();
        refreshPowerState();
    }
    if (patch.contains("restoreOnHotplug")) m_config.restoreOnHotplug = patch.value("restoreOnHotplug").toBool();
    if (patch.contains("autoRestartEngine")) m_config.autoRestartEngine = patch.value("autoRestartEngine").toBool();
    if (patch.contains("transition")) {
        const QString v = patch.value("transition").toString().trimmed();
        if (!v.isEmpty()) m_config.transition = v;
    }
    if (patch.contains("transitionDurationMs")) {
        m_config.transitionDurationMs = qBound(0, patch.value("transitionDurationMs").toInt(), 10000);
    }
    if (patch.contains("transitionMode")) {
        const QString v = patch.value("transitionMode").toString();
        if (v == "freeze" || v == "continue") m_config.transitionMode = v;
    }
    if (patch.contains("renderEngine")) {
        const QString v = patch.value("renderEngine").toString().trimmed();
        if (v == "native" || v == "external") m_config.renderEngine = v;
    }
    if (patch.contains("nativeEngineBinary")) m_config.nativeEngineBinary = patch.value("nativeEngineBinary").toString().trimmed();
    if (patch.contains("pauseOnMaximized")) m_config.pauseOnMaximized = patch.value("pauseOnMaximized").toBool();
    if (patch.contains("fullscreenMode")) m_config.fullscreenMode = qBound(1, patch.value("fullscreenMode").toInt(), 2);
    if (patch.contains("fpsOnBattery")) m_config.fpsOnBattery = qBound(0, patch.value("fpsOnBattery").toInt(), 240);
    if (patch.contains("idlePauseSeconds")) m_config.idlePauseSeconds = qBound(0, patch.value("idlePauseSeconds").toInt(), 86400);
    if (patch.contains("pauseOnLock")) m_config.pauseOnLock = patch.value("pauseOnLock").toBool();
    if (patch.contains("audioDevice")) m_config.audioDevice = patch.value("audioDevice").toString().trimmed();
    if (patch.contains("automuteOthers")) m_config.automuteOthers = patch.value("automuteOthers").toBool();
    if (patch.contains("audioSensitivity")) m_config.audioSensitivity = qBound(0.0f, patch.value("audioSensitivity").toFloat(), 4.0f);
    if (patch.contains("showTrayIcon")) m_config.showTrayIcon = patch.value("showTrayIcon").toBool();
    if (patch.contains("minimizeToTray")) m_config.minimizeToTray = patch.value("minimizeToTray").toBool();
    if (patch.contains("closeToTray")) m_config.closeToTray = patch.value("closeToTray").toBool();
    if (patch.contains("startInBackground")) m_config.startInBackground = patch.value("startInBackground").toBool();
    if (patch.contains("restoreOnStartup")) m_config.restoreOnStartup = patch.value("restoreOnStartup").toBool();
    if (patch.contains("pageSize")) m_config.pageSize = qBound(1, patch.value("pageSize").toInt(), 500);
    if (patch.contains("startWithSystem")) {
        m_config.startWithSystem = patch.value("startWithSystem").toBool();
        AutostartManager::setEnabled(m_config.startWithSystem, m_config.startInBackground,
                                     QCoreApplication::applicationFilePath());
    } else if (patch.contains("startInBackground") && m_config.startWithSystem) {
        AutostartManager::setEnabled(true, m_config.startInBackground, QCoreApplication::applicationFilePath());
    }

    for (auto& [_, slot] : m_slots) {
        if (slot->process) slot->process->setBackend(EngineBackend(m_config));
    }
    saveConfig();
    emit settingsChanged();
    setStatus("settings saved");
    return true;
}

void WallpaperDaemon::toggleFavorite(const QString& path) {
    if (path.isEmpty()) return;
    if (m_config.favorites.contains(path)) m_config.favorites.removeAll(path);
    else m_config.favorites.append(path);
    saveConfig();
    emit favoritesChanged(m_config.favorites);
}

bool WallpaperDaemon::clearHistory() {
    m_config.history.clear();
    saveConfig();
    emit historyChanged(m_config.history);
    return true;
}

void WallpaperDaemon::refreshSlotPause(MonitorSlot* slot) {
    if (!slot || !slot->process || !slot->process->isRunning() || !slot->process->ownsProcess()) return;
    const bool shouldPause = m_paused || m_batteryPaused || m_idlePaused || m_lockedPaused || m_fullscreenGlobal
        || m_fullscreenPausedOutputs.contains(slot->output);
    slot->process->setPaused(shouldPause);
}

void WallpaperDaemon::refreshAllSlotPauses() {
    for (auto& [_, slot] : m_slots) refreshSlotPause(slot.get());
}

bool WallpaperDaemon::setPaused(bool paused) {
    if (paused == m_paused) return true;
    m_paused = paused;
    refreshAllSlotPauses();
    emit pausedChanged(m_paused);
    setStatus(paused ? "paused" : "resumed");
    return true;
}

void WallpaperDaemon::setFullscreenForOutput(const QString& output, bool fullscreen) {
    if (fullscreen) {
        m_fullscreenGlobal = false; // refined: only this output is fullscreen
        m_fullscreenPausedOutputs.insert(output);
        setStatus("paused (fullscreen on " + (output.isEmpty() ? QStringLiteral("window") : output) + ")");
    } else {
        m_fullscreenPausedOutputs.remove(output);
        if (m_fullscreenPausedOutputs.isEmpty()) setStatus("resumed");
    }
    refreshAllSlotPauses();
}

bool WallpaperDaemon::refreshPowerState() {
    const bool onBattery = PowerSupply::isOnBattery();
    const bool nowPaused = m_config.pauseOnBattery && onBattery;
    if (nowPaused != m_batteryPaused) {
        m_batteryPaused = nowPaused;
        refreshAllSlotPauses();
        setStatus(nowPaused ? "paused (battery)" : "resumed");
    }

    const int targetFps = PauseRules::effectiveFps(m_config.fpsLimit, onBattery, m_config.fpsOnBattery);
    for (auto& [output, slot] : m_slots) {
        if (!slot->process || !slot->process->isActive()) continue;
        const QString key = EngineBackend(m_config).controlKeyFor(makeLaunchOptions(slot->currentWallpaper, output));
        ControlClient::sendCommand(key, QJsonObject{{"cmd", "fps"}, {"fps", targetFps}});
    }
    refreshPolicyState();
    return m_batteryPaused;
}

bool WallpaperDaemon::isOutputPaused(const QString& output) const {
    const auto it = m_slots.find(output);
    if (it == m_slots.end() || !it->second->process) return false;
    return it->second->process->isPaused();
}

bool WallpaperDaemon::fullscreenAppAllowed(const QString& windowClass) const {
    if (m_config.pauseOnFullscreenApps.isEmpty() || windowClass.isEmpty()) return true;
    for (const auto& app : m_config.pauseOnFullscreenApps) {
        if (app.compare(windowClass, Qt::CaseInsensitive) == 0) return true;
    }
    return false;
}

void WallpaperDaemon::onFullscreenChanged(bool fullscreen) {
    if (!m_config.pauseOnFullscreen) return;
    if (fullscreen) {
        if (!fullscreenAppAllowed(m_activeWindowClass)) return;
        // A per-output fullscreen state was already refined; do not pause everything.
        if (!m_fullscreenPausedOutputs.isEmpty()) return;
        m_fullscreenGlobal = true;
        refreshAllSlotPauses();
        setStatus("paused (fullscreen)");
    } else {
        const bool hadGlobal = m_fullscreenGlobal;
        const bool hadOutputs = !m_fullscreenPausedOutputs.isEmpty();
        m_fullscreenGlobal = false;
        m_fullscreenPausedOutputs.clear();
        refreshAllSlotPauses();
        if ((hadGlobal || hadOutputs) && !m_paused) setStatus("resumed");
    }
}

void WallpaperDaemon::onFullscreenMonitorChanged(int monitorId, bool fullscreen, const QString& windowClass) {
    if (!m_config.pauseOnFullscreen) return;
    const QString output = m_monitorIds.value(monitorId);
    if (output.isEmpty()) {
        onFullscreenChanged(fullscreen); // unknown monitor: fall back to pausing all
        return;
    }
    if (fullscreen && !fullscreenAppAllowed(windowClass)) {
        setFullscreenForOutput(output, false); // this app is not in the pause list
        return;
    }
    setFullscreenForOutput(output, fullscreen);
}

void WallpaperDaemon::handleMonitorTopologyChange() {
    const QStringList before = m_monitorNames;
    const QStringList after = detectMonitors();
    if (!m_config.restoreOnHotplug) return;

    const QSet<QString> beforeSet(before.begin(), before.end());
    const QSet<QString> afterSet(after.begin(), after.end());
    for (const auto& out : beforeSet) {
        if (!afterSet.contains(out)) {
            Logger::info("daemon", "output removed: " + out + "; stopping slot");
            stopWallpaper(out);
            m_slots.erase(out);
            m_fullscreenPausedOutputs.remove(out);
            refreshAllSlotPauses();
        }
    }
    for (const auto& out : after) {
        if (beforeSet.contains(out)) continue;
        const QString wp = m_config.monitors.value(out).wallpaper;
        if (wp.isEmpty() || !QFileInfo::exists(wp)) continue;
        Logger::info("daemon", "output added: " + out + "; restoring saved wallpaper");
        applyWallpaper(wp, out);
    }
}

void WallpaperDaemon::onEngineStopped(const QString& output, int exitCode) {
    auto it = m_slots.find(output);
    if (it == m_slots.end()) return;
    MonitorSlot* slot = it->second.get();
    notifyActiveCount();
    if (slot->process->wasExpectedStop() || exitCode == 0) {
        slot->restartAttempts = 0;
        return;
    }
    if (!m_config.autoRestartEngine || slot->currentWallpaper.isEmpty()) return;
    if (slot->restartAttempts >= 3) {
        Logger::warn("daemon", "giving up on restarting engine for " + output + " after 3 attempts");
        return;
    }
    ++slot->restartAttempts;
    Logger::warn("daemon", QString("engine on %1 exited with code %2; restarting in 2s").arg(output).arg(exitCode));
    QTimer::singleShot(2000, this, [this, output]() {
        auto slotIt = m_slots.find(output);
        if (slotIt == m_slots.end()) return;
        const QString wp = slotIt->second->currentWallpaper;
        if (wp.isEmpty() || !QFileInfo::exists(wp) || slotIt->second->process->isRunning()) return;
        applyWallpaper(wp, output);
    });
}

bool WallpaperDaemon::refreshFullscreenState() const {
    return m_hyprlandIpc.isConnected() && m_config.pauseOnFullscreen;
}

bool WallpaperDaemon::applyToAll(const QString& wallpaperPath) {
    if (m_monitorNames.isEmpty()) detectMonitors();
    if (m_monitorNames.isEmpty()) {
        emit error("no monitors detected");
        return false;
    }
    bool ok = true;
    for (const auto& out : m_monitorNames) ok = applyWallpaper(wallpaperPath, out) && ok;
    return ok;
}

LaunchOptions WallpaperDaemon::makeLaunchOptions(const QString& wallpaperPath, const QString& screenRoot) const {
    LaunchOptions opt;
    opt.wallpaperPath = wallpaperPath;
    opt.screenRoot = screenRoot;
    opt.layer = "background";
    opt.scaling = m_config.scalingMode;
    opt.fps = m_config.fpsLimit;
    opt.volume = m_config.volume;
    opt.muted = m_config.muted;
    opt.noAudioProcessing = m_config.noAudioProcessing;
    opt.transition = m_config.transition;
    opt.transitionDurationMs = m_config.transitionDurationMs;
    opt.transitionMode = m_config.transitionMode;
    const MonitorConfig mc = m_config.monitors.value(screenRoot);
    if (!screenRoot.isEmpty() && mc.customOptions) {
        if (!mc.scaling.isEmpty()) opt.scaling = mc.scaling;
        if (mc.fps > 0) opt.fps = mc.fps;
        opt.volume = mc.volume;
        opt.muted = mc.muted;
        if (!mc.audioDevice.isEmpty()) opt.audioDevice = mc.audioDevice;
    }
    if (opt.audioDevice.isEmpty()) opt.audioDevice = m_config.audioDevice;

    QVariantMap props;
    const QMap<QString, QString> defaults = WallpaperResolver::propertyDefaultsFor(wallpaperPath);
    for (auto it = defaults.constBegin(); it != defaults.constEnd(); ++it) props.insert(it.key(), it.value());
    const QVariantMap overrides = m_config.wallpaperProperties.value(wallpaperPath);
    for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) props.insert(it.key(), it.value());
    opt.properties = props;
    return opt;
}

QVariantMap WallpaperDaemon::monitorOptions(const QString& output) const {
    const MonitorConfig mc = m_config.monitors.value(output);
    return {
        {"customOptions", mc.customOptions},
        {"scaling", mc.scaling},
        {"fps", mc.fps},
        {"volume", mc.volume},
        {"muted", mc.muted},
    };
}

bool WallpaperDaemon::setMonitorOptions(const QString& output, const QVariantMap& patch) {
    if (output.isEmpty()) {
        emit error("monitor output is empty");
        return false;
    }
    MonitorConfig mc = m_config.monitors.value(output);
    if (patch.contains("customOptions")) mc.customOptions = patch.value("customOptions").toBool();
    if (patch.contains("scaling")) {
        const QString v = patch.value("scaling").toString();
        if (v != "default" && v != "fit" && v != "fill" && v != "stretch") {
            emit error("invalid scaling mode: " + v);
            return false;
        }
        mc.scaling = v;
    }
    if (patch.contains("fps")) mc.fps = qBound(0, patch.value("fps").toInt(), 240);
    if (patch.contains("volume")) mc.volume = qBound(0, patch.value("volume").toInt(), 100);
    if (patch.contains("muted")) mc.muted = patch.value("muted").toBool();
    if (!patch.contains("customOptions") &&
        (patch.contains("scaling") || patch.contains("fps") || patch.contains("volume") || patch.contains("muted"))) {
        mc.customOptions = true;
    }
    m_config.monitors.insert(output, mc);
    saveConfig();
    emit settingsChanged();

    auto it = m_slots.find(output);
    if (it != m_slots.end() && !it->second->currentWallpaper.isEmpty()) {
        const QString wp = it->second->currentWallpaper;
        it->second->process->stop();
        return applyWallpaper(wp, output);
    }
    setStatus(QString("options saved for %1").arg(output));
    return true;
}

bool WallpaperDaemon::applyWallpaper(const QString& wallpaperPath, const QString& screenRoot) {
    if (wallpaperPath.isEmpty()) {
        emit error("wallpaper path is empty");
        return false;
    }
    if (!QFileInfo::exists(wallpaperPath)) {
        const QString msg = "wallpaper path does not exist: " + wallpaperPath;
        setStatus(msg);
        emit error(msg);
        return false;
    }

    MonitorSlot* slot = slotFor(screenRoot);
    const LaunchOptions opt = makeLaunchOptions(wallpaperPath, screenRoot);

    QString err;
    setStatus(QString("applying %1 on %2").arg(QFileInfo(wallpaperPath).fileName(), screenRoot.isEmpty() ? "window" : screenRoot));
    const bool ok = slot->process->apply(opt, &err);
    if (!ok) {
        setStatus("apply failed: " + err);
        emit error(err);
        return false;
    }
    refreshSlotPause(slot);
    slot->restartAttempts = 0;
    slot->currentWallpaper = wallpaperPath;
    m_config.defaultWallpaper = wallpaperPath;
    if (!screenRoot.isEmpty()) {
        MonitorConfig mc = m_config.monitors.value(screenRoot);
        mc.wallpaper = wallpaperPath;
        m_config.monitors.insert(screenRoot, mc);
    }
    recordHistory(wallpaperPath);
    saveConfig();
    setStatus(QString("active on %1: %2").arg(screenRoot.isEmpty() ? "window" : screenRoot, QFileInfo(wallpaperPath).fileName()));
    notifyActiveCount();
    return true;
}

bool WallpaperDaemon::restoreSaved() {
    if (m_monitorNames.isEmpty()) detectMonitors();
    if (m_monitorNames.isEmpty()) return false;
    bool any = false;
    bool ok = true;
    for (const auto& out : m_monitorNames) {
        const QString wp = m_config.monitors.value(out).wallpaper;
        if (wp.isEmpty() || !QFileInfo::exists(wp)) continue;
        any = true;
        ok = applyWallpaper(wp, out) && ok;
    }
    if (!any) {
        Logger::info("daemon", "no saved per-monitor wallpapers to restore");
    }
    return ok;
}

bool WallpaperDaemon::stopWallpaper(const QString& screenRoot) {
    MonitorSlot* slot = slotFor(screenRoot);
    if (!slot->process) return true;
    slot->process->stop();
    slot->currentWallpaper.clear();
    setStatus(QString("stopped %1").arg(screenRoot.isEmpty() ? "window" : screenRoot));
    notifyActiveCount();
    return true;
}

void WallpaperDaemon::reloadConfig() {
    m_config = Config::load();
    if (!m_currentPropertiesWallpaper.isEmpty()) loadProperties(m_currentPropertiesWallpaper);
    for (auto& [_, slot] : m_slots) {
        if (slot->process) slot->process->setBackend(EngineBackend(m_config));
    }
    emit settingsChanged();
    emit favoritesChanged(m_config.favorites);
    emit historyChanged(m_config.history);
    setStatus("config reloaded");
}

QString WallpaperDaemon::engineBinary() const { return m_config.engineBinary; }



void WallpaperDaemon::setLogindHintsForTests(std::function<bool()> idleHint, std::function<bool()> lockedHint) {
    m_idleHintReader = std::move(idleHint);
    m_lockedHintReader = std::move(lockedHint);
}

void WallpaperDaemon::setSinkInputsReaderForTests(std::function<QVector<QVariantMap>()> reader) {
    m_sinkInputsReader = std::move(reader);
}

static bool readLogindBoolProperty(const char* prop) {
    QProcess proc;
    proc.start(QStringLiteral("loginctl"),
               {QStringLiteral("show-session"), QStringLiteral("self"),
                QStringLiteral("-p"), QString::fromLatin1(prop), QStringLiteral("--value")});
    if (!proc.waitForFinished(250)) {
        proc.kill();
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) return false;
    const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed().toLower();
    return (out == QStringLiteral("yes") || out == QStringLiteral("true") || out == QStringLiteral("1"));
}

void WallpaperDaemon::refreshPolicyState() {
    bool idle = false;
    bool locked = false;
    if (m_idleHintReader) idle = m_idleHintReader();
    else if (m_config.idlePauseSeconds > 0) idle = readLogindBoolProperty("IdleHint");
    if (m_lockedHintReader) locked = m_lockedHintReader();
    else if (m_config.pauseOnLock) locked = readLogindBoolProperty("LockedHint");

    const bool nextIdle = m_config.idlePauseSeconds > 0 && idle;
    const bool nextLocked = m_config.pauseOnLock && locked;
    if (nextIdle != m_idlePaused || nextLocked != m_lockedPaused) {
        m_idlePaused = nextIdle;
        m_lockedPaused = nextLocked;
        refreshAllSlotPauses();
    }

    QVector<QVariantMap> sinkInputs;
    if (m_sinkInputsReader) {
        sinkInputs = m_sinkInputsReader();
    } else if (m_config.automuteOthers) {
        QProcess proc;
        proc.start(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("sink-inputs")});
        if (proc.waitForFinished(300) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
            const QString out = QString::fromUtf8(proc.readAllStandardOutput());
            const QStringList blocks = out.split(QStringLiteral("Sink Input #"), Qt::SkipEmptyParts);
            for (const QString& b : blocks) {
                QVariantMap m;
                const QRegularExpression pidRe(QStringLiteral("application.process.id = \"?(\\d+)\"?"));
                const QRegularExpression mediaRe(QStringLiteral("media.name = \"([^\"]*)\""));
                const auto pidM = pidRe.match(b);
                if (pidM.hasMatch()) m.insert("pid", pidM.captured(1).toULongLong());
                const auto mediaM = mediaRe.match(b);
                const QString media = mediaM.hasMatch() ? mediaM.captured(1).toLower() : QString();
                m.insert("corked", b.contains("Corked: yes"));
                m.insert("media", media);
                m.insert("isVideo", media.contains("video") || media.contains("youtube") || media.contains("mpv") || media.contains("vlc"));
                sinkInputs.push_back(m);
            }
        }
    }
    const bool wantMute = PauseRules::shouldAutomuteOthers(sinkInputs, static_cast<quint64>(QCoreApplication::applicationPid()), m_config.automuteOthers);
    if (wantMute != m_automuteApplied) {
        m_automuteApplied = wantMute;
        const int vol = wantMute ? 0 : m_config.volume;
        const bool muted = wantMute ? true : m_config.muted;
        for (auto& [output, slot] : m_slots) {
            if (!slot->process || !slot->process->isActive()) continue;
            const QString key = EngineBackend(m_config).controlKeyFor(makeLaunchOptions(slot->currentWallpaper, output));
            ControlClient::sendCommand(key, QJsonObject{{"cmd", "volume"}, {"volume", vol}, {"muted", muted}});
        }
    }
}

bool WallpaperDaemon::screenshotOutput(const QString& output, const QString& filePath) {
    const auto it = m_slots.find(output);
    if (it == m_slots.end() || !it->second->process || !it->second->process->isActive()) {
        emit error("no active wallpaper for output: " + output);
        return false;
    }
    const QString key = EngineBackend(m_config).controlKeyFor(makeLaunchOptions(it->second->currentWallpaper, output));
    QJsonObject reply;
    const bool ok = ControlClient::sendCommand(key,
        QJsonObject{{"cmd", "screenshot"}, {"path", filePath}}, &reply, 2000);
    if (!ok || !reply.value("ok").toBool(false)) {
        emit error("screenshot failed: " + reply.value("error").toString(QStringLiteral("no response")));
        return false;
    }
    setStatus("screenshot saved: " + filePath);
    return true;
}

QVariantList WallpaperDaemon::playlists() const {
    return m_config.playlists;
}

bool WallpaperDaemon::startPlaylist(const QString& name, const QString& output) {
    for (const QVariant& v : m_config.playlists) {
        const QVariantMap m = v.toMap();
        if (m.value("name").toString() != name) continue;
        const PlaylistEntry entry = PlaylistEntry::fromVariant(m);
        if (!entry.isValid()) return false;
        m_config.activePlaylist = name;
        m_config.playlistRunning = true;
        saveConfig();
        QString first = entry.items.isEmpty() ? PlaylistScheduler::currentAt(entry, QTime::currentTime()) : entry.items.first();
        if (first.isEmpty()) return false;
        bool ok = false;
        if (output == "all") ok = applyToAll(first);
        else ok = applyWallpaper(first, output);
        emit settingsChanged();
        return ok;
    }
    return false;
}

bool WallpaperDaemon::stopPlaylist() {
    m_config.playlistRunning = false;
    saveConfig();
    emit settingsChanged();
    return true;
}

bool WallpaperDaemon::nextPlaylistItem() {
    if (m_config.activePlaylist.isEmpty()) return false;
    for (const QVariant& v : m_config.playlists) {
        const QVariantMap m = v.toMap();
        if (m.value("name").toString() != m_config.activePlaylist) continue;
        const PlaylistEntry entry = PlaylistEntry::fromVariant(m);
        if (entry.items.isEmpty()) return false;
        const QString current = m_config.defaultWallpaper;
        const QString next = PlaylistScheduler::nextInInterval(entry, current);
        if (next.isEmpty()) return false;
        return applyToAll(next);
    }
    return false;
}

void WallpaperDaemon::refreshHyprlandState() {
    if (!m_config.pauseOnFullscreen && !m_config.pauseOnMaximized) return;

    QProcess proc;
    proc.start(QStringLiteral("hyprctl"), {QStringLiteral("-j"), QStringLiteral("activewindow")});
    if (!proc.waitForFinished(250)) {
        proc.kill();
        return;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) return;

    const QJsonObject obj = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
    if (obj.isEmpty()) return;

    const bool fullscreen = obj.value("fullscreen").toInt(0) > 0
                            || obj.value("fullscreenMode").toInt(0) > 0;
    const QString output = obj.value("monitor").toString();
    m_activeWindowClass = obj.value("class").toString(m_activeWindowClass);

    if (m_config.pauseOnFullscreen) {
        if (fullscreen && fullscreenAppAllowed(m_activeWindowClass)) {
            if (!output.isEmpty()) setFullscreenForOutput(output, true);
            else onFullscreenChanged(true);
        } else {
            if (!output.isEmpty()) setFullscreenForOutput(output, false);
            else onFullscreenChanged(false);
        }
    }

    // Maximized fallback (Hyprland: fullscreenMode 1 can be maximize in some configs; also check "fullscreen" false but workspace has maximized window)
    if (m_config.pauseOnMaximized) {
        QProcess proc2;
        proc2.start(QStringLiteral("hyprctl"), {QStringLiteral("-j"), QStringLiteral("clients")});
        if (proc2.waitForFinished(250) && proc2.exitStatus() == QProcess::NormalExit && proc2.exitCode() == 0) {
            const QJsonArray clients = QJsonDocument::fromJson(proc2.readAllStandardOutput()).array();
            bool anyMax = false;
            for (const auto& v : clients) {
                const QJsonObject c = v.toObject();
                if (!c.value("mapped").toBool(true)) continue;
                if (c.value("hidden").toBool(false)) continue;
                const QString mon = c.value("monitor").toString();
                // Heuristic: treat fullscreenMode==1 or floating false + large on active workspace as maximized? Better use explicit fullscreen/maximized hints.
                const bool isMax = c.value("fullscreen").toInt(0) == 1; // Hyprland maximize mode
                if (isMax && fullscreenAppAllowed(c.value("class").toString())) {
                    if (output.isEmpty() || mon == output) { anyMax = true; break; }
                }
            }
            // Only apply if no fullscreen already handled it.
            if (anyMax && !fullscreen) {
                setStatus("paused (maximized)");
                m_paused = true;
                refreshAllSlotPauses();
                emit pausedChanged(m_paused);
            }
        }
    }
}
} // namespace lwe