#include "app/WallpaperModel.h"
#include "core/Config.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include "daemon/WallpaperDaemon.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

#include <QtGlobal>

using namespace lwe;

static void qtMessageHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg) {
    const QString text = qFormatLogMessage(type, ctx, msg);
    switch (type) {
    case QtDebugMsg: Logger::debug("qt", text); break;
    case QtInfoMsg: Logger::info("qt", text); break;
    case QtWarningMsg: Logger::warn("qt", text); break;
    case QtCriticalMsg:
    case QtFatalMsg: Logger::error("qt", text); break;
    }
    if (type == QtFatalMsg) abort();
}

int main(int argc, char* argv[]) {
    qInstallMessageHandler(qtMessageHandler);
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
    const QStringList initialFavorites = daemon.favorites();
    model.setFavorites(QSet<QString>(initialFavorites.begin(), initialFavorites.end()));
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
