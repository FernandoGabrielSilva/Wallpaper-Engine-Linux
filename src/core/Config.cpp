#include "core/Config.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace lwe {

AppConfig AppConfig::defaults() {
    AppConfig c;
    c.engineBinary = Paths::defaultEngineBinary();
    c.workshopRoots = Paths::defaultWorkshopRoots();
    return c;
}

static QJsonObject monitorToJson(const MonitorConfig& m) {
    QJsonObject o;
    o["wallpaper"] = m.wallpaper;
    o["custom_options"] = m.customOptions;
    o["scaling"] = m.scaling;
    o["fps"] = m.fps;
    o["volume"] = m.volume;
    o["muted"] = m.muted;
    o["audio_device"] = m.audioDevice;
    return o;
}
static MonitorConfig monitorFromJson(const QJsonObject& o) {
    MonitorConfig m;
    m.wallpaper = o.value("wallpaper").toString();
    m.customOptions = o.value("custom_options").toBool(false);
    m.scaling = o.value("scaling").toString("fit");
    m.fps = o.value("fps").toInt(0);
    m.volume = o.value("volume").toInt(100);
    m.muted = o.value("muted").toBool(false);
    m.audioDevice = o.value("audio_device").toString();
    return m;
}

static QJsonArray stringListToJson(const QStringList& list) {
    QJsonArray arr;
    for (const QString& item : list) arr.append(item);
    return arr;
}

static QStringList stringListFromJson(const QJsonValue& value) {
    QStringList out;
    for (const QJsonValue& item : value.toArray()) out.append(item.toString());
    return out;
}

QJsonObject Config::toJson(const AppConfig& cfg) {
    QJsonObject o;
    o["engine_binary"] = cfg.engineBinary;
    o["native_engine_binary"] = cfg.nativeEngineBinary;
    o["render_engine"] = cfg.renderEngine;
    o["assets_dir"] = cfg.assetsDir;
    QJsonArray roots;
    for (const auto& r : cfg.workshopRoots) roots.append(r);
    o["workshop_roots"] = roots;
    o["default_wallpaper"] = cfg.defaultWallpaper;
    o["scaling_mode"] = cfg.scalingMode;
    o["fps_limit"] = cfg.fpsLimit;
    o["volume"] = cfg.volume;
    o["muted"] = cfg.muted;
    o["no_audio_processing"] = cfg.noAudioProcessing;
    o["pause_on_fullscreen"] = cfg.pauseOnFullscreen;
    QJsonArray pauseApps;
    for (const QString& app : cfg.pauseOnFullscreenApps) pauseApps.append(app);
    o["pause_on_fullscreen_apps"] = pauseApps;
    o["pause_on_maximized"] = cfg.pauseOnMaximized;
    o["fullscreen_mode"] = cfg.fullscreenMode;
    o["pause_on_battery"] = cfg.pauseOnBattery;
    o["fps_on_battery"] = cfg.fpsOnBattery;
    o["idle_pause_seconds"] = cfg.idlePauseSeconds;
    o["pause_on_lock"] = cfg.pauseOnLock;
    o["restore_on_hotplug"] = cfg.restoreOnHotplug;
    o["auto_restart_engine"] = cfg.autoRestartEngine;
    o["audio_device"] = cfg.audioDevice;
    o["automute_others"] = cfg.automuteOthers;
    o["audio_sensitivity"] = static_cast<double>(cfg.audioSensitivity);
    o["show_tray_icon"] = cfg.showTrayIcon;
    o["minimize_to_tray"] = cfg.minimizeToTray;
    o["close_to_tray"] = cfg.closeToTray;
    o["start_with_system"] = cfg.startWithSystem;
    o["start_in_background"] = cfg.startInBackground;
    o["restore_on_startup"] = cfg.restoreOnStartup;
    o["transition"] = cfg.transition;
    o["transition_duration_ms"] = cfg.transitionDurationMs;
    o["transition_mode"] = cfg.transitionMode;
    o["page_size"] = cfg.pageSize;
    QJsonObject monitors;
    for (auto it = cfg.monitors.begin(); it != cfg.monitors.end(); ++it)
        monitors.insert(it.key(), monitorToJson(it.value()));
    o["monitors"] = monitors;
    QJsonObject wp;
    for (auto it = cfg.wallpaperProperties.constBegin(); it != cfg.wallpaperProperties.constEnd(); ++it) {
        QJsonObject props;
        for (auto p = it.value().constBegin(); p != it.value().constEnd(); ++p)
            props.insert(p.key(), QJsonValue::fromVariant(p.value()));
        wp.insert(it.key(), props);
    }
    o["wallpaper_properties"] = wp;
    o["wallpaper_effects"] = QJsonObject::fromVariantMap(cfg.wallpaperEffects);
    o["disabled_objects"] = QJsonObject::fromVariantMap(cfg.disabledObjects);
    QJsonArray favs;
    for (const auto& f : cfg.favorites) favs.append(f);
    o["favorites"] = favs;
    QJsonArray hist;
    for (const auto& h : cfg.history) hist.append(h);
    o["history"] = hist;
    o["playlists"] = QJsonArray::fromVariantList(cfg.playlists);
    o["active_playlist"] = cfg.activePlaylist;
    o["playlist_running"] = cfg.playlistRunning;
    return o;
}

