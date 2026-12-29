#pragma once
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

namespace lwe {

struct MonitorConfig {
    QString wallpaper;
    bool customOptions = false; // use scaling/fps/volume/muted below instead of global settings
    QString scaling = "fit";
    int fps = 0;
    int volume = 100;
    bool muted = false;
};

struct AppConfig {
    QString engineBinary;          // path to linux-wallpaperengine binary
    QString assetsDir;             // Wallpaper Engine assets/ dir (optional)
    QStringList workshopRoots;     // Steam workshop content dirs (431960)
    QString defaultWallpaper;      // last/default wallpaper path
    QString scalingMode = "fit";   // fit|fill|stretch|default
    int fpsLimit = 0;              // 0 = display
    int volume = 100;
    bool muted = false;
    bool noAudioProcessing = false;
    bool pauseOnFullscreen = false;
    QStringList pauseOnFullscreenApps; // window classes; empty = any app pauses
    bool pauseOnBattery = false;
    bool restoreOnHotplug = true;
    bool autoRestartEngine = false;
    QString transition = "fade";
    int transitionDurationMs = 1000;
    QString transitionMode = "freeze";
    QMap<QString, MonitorConfig> monitors; // key = output name
    QMap<QString, QVariantMap> wallpaperProperties; // key = project path -> property overrides
    QStringList favorites;
    QStringList history; // most recent first, bounded

    static constexpr int kMaxHistory = 30;
    static AppConfig defaults();
};

class Config {
public:
    static AppConfig load(const QString& path = {});
    static bool save(const AppConfig& cfg, const QString& path = {});
    static QJsonObject toJson(const AppConfig& cfg);
    static AppConfig fromJson(const QJsonObject& obj);
};

} // namespace lwe
