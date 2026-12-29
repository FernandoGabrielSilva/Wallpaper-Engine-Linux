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
    return m;
}

QJsonObject Config::toJson(const AppConfig& cfg) {
    QJsonObject o;
    o["engine_binary"] = cfg.engineBinary;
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
    QJsonArray fsApps;
    for (const auto& a : cfg.pauseOnFullscreenApps) fsApps.append(a);
    o["pause_on_fullscreen_apps"] = fsApps;
    o["pause_on_battery"] = cfg.pauseOnBattery;
    o["restore_on_hotplug"] = cfg.restoreOnHotplug;
    o["auto_restart_engine"] = cfg.autoRestartEngine;
    o["transition"] = cfg.transition;
    o["transition_duration_ms"] = cfg.transitionDurationMs;
    o["transition_mode"] = cfg.transitionMode;
    QJsonObject mons;
    for (auto it = cfg.monitors.constBegin(); it != cfg.monitors.constEnd(); ++it) {
        mons.insert(it.key(), monitorToJson(it.value()));
    }
    o["monitors"] = mons;
    QJsonObject wp;
    for (auto it = cfg.wallpaperProperties.constBegin(); it != cfg.wallpaperProperties.constEnd(); ++it) {
        QJsonObject props;
        for (auto p = it.value().constBegin(); p != it.value().constEnd(); ++p) {
            props.insert(p.key(), QJsonValue::fromVariant(p.value()));
        }
        wp.insert(it.key(), props);
    }
    o["wallpaper_properties"] = wp;
    QJsonArray favs;
    for (const auto& f : cfg.favorites) favs.append(f);
    o["favorites"] = favs;
    QJsonArray hist;
    for (const auto& h : cfg.history) hist.append(h);
    o["history"] = hist;
    return o;
}

AppConfig Config::fromJson(const QJsonObject& o) {
    AppConfig c = AppConfig::defaults();
    if (o.contains("engine_binary")) c.engineBinary = o.value("engine_binary").toString(c.engineBinary);
    if (o.contains("assets_dir")) c.assetsDir = o.value("assets_dir").toString();
    if (o.contains("workshop_roots") && o.value("workshop_roots").isArray()) {
        c.workshopRoots.clear();
        for (const auto& v : o.value("workshop_roots").toArray()) {
            const QString s = v.toString().trimmed();
            if (!s.isEmpty()) c.workshopRoots.push_back(s);
        }
        if (c.workshopRoots.isEmpty()) c.workshopRoots = Paths::defaultWorkshopRoots();
    }
    if (o.contains("default_wallpaper")) c.defaultWallpaper = o.value("default_wallpaper").toString();
    if (o.contains("scaling_mode")) c.scalingMode = o.value("scaling_mode").toString(c.scalingMode);
    if (o.contains("fps_limit")) c.fpsLimit = o.value("fps_limit").toInt(c.fpsLimit);
    if (o.contains("volume")) c.volume = o.value("volume").toInt(c.volume);
    if (o.contains("muted")) c.muted = o.value("muted").toBool(c.muted);
    if (o.contains("no_audio_processing")) c.noAudioProcessing = o.value("no_audio_processing").toBool(c.noAudioProcessing);
    if (o.contains("pause_on_fullscreen")) c.pauseOnFullscreen = o.value("pause_on_fullscreen").toBool(c.pauseOnFullscreen);
    if (o.contains("pause_on_fullscreen_apps") && o.value("pause_on_fullscreen_apps").isArray()) {
        c.pauseOnFullscreenApps.clear();
        for (const auto& v : o.value("pause_on_fullscreen_apps").toArray()) {
            const QString s = v.toString().trimmed();
            if (!s.isEmpty()) c.pauseOnFullscreenApps.push_back(s);
        }
    }
    if (o.contains("pause_on_battery")) c.pauseOnBattery = o.value("pause_on_battery").toBool(c.pauseOnBattery);
    if (o.contains("restore_on_hotplug")) c.restoreOnHotplug = o.value("restore_on_hotplug").toBool(c.restoreOnHotplug);
    if (o.contains("auto_restart_engine")) c.autoRestartEngine = o.value("auto_restart_engine").toBool(c.autoRestartEngine);
    if (o.contains("transition")) c.transition = o.value("transition").toString(c.transition);
    if (o.contains("transition_duration_ms")) c.transitionDurationMs = o.value("transition_duration_ms").toInt(c.transitionDurationMs);
    if (o.contains("transition_mode")) c.transitionMode = o.value("transition_mode").toString(c.transitionMode);
    if (o.contains("monitors") && o.value("monitors").isObject()) {
        const QJsonObject mons = o.value("monitors").toObject();
        for (auto it = mons.begin(); it != mons.end(); ++it) {
            if (it.value().isObject()) c.monitors.insert(it.key(), monitorFromJson(it.value().toObject()));
        }
    }
    if (o.contains("wallpaper_properties") && o.value("wallpaper_properties").isObject()) {
        const QJsonObject wp = o.value("wallpaper_properties").toObject();
        for (auto it = wp.begin(); it != wp.end(); ++it) {
            if (!it.value().isObject()) continue;
            QVariantMap props;
            const QJsonObject po = it.value().toObject();
            for (auto p = po.begin(); p != po.end(); ++p) props.insert(p.key(), p.value().toVariant());
            c.wallpaperProperties.insert(it.key(), props);
        }
    }
    if (o.contains("favorites") && o.value("favorites").isArray()) {
        for (const auto& v : o.value("favorites").toArray()) {
            const QString s = v.toString();
            if (!s.isEmpty()) c.favorites.push_back(s);
        }
    }
    if (o.contains("history") && o.value("history").isArray()) {
        for (const auto& v : o.value("history").toArray()) {
            const QString s = v.toString();
            if (!s.isEmpty() && !c.history.contains(s)) c.history.push_back(s);
            if (c.history.size() >= AppConfig::kMaxHistory) break;
        }
    }
    return c;
}

AppConfig Config::load(const QString& path) {
    const QString p = path.isEmpty() ? Paths::configFile() : path;
    QFile f(p);
    if (!f.exists()) {
        Logger::info("config", "no config found at " + p + ", using defaults");
        return AppConfig::defaults();
    }
    if (!f.open(QIODevice::ReadOnly)) {
        Logger::warn("config", "failed to open config " + p + ": " + f.errorString());
        return AppConfig::defaults();
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        Logger::warn("config", "invalid config JSON: " + p);
        return AppConfig::defaults();
    }
    Logger::info("config", "loaded config " + p);
    return fromJson(doc.object());
}

bool Config::save(const AppConfig& cfg, const QString& path) {
    const QString p = path.isEmpty() ? Paths::configFile() : path;
    QDir().mkpath(QFileInfo(p).absolutePath());
    QFile f(p);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        Logger::error("config", "failed to write config " + p + ": " + f.errorString());
        return false;
    }
    f.write(QJsonDocument(toJson(cfg)).toJson(QJsonDocument::Indented));
    Logger::info("config", "saved config " + p);
    return true;
}

} // namespace lwe
