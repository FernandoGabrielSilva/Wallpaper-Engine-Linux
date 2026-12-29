#pragma once
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace lwe {

struct MonitorConfig {
    QString wallpaper;
    bool customOptions = false; // use scaling/fps/volume/muted below instead of global settings
    QString scaling = "fit";
    int fps = 0;
    int volume = 100;
    bool muted = false;
    QString audioDevice;
};

struct AppConfig {
    QString engineBinary;          // path to external linux-wallpaperengine binary (compatibility mode)
    QString nativeEngineBinary;    // optional override for owned lwe-engine binary
    QString renderEngine = "native"; // native|external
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
    bool pauseOnMaximized = false;
    int fullscreenMode = 1;        // 1 = maximized or fullscreen, 2 = real fullscreen only
    bool pauseOnBattery = false;
    int fpsOnBattery = 0;          // 0 = keep normal fps policy
    int idlePauseSeconds = 0;      // 0 = disabled
    bool pauseOnLock = false;
    bool restoreOnHotplug = true;
    bool autoRestartEngine = false;
    QString audioDevice;
    bool automuteOthers = false;
    float audioSensitivity = 1.0f;
    bool showTrayIcon = true;
    bool minimizeToTray = true;
    bool closeToTray = true;
    bool startWithSystem = false;
    bool startInBackground = true;
    bool restoreOnStartup = true;
    QString transition = "fade";
    int transitionDurationMs = 1000;
    QString transitionMode = "freeze";
    int pageSize = 24;
    QMap<QString, MonitorConfig> monitors; // key = output name (e.g. HDMI-A-1)
    QMap<QString, QVariantMap> wallpaperProperties; // key = project path -> property overrides
    QVariantMap wallpaperEffects;  // key = wallpaper path, value = object of effect settings
    QVariantMap disabledObjects;   // key = wallpaper path, value = string list/object names
    QStringList favorites;
    QStringList history; // most recent first, bounded
    QVariantList playlists;        // list of playlist objects
    QString activePlaylist;
    bool playlistRunning = false;

    static constexpr int kMaxHistory = 30;
    static AppConfig defaults();
};

class Config {
public:
    static AppConfig load(const QString& path = QString());
    static bool save(const AppConfig& cfg, const QString& path = QString());
    static QJsonObject toJson(const AppConfig& cfg);
    static AppConfig fromJson(const QJsonObject& obj);
};

} // namespace lwe
