#pragma once
#include "app/PropertyModel.h"
#include "backend/WallpaperProcess.h"
#include "core/Config.h"
#include "core/HyprlandIpc.h"
#include "core/Monitor.h"
#include "core/PowerSupply.h"
#include "core/WallpaperProject.h"
#include "core/WallpaperProperties.h"
#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <map>
#include <functional>
#include <memory>

namespace lwe {

struct MonitorSlot {
    QString output;          // e.g. DP-1, HDMI-A-1; empty = window
    QString currentWallpaper;
    int restartAttempts = 0;
    std::unique_ptr<WallpaperProcess> process;
};

class WallpaperDaemon : public QObject {
    Q_OBJECT
    Q_PROPERTY(int wallpaperCount READ wallpaperCount NOTIFY wallpapersChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QStringList monitors READ monitors NOTIFY monitorsChanged)
    Q_PROPERTY(PropertyModel* properties READ properties CONSTANT)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QStringList favorites READ favorites NOTIFY favoritesChanged)
    Q_PROPERTY(QStringList history READ history NOTIFY historyChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(int activeCount READ activeCount NOTIFY activeCountChanged)
public:
    explicit WallpaperDaemon(AppConfig config, QObject* parent = nullptr);
    ~WallpaperDaemon() override;

    Q_INVOKABLE bool scanLibrary();
    Q_INVOKABLE QStringList detectMonitors();
    Q_INVOKABLE bool loadProperties(const QString& wallpaperPath);
    Q_INVOKABLE bool setProperty(const QString& key, const QString& value);
    Q_INVOKABLE QVariantMap currentProperties() const;
    Q_INVOKABLE bool applyWallpaper(const QString& wallpaperPath, const QString& screenRoot = QString());
    Q_INVOKABLE bool applyToAll(const QString& wallpaperPath);
    Q_INVOKABLE bool stopWallpaper(const QString& screenRoot = QString());
    Q_INVOKABLE bool restoreSaved();
    Q_INVOKABLE void reloadConfig();
    Q_INVOKABLE QString engineBinary() const;

    Q_INVOKABLE bool updateSettings(const QVariantMap& patch);
    Q_INVOKABLE bool setMonitorOptions(const QString& output, const QVariantMap& patch);
    Q_INVOKABLE QVariantMap monitorOptions(const QString& output) const;
    Q_INVOKABLE void toggleFavorite(const QString& path);
    Q_INVOKABLE bool clearHistory();
    Q_INVOKABLE bool setPaused(bool paused);
    // Pauses/resumes only the named output (used for Hyprland fullscreen per monitor).
    Q_INVOKABLE void setFullscreenForOutput(const QString& output, bool fullscreen);
    Q_INVOKABLE bool isOutputPaused(const QString& output) const;
    // Re-evaluates the battery pause policy; returns the effective battery-pause state.
    Q_INVOKABLE bool refreshPowerState();
    Q_INVOKABLE bool refreshFullscreenState() const;
    void setLogindHintsForTests(std::function<bool()> idleHint, std::function<bool()> lockedHint);
    void setSinkInputsReaderForTests(std::function<QVector<QVariantMap>()> reader);
    Q_INVOKABLE QVariantMap activeWallpapers() const;
    Q_INVOKABLE bool startPlaylist(const QString& name, const QString& output = QString());
    Q_INVOKABLE bool stopPlaylist();
    Q_INVOKABLE bool nextPlaylistItem();
    Q_INVOKABLE bool screenshotOutput(const QString& output, const QString& filePath);
    Q_INVOKABLE QVariantList playlists() const;

    int wallpaperCount() const { return m_wallpapers.size(); }
    QString status() const { return m_status; }
    QStringList monitors() const { return m_monitorNames; }
    PropertyModel* properties() { return &m_propertyModel; }
    QVariantMap settings() const;
    QStringList favorites() const { return m_config.favorites; }
    QStringList history() const { return m_config.history; }
    bool paused() const { return m_paused; }
    int activeCount() const;
    const QVector<WallpaperProject>& wallpapers() const { return m_wallpapers; }
    const AppConfig& config() const { return m_config; }

signals:
    void wallpapersChanged();
    void monitorsChanged();
    void statusChanged(const QString& status);
    void error(const QString& message);
    void settingsChanged();
    void favoritesChanged(const QStringList& favorites);
    void historyChanged(const QStringList& history);
    void pausedChanged(bool paused);
    void activeCountChanged(int count);
    void activeWallpapersChanged();

private:
    void setStatus(const QString& s);
    void notifyActiveCount();
    MonitorSlot* slotFor(const QString& output);
    LaunchOptions makeLaunchOptions(const QString& wallpaperPath, const QString& screenRoot) const;
    void syncPropertiesLive();
    void recordHistory(const QString& path);
    void saveConfig();
    void onFullscreenChanged(bool fullscreen);
    void onFullscreenMonitorChanged(int monitorId, bool fullscreen, const QString& windowClass);
    bool fullscreenAppAllowed(const QString& windowClass) const;
    void refreshSlotPause(MonitorSlot* slot);
    void refreshAllSlotPauses();
    void refreshPolicyState();
    void refreshHyprlandState();
    void handleMonitorTopologyChange();
    void onEngineStopped(const QString& output, int exitCode);

    AppConfig m_config;
    QVector<WallpaperProject> m_wallpapers;
    std::map<QString, std::unique_ptr<MonitorSlot>> m_slots; // key = output name (or "" for window)
    QStringList m_monitorNames;
    QString m_currentPropertiesWallpaper;
    PropertyModel m_propertyModel;
    HyprlandIpc m_hyprlandIpc;
    QTimer m_powerTimer;
    QString m_status;
    bool m_paused = false; // manual pause (UI), applies to every output
    bool m_batteryPaused = false; // resource policy: paused while on battery
    bool m_idlePaused = false;
    bool m_lockedPaused = false;
    bool m_automuteApplied = false;
    QString m_activeWindowClass; // last known active window class (Hyprland)
    bool m_fullscreenGlobal = false; // fullscreen detected, monitor unknown: pause all
    QSet<QString> m_fullscreenPausedOutputs; // outputs paused by a fullscreen window on them
    QMap<int, QString> m_monitorIds; // Hyprland monitor id -> output name
    std::function<bool()> m_idleHintReader;
    std::function<bool()> m_lockedHintReader;
    std::function<QVector<QVariantMap>()> m_sinkInputsReader;
};

} // namespace lwe
