#include "app/SingleInstance.h"
#include "app/TrayController.h"
#include "app/WallpaperModel.h"
#include "app/WindowLifecycle.h"
#include "core/AutostartManager.h"
#include "core/Config.h"
#include "core/HyprlandIpc.h"
#include "core/Logger.h"
#include "core/Monitor.h"
#include "core/Paths.h"
#include "daemon/WallpaperDaemon.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSystemTrayIcon>
#include <QTimer>

#include <QtGlobal>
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
    check(engine.exists() && engine.isExecutable(), "external engine binary", cfg.engineBinary);
    const QString nativeBin = cfg.nativeEngineBinary.isEmpty() ? QDir(QCoreApplication::applicationDirPath()).filePath("lwe-engine") : cfg.nativeEngineBinary;
    warn(QFileInfo(nativeBin).isExecutable(), "native engine binary", nativeBin);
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
    warn(QSystemTrayIcon::isSystemTrayAvailable(), "system tray", QSystemTrayIcon::isSystemTrayAvailable() ? "available" : "unavailable");
    warn(AutostartManager::isEnabled(), "autostart", AutostartManager::isEnabled() ? AutostartManager::desktopFilePath() : "disabled");

    fprintf(stdout, "%d issue(s) found\n", issues);
    return issues == 0 ? 0 : 1;
}

static QQuickWindow* findMainWindow(QQmlApplicationEngine& engine) {
    const auto roots = engine.rootObjects();
    for (QObject* obj : roots) {
        if (auto* win = qobject_cast<QQuickWindow*>(obj)) return win;
    }
    return nullptr;
}

int main(int argc, char* argv[]) {
    qInstallMessageHandler(qtMessageHandler);
    QApplication app(argc, argv);
    QApplication::setOrganizationName("linux-wallpaper-engine");
    QApplication::setApplicationName("Linux Wallpaper Engine");
    QApplication::setApplicationVersion("0.1.0");
    QApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle("Basic");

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
    QCommandLineOption backgroundOpt("background", "Start without showing the window");
    QCommandLineOption configOpt({"c", "config"}, "Path to config.json", "path");
    QCommandLineOption applyOpt("apply", "Apply a wallpaper path at startup", "path");
    QCommandLineOption outputOpt("output", "Output name for --apply (empty = window)", "output");
    QCommandLineOption doctorOpt("doctor", "Check engine, Workshop and compositor integration, then exit");
    QCommandLineOption listMonitorsOpt("list-monitors", "Print detected outputs and exit");
    parser.addOption(autostartOpt);
    parser.addOption(headlessOpt);
    parser.addOption(backgroundOpt);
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

    // Single instance: hand off to existing GUI/daemon when present.
    SingleInstance instance;
    QJsonObject handoff;
    handoff["action"] = parser.isSet(applyOpt) ? QStringLiteral("apply") : QStringLiteral("show");
    if (parser.isSet(applyOpt)) {
        handoff["path"] = parser.value(applyOpt);
        handoff["output"] = parser.value(outputOpt);
    }
    if (!instance.tryAcquire()) {
        if (SingleInstance::sendToPrimary(handoff)) {
            Logger::info("app", "another instance is running; handoff sent");
            return 0;
        }
        Logger::warn("app", "single-instance lock exists but handoff failed; continuing");
    }

    WallpaperDaemon daemon(cfg);
    WallpaperModel model;
    QObject::connect(&daemon, &WallpaperDaemon::wallpapersChanged, [&]() {
        model.setProjects(daemon.wallpapers());
    });
    model.setPageSize(cfg.pageSize);
    const QStringList initialFavorites = daemon.favorites();
    model.setFavorites(QSet<QString>(initialFavorites.begin(), initialFavorites.end()));
    QObject::connect(&daemon, &WallpaperDaemon::favoritesChanged, [&](const QStringList& favs) {
        model.setFavorites(QSet<QString>(favs.begin(), favs.end()));
    });
    QObject::connect(&daemon, &WallpaperDaemon::settingsChanged, [&]() {
        model.setPageSize(daemon.config().pageSize);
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

    // Keep autostart desktop file in sync with config (no-op when unchanged by manager logic).
    AutostartManager::setEnabled(cfg.startWithSystem, cfg.startInBackground, QCoreApplication::applicationFilePath());

    if (parser.isSet(headlessOpt)) return app.exec();

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("daemon", &daemon);
    engine.rootContext()->setContextProperty("wallpaperModel", &model);
    engine.rootContext()->setContextProperty("configPath", Paths::configFile());

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     []() { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("LinuxWallpaperEngine"), QStringLiteral("Main"));

    QQuickWindow* window = findMainWindow(engine);
    TrayController tray(&daemon);
    auto showWindow = [window]() {
        if (!window) return;
        window->show();
        window->raise();
        window->requestActivate();
    };
    auto hideWindow = [window]() { if (window) window->hide(); };
    auto toggleWindow = [window, showWindow, hideWindow]() {
        if (!window) return;
        if (window->isVisible()) hideWindow();
        else showWindow();
    };
    tray.setShowWindowCallback(toggleWindow);
    tray.setHideWindowCallback(hideWindow);
    tray.setOpenSettingsCallback(showWindow);
    if (cfg.showTrayIcon) tray.show();

    QObject::connect(&daemon, &WallpaperDaemon::settingsChanged, [&]() {
        if (daemon.config().showTrayIcon) tray.show(); else tray.hide();
    });

    QObject::connect(&instance, &SingleInstance::messageReceived, [&](const QJsonObject& msg) {
        const QString action = msg.value("action").toString();
        if (action == "apply") {
            const QString path = msg.value("path").toString();
            const QString output = msg.value("output").toString();
            if (!path.isEmpty()) {
                daemon.loadProperties(path);
                daemon.applyWallpaper(path, output);
            }
            showWindow();
        } else {
            showWindow();
        }
    });

    const bool startBackground = parser.isSet(backgroundOpt)
        || (parser.isSet(autostartOpt) && cfg.startInBackground)
        || qEnvironmentVariableIsSet("LWE_BACKGROUND")
        || (cfg.startInBackground && qEnvironmentVariableIsSet("LWE_AUTOSTART"));
    if (startBackground) {
        if (window) window->hide();
    } else {
        showWindow();
    }

    return app.exec();
}
