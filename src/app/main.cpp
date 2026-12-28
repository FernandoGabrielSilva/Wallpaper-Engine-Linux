#include "app/WallpaperModel.h"
#include "core/Config.h"
#include "core/HyprlandIpc.h"
#include "core/Logger.h"
#include "core/Monitor.h"
#include "core/Paths.h"
#include "daemon/WallpaperDaemon.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QStandardPaths>

#include <QtGlobal>
#include <QTimer>
#include <atomic>
#include <csignal>
#include <cstdio>

using namespace lwe;

static std::atomic<bool> s_quitRequested{false};
static void handleTerminationSignal(int) { s_quitRequested.store(true); }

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

static int runDiagnostics(const AppConfig& cfg) {
    int issues = 0;
    auto check = [&](bool ok, const QString& label, const QString& detail) {
        fprintf(stdout, "[%s] %s: %s\n", ok ? "OK" : "FAIL", label.toUtf8().constData(),
                detail.toUtf8().constData());
        if (!ok) ++issues;
    };
    auto warn = [](bool ok, const QString& label, const QString& detail) {
        fprintf(stdout, "[%s] %s: %s\n", ok ? "OK" : "WARN", label.toUtf8().constData(),
                detail.toUtf8().constData());
    };

    const QFileInfo engine(cfg.engineBinary);
    check(engine.exists() && engine.isExecutable(), "engine binary", cfg.engineBinary);
    const QString assets = cfg.assetsDir.isEmpty()
        ? QDir::homePath() + "/.local/share/Steam/steamapps/common/wallpaper_engine/assets"
        : cfg.assetsDir;
    check(QFileInfo::exists(assets), "assets dir", assets);

    int validRoots = 0;
    for (const auto& root : cfg.workshopRoots) {
        const bool exists = QFileInfo::exists(root);
        if (exists) ++validRoots;
        warn(exists, "workshop root", root);
    }
    check(validRoots > 0, "workshop available", QString::number(validRoots) + " root(s)");
    check(QFileInfo::exists(Paths::controlSocketDir()) ||
              QDir().mkpath(Paths::controlSocketDir()),
          "control socket dir", Paths::controlSocketDir());
    const QString configFile = Paths::configFile();
    const QFileInfo configInfo(configFile);
    check(!configInfo.exists() || configInfo.isWritable(), "config file", configFile);
    check(!qgetenv("WAYLAND_DISPLAY").isEmpty(), "WAYLAND_DISPLAY",
          qgetenv("WAYLAND_DISPLAY").isEmpty() ? "unset" : QString::fromUtf8(qgetenv("WAYLAND_DISPLAY")));
    check(HyprlandIpc::isAvailable(), "Hyprland event socket",
          HyprlandIpc::isAvailable() ? HyprlandIpc::socketPath() : "unavailable (fullscreen pause disabled)");

    fprintf(stdout, "%d issue(s) found\n", issues);
    return issues == 0 ? 0 : 1;
}

int main(int argc, char* argv[]) {
    qInstallMessageHandler(qtMessageHandler);
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("linux-wallpaper-engine");
    QGuiApplication::setApplicationName("Linux Wallpaper Engine");
    QGuiApplication::setApplicationVersion("0.1.0");
    QQuickStyle::setStyle("Basic");

    // Quit gracefully on SIGTERM/SIGINT (e.g. `systemctl stop --user`) so the
    // daemon destructor can stop its engine processes instead of orphaning them.
    // The handler only sets a flag; a timer polls it on the event loop.
    std::signal(SIGTERM, handleTerminationSignal);
    std::signal(SIGINT, handleTerminationSignal);
    QTimer quitTimer;
    quitTimer.setInterval(200);
    QObject::connect(&quitTimer, &QTimer::timeout, &app, [&]() {
        if (s_quitRequested.load()) app.quit();
    });
    quitTimer.start();

    QCommandLineParser parser;
    parser.setApplicationDescription("Manage and apply Wallpaper Engine wallpapers on Linux/Wayland");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption autostartOpt("autostart", "Restore saved per-monitor wallpapers on startup");
    QCommandLineOption headlessOpt("headless", "Run the daemon without the Qt Quick GUI");
    QCommandLineOption configOpt({"c", "config"}, "Path to config.json", "path");
    QCommandLineOption applyOpt("apply", "Apply a wallpaper path at startup", "path");
    QCommandLineOption outputOpt("output", "Output name for --apply (empty = window)", "output");
    QCommandLineOption doctorOpt("doctor", "Check engine, Workshop and compositor integration, then exit");
    QCommandLineOption listMonitorsOpt("list-monitors", "Print detected outputs and exit");
    parser.addOption(autostartOpt);
    parser.addOption(headlessOpt);
    parser.addOption(configOpt);
    parser.addOption(applyOpt);
    parser.addOption(outputOpt);
    parser.addOption(doctorOpt);
    parser.addOption(listMonitorsOpt);
    parser.process(app);

    if (parser.isSet(configOpt)) qputenv("LWE_CONFIG_FILE", parser.value(configOpt).toUtf8());

    AppConfig cfg = Config::load();
    Logger::setLevel(LogLevel::Info);
    Logger::info("app", "config: " + Paths::configFile());
    Logger::info("app", "engine binary: " + cfg.engineBinary);

    if (parser.isSet(doctorOpt)) return runDiagnostics(cfg);
    if (parser.isSet(listMonitorsOpt)) {
        for (const auto& m : MonitorManager::detect()) {
            fprintf(stdout, "%s\t%dx%d@%.0f Hz\n", m.name.toUtf8().constData(), m.width, m.height, m.refreshRate);
        }
        return 0;
    }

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
