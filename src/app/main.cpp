#include "app/WallpaperModel.h"
#include "core/Config.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include "daemon/WallpaperDaemon.h"

#include <QCommandLineParser>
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

    QCommandLineParser parser;
    parser.setApplicationDescription("Manage and apply Wallpaper Engine wallpapers on Linux/Wayland");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption autostartOpt("autostart", "Restore saved per-monitor wallpapers on startup");
    QCommandLineOption headlessOpt("headless", "Run the daemon without the Qt Quick GUI");
    QCommandLineOption configOpt({"c", "config"}, "Path to config.json", "path");
    QCommandLineOption applyOpt("apply", "Apply a wallpaper path at startup", "path");
    QCommandLineOption outputOpt("output", "Output name for --apply (empty = window)", "output");
    parser.addOption(autostartOpt);
    parser.addOption(headlessOpt);
    parser.addOption(configOpt);
    parser.addOption(applyOpt);
    parser.addOption(outputOpt);
    parser.process(app);

    if (parser.isSet(configOpt)) qputenv("LWE_CONFIG_FILE", parser.value(configOpt).toUtf8());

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

    if (parser.isSet(autostartOpt) || qEnvironmentVariableIsSet("LWE_AUTOSTART")) {
        daemon.restoreSaved();
    }
    if (parser.isSet(applyOpt)) {
        const QString path = parser.value(applyOpt);
        daemon.loadProperties(path);
        if (!daemon.applyWallpaper(path, parser.value(outputOpt))) {
            Logger::error("app", "failed to apply wallpaper: " + path);
            return 1;
        }
    }

    if (parser.isSet(headlessOpt)) return app.exec();

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("daemon", &daemon);
    engine.rootContext()->setContextProperty("wallpaperModel", &model);
    engine.rootContext()->setContextProperty("configPath", Paths::configFile());

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     []() { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("LinuxWallpaperEngine"), QStringLiteral("Main"));

    return app.exec();
}
