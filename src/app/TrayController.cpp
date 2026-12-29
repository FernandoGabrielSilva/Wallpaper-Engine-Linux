#include "app/TrayController.h"
#include <QAction>
#include <QApplication>
#include <QFileInfo>

namespace lwe {

TrayController::TrayController(WallpaperDaemon* daemon, QObject* parent)
    : QObject(parent), m_daemon(daemon) {
    m_tray = new QSystemTrayIcon(this);
    m_tray->setIcon(QIcon::fromTheme("preferences-desktop-wallpaper", QIcon::fromTheme("applications-graphics")));
    m_tray->setToolTip(QStringLiteral("Linux Wallpaper Engine"));
    m_menu = new QMenu();
    m_tray->setContextMenu(m_menu);

    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            if (m_showWindow) m_showWindow();
        }
    });
    if (m_daemon) {
        connect(m_daemon, &WallpaperDaemon::activeCountChanged, this, [this](int) { rebuildMenu(); });
        connect(m_daemon, &WallpaperDaemon::pausedChanged, this, [this](bool) { rebuildMenu(); });
        connect(m_daemon, &WallpaperDaemon::historyChanged, this, [this](const QStringList&) { rebuildMenu(); });
        connect(m_daemon, &WallpaperDaemon::favoritesChanged, this, [this](const QStringList&) { rebuildMenu(); });
        connect(m_daemon, &WallpaperDaemon::settingsChanged, this, [this]() { rebuildMenu(); });
    }
    rebuildMenu();
}

bool TrayController::isAvailable() const {
    return QSystemTrayIcon::isSystemTrayAvailable();
}

void TrayController::show() {
    if (!isAvailable()) return;
    m_tray->show();
}

void TrayController::hide() {
    if (m_tray) m_tray->hide();
}

void TrayController::setShowWindowCallback(std::function<void()> cb) { m_showWindow = std::move(cb); }
void TrayController::setHideWindowCallback(std::function<void()> cb) { m_hideWindow = std::move(cb); }
void TrayController::setOpenSettingsCallback(std::function<void()> cb) { m_openSettings = std::move(cb); }
void TrayController::refreshMenu() { rebuildMenu(); }

void TrayController::addRecentMenu(QMenu* menu) {
    QMenu* recent = menu->addMenu(QStringLiteral("Recentes"));
    const QStringList items = m_daemon ? m_daemon->history() : QStringList{};
    if (items.isEmpty()) {
        QAction* empty = recent->addAction(QStringLiteral("(vazio)"));
        empty->setEnabled(false);
        return;
    }
    int count = 0;
    for (const QString& p : items) {
        if (count++ >= 8) break;
        QAction* a = recent->addAction(QFileInfo(p).fileName().isEmpty() ? p : QFileInfo(p).fileName());
        a->setToolTip(p);
        connect(a, &QAction::triggered, this, [this, p]() { if (m_daemon) m_daemon->applyToAll(p); });
    }
}

void TrayController::addFavoritesMenu(QMenu* menu) {
    QMenu* fav = menu->addMenu(QStringLiteral("Favoritos"));
    const QStringList items = m_daemon ? m_daemon->favorites() : QStringList{};
    if (items.isEmpty()) {
        QAction* empty = fav->addAction(QStringLiteral("(vazio)"));
        empty->setEnabled(false);
        return;
    }
    int count = 0;
    for (const QString& p : items) {
        if (count++ >= 8) break;
        QAction* a = fav->addAction(QFileInfo(p).fileName().isEmpty() ? p : QFileInfo(p).fileName());
        a->setToolTip(p);
        connect(a, &QAction::triggered, this, [this, p]() { if (m_daemon) m_daemon->applyToAll(p); });
    }
}

void TrayController::rebuildMenu() {
    if (!m_menu) return;
    m_menu->clear();

    QAction* showAction = m_menu->addAction(QStringLiteral("Mostrar/Ocultar"));
    connect(showAction, &QAction::triggered, this, [this]() {
        if (m_showWindow) m_showWindow();
    });

    m_menu->addSeparator();
    const bool paused = m_daemon && m_daemon->paused();
    QAction* pauseAction = m_menu->addAction(paused ? QStringLiteral("Retomar") : QStringLiteral("Pausar"));
    connect(pauseAction, &QAction::triggered, this, [this, paused]() { if (m_daemon) m_daemon->setPaused(!paused); });

    QAction* nextAction = m_menu->addAction(QStringLiteral("Próximo (playlist)"));
    connect(nextAction, &QAction::triggered, this, [this]() { if (m_daemon) m_daemon->nextPlaylistItem(); });

    addRecentMenu(m_menu);
    addFavoritesMenu(m_menu);

    m_menu->addSeparator();
    QAction* stopAction = m_menu->addAction(QStringLiteral("Parar wallpapers"));
    connect(stopAction, &QAction::triggered, this, [this]() {
        if (!m_daemon) return;
        const QVariantMap active = m_daemon->activeWallpapers();
        if (active.isEmpty()) {
            m_daemon->stopWallpaper(QString());
            return;
        }
        for (auto it = active.constBegin(); it != active.constEnd(); ++it) {
            const QString out = it.key() == "window" ? QString() : it.key();
            m_daemon->stopWallpaper(out);
        }
    });

    QAction* settingsAction = m_menu->addAction(QStringLiteral("Configurações"));
    connect(settingsAction, &QAction::triggered, this, [this]() { if (m_openSettings) m_openSettings(); });

    m_menu->addSeparator();
    QAction* quitAction = m_menu->addAction(QStringLiteral("Sair"));
    connect(quitAction, &QAction::triggered, this, [this]() {
        if (m_tray) m_tray->hide();
        QCoreApplication::quit();
    });
}

} // namespace lwe