AppConfig Config::fromJson(const QJsonObject& o) {
    AppConfig cfg = AppConfig::defaults();
    if (o.contains("engine_binary")) cfg.engineBinary = o.value("engine_binary").toString(cfg.engineBinary);
    if (o.contains("native_engine_binary")) cfg.nativeEngineBinary = o.value("native_engine_binary").toString();
    if (o.contains("render_engine")) cfg.renderEngine = o.value("render_engine").toString(cfg.renderEngine);
    if (o.contains("assets_dir")) cfg.assetsDir = o.value("assets_dir").toString();
    if (o.contains("workshop_roots")) {
        cfg.workshopRoots.clear();
        for (const auto& v : o.value("workshop_roots").toArray()) cfg.workshopRoots.append(v.toString());
    }
    if (o.contains("default_wallpaper")) cfg.defaultWallpaper = o.value("default_wallpaper").toString();
    if (o.contains("scaling_mode")) cfg.scalingMode = o.value("scaling_mode").toString(cfg.scalingMode);
    if (o.contains("fps_limit")) cfg.fpsLimit = o.value("fps_limit").toInt(cfg.fpsLimit);
    if (o.contains("volume")) cfg.volume = o.value("volume").toInt(cfg.volume);
    if (o.contains("muted")) cfg.muted = o.value("muted").toBool(cfg.muted);
    if (o.contains("no_audio_processing")) cfg.noAudioProcessing = o.value("no_audio_processing").toBool(cfg.noAudioProcessing);
    if (o.contains("pause_on_fullscreen")) cfg.pauseOnFullscreen = o.value("pause_on_fullscreen").toBool(cfg.pauseOnFullscreen);
    if (o.contains("pause_on_fullscreen_apps")) {
        cfg.pauseOnFullscreenApps.clear();
        for (const QJsonValue& v : o.value("pause_on_fullscreen_apps").toArray()) {
            const QString app = v.toString().trimmed();
            if (!app.isEmpty()) cfg.pauseOnFullscreenApps.append(app);
        }
    }
    if (o.contains("pause_on_maximized")) cfg.pauseOnMaximized = o.value("pause_on_maximized").toBool(cfg.pauseOnMaximized);
    if (o.contains("fullscreen_mode")) cfg.fullscreenMode = o.value("fullscreen_mode").toInt(cfg.fullscreenMode);
    if (o.contains("pause_on_battery")) cfg.pauseOnBattery = o.value("pause_on_battery").toBool(cfg.pauseOnBattery);
    if (o.contains("fps_on_battery")) cfg.fpsOnBattery = o.value("fps_on_battery").toInt(cfg.fpsOnBattery);
    if (o.contains("idle_pause_seconds")) cfg.idlePauseSeconds = o.value("idle_pause_seconds").toInt(cfg.idlePauseSeconds);
    if (o.contains("pause_on_lock")) cfg.pauseOnLock = o.value("pause_on_lock").toBool(cfg.pauseOnLock);
    if (o.contains("restore_on_hotplug")) cfg.restoreOnHotplug = o.value("restore_on_hotplug").toBool(cfg.restoreOnHotplug);
    if (o.contains("auto_restart_engine")) cfg.autoRestartEngine = o.value("auto_restart_engine").toBool(cfg.autoRestartEngine);
    if (o.contains("audio_device")) cfg.audioDevice = o.value("audio_device").toString();
    if (o.contains("automute_others")) cfg.automuteOthers = o.value("automute_others").toBool(cfg.automuteOthers);
    if (o.contains("audio_sensitivity")) cfg.audioSensitivity = static_cast<float>(o.value("audio_sensitivity").toDouble(cfg.audioSensitivity));
    if (o.contains("show_tray_icon")) cfg.showTrayIcon = o.value("show_tray_icon").toBool(cfg.showTrayIcon);
    if (o.contains("minimize_to_tray")) cfg.minimizeToTray = o.value("minimize_to_tray").toBool(cfg.minimizeToTray);
    if (o.contains("close_to_tray")) cfg.closeToTray = o.value("close_to_tray").toBool(cfg.closeToTray);
    if (o.contains("start_with_system")) cfg.startWithSystem = o.value("start_with_system").toBool(cfg.startWithSystem);
    if (o.contains("start_in_background")) cfg.startInBackground = o.value("start_in_background").toBool(cfg.startInBackground);
    if (o.contains("restore_on_startup")) cfg.restoreOnStartup = o.value("restore_on_startup").toBool(cfg.restoreOnStartup);
    if (o.contains("transition")) cfg.transition = o.value("transition").toString(cfg.transition);
    if (o.contains("transition_duration_ms")) cfg.transitionDurationMs = o.value("transition_duration_ms").toInt(cfg.transitionDurationMs);
    if (o.contains("transition_mode")) cfg.transitionMode = o.value("transition_mode").toString(cfg.transitionMode);
    if (o.contains("page_size")) cfg.pageSize = o.value("page_size").toInt(cfg.pageSize);
    if (o.contains("monitors")) {
        const QJsonObject monitors = o.value("monitors").toObject();
        for (auto it = monitors.begin(); it != monitors.end(); ++it)
            cfg.monitors.insert(it.key(), monitorFromJson(it.value().toObject()));
    }
    if (o.contains("wallpaper_properties")) {
        const QJsonObject wp = o.value("wallpaper_properties").toObject();
        for (auto it = wp.begin(); it != wp.end(); ++it) {
            if (!it.value().isObject()) continue;
            QVariantMap props;
            const QJsonObject po = it.value().toObject();
            for (auto p = po.begin(); p != po.end(); ++p) props.insert(p.key(), p.value().toVariant());
            cfg.wallpaperProperties.insert(it.key(), props);
        }
    }
    if (o.contains("wallpaper_effects")) cfg.wallpaperEffects = o.value("wallpaper_effects").toObject().toVariantMap();
    if (o.contains("disabled_objects")) cfg.disabledObjects = o.value("disabled_objects").toObject().toVariantMap();
    if (o.contains("favorites")) {
        cfg.favorites.clear();
        for (const auto& v : o.value("favorites").toArray()) cfg.favorites.append(v.toString());
    }
    if (o.contains("history")) {
        cfg.history.clear();
        for (const auto& v : o.value("history").toArray()) cfg.history.append(v.toString());
    }
    if (o.contains("playlists")) cfg.playlists = o.value("playlists").toArray().toVariantList();
    if (o.contains("active_playlist")) cfg.activePlaylist = o.value("active_playlist").toString();
    if (o.contains("playlist_running")) cfg.playlistRunning = o.value("playlist_running").toBool(cfg.playlistRunning);
    return cfg;
}

AppConfig Config::load(const QString& path) {
    const QString p = path.isEmpty() ? Paths::configFile() : path;
    QFile f(p);
    if (!f.exists()) {
        Logger::info("config", "no config at " + p + ", using defaults");
        return AppConfig::defaults();
    }
    if (!f.open(QIODevice::ReadOnly)) {
        Logger::warn("config", "failed to open " + p);
        return AppConfig::defaults();
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        Logger::warn("config", "invalid json in " + p);
        return AppConfig::defaults();
    }
    return fromJson(doc.object());
}

bool Config::save(const AppConfig& cfg, const QString& path) {
    const QString p = path.isEmpty() ? Paths::configFile() : path;
    QDir().mkpath(QFileInfo(p).dir().absolutePath());
    QFile f(p);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        Logger::error("config", "failed to write " + p);
        return false;
    }
    f.write(QJsonDocument(toJson(cfg)).toJson(QJsonDocument::Indented));
    return true;
}

} // namespace lwe
