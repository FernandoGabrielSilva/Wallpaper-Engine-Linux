#pragma once
#include "daemon/WallpaperDaemon.h"
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>
#include <functional>

namespace lwe {

class TrayController : public QObject {
    Q_OBJECT
public:
    explicit TrayController(WallpaperDaemon* daemon, QObject* parent = nullptr);

    bool isAvailable() const;
    void show();
    void hide();
    void setShowWindowCallback(std::function<void()> cb);
    void setHideWindowCallback(std::function<void()> cb);
    void setOpenSettingsCallback(std::function<void()> cb);
    void refreshMenu();

private:
    void rebuildMenu();
    void addRecentMenu(QMenu* menu);
    void addFavoritesMenu(QMenu* menu);

    WallpaperDaemon* m_daemon = nullptr;
    QSystemTrayIcon* m_tray = nullptr;
    QMenu* m_menu = nullptr;
    std::function<void()> m_showWindow;
    std::function<void()> m_hideWindow;
    std::function<void()> m_openSettings;
};

} // namespace lwe
