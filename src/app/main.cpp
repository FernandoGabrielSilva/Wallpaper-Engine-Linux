#include "app/WallpaperModel.h"
#include "core/Config.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include "daemon/WallpaperDaemon.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

using namespace lwe;

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("linux-wallpaper-engine");
    QGuiApplication::setApplicationName("Linux Wallpaper Engine");
    QGuiApplication::setApplicationVersion("0.1.0");
    QQuickStyle::setStyle("Basic");

    AppConfig cfg = Config::load();
    Logger::setLevel(LogLevel::Info);
    Logger::info("app", "config: " + Paths::configFile());
    Logger::info("app", "engine binary: " + cfg.engineBinary);

    WallpaperDaemon daemon(cfg);
    WallpaperModel model;
    QObject::connect(&daemon, &WallpaperDaemon::wallpapersChanged, [&]() {
        model.setProjects(daemon.wallpapers());
    });
    model.setFavorites(QSet<QString>(daemon.favorites().begin(), daemon.favorites().end()));
    QObject::connect(&daemon, &WallpaperDaemon::favoritesChanged, [&](const QStringList& favs) {
        model.setFavorites(QSet<QString>(favs.begin(), favs.end()));
    });
    daemon.scanLibrary();
    if (qEnvironmentVariableIsSet("LWE_AUTOSTART")) {
        daemon.restoreSaved();
    }

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("daemon", &daemon);
    engine.rootContext()->setContextProperty("wallpaperModel", &model);
    engine.rootContext()->setContextProperty("configPath", Paths::configFile());

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     []() { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("LinuxWallpaperEngine"), QStringLiteral("Main"));

    return app.exec();
}
