#include "app/WallpaperModel.h"
#include "app/SingleInstance.h"
#include "app/WindowLifecycle.h"
#include "core/PkgReader.h"
#include "core/TexReader.h"
#include "backend/ControlClient.h"
#include "core/Config.h"
#include "core/Monitor.h"
#include "core/Paths.h"
#include "core/PowerSupply.h"
#include "core/WallpaperProperties.h"
#include "core/WallpaperResolver.h"
#include "core/PlaylistScheduler.h"
#include "core/AutostartManager.h"
#include "daemon/PauseRules.h"
#include "daemon/WallpaperDaemon.h"
#include "steam/SteamLibraryScanner.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QtTest>
#include <cerrno>
#include <csignal>
#include <unistd.h>

class CoreTests : public QObject {
    Q_OBJECT

private slots:
    void init() {
        qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
        qunsetenv("LWE_CONFIG_FILE");
    }

    void controlRequestMatchesEngineProtocol() {
        lwe::EngineSwitchRequest r;
        r.path = "/tmp/wp";
        r.properties.insert("ambience", "0.5");
        r.transition = "fade";
        r.transitionDurationMs = 800;
        r.transitionMode = "continue";
        r.hasFps = true;
        r.fps = 60;
        const QJsonObject o = QJsonDocument::fromJson(lwe::ControlClient::encodeRequest(r)).object();
        QCOMPARE(o.value("properties").toObject().value("ambience").toString(), QString("0.5"));
        QCOMPARE(o.value("transition").toInt(), 0);
        QCOMPARE(o.value("transition_time_ms").toInt(), 800);
        QCOMPARE(o.value("transition_mode").toString(), QString("continue"));
        QCOMPARE(o.value("fps").toInt(), 60);
    }

    void controlKeySanitizes() {
        QCOMPARE(lwe::ControlClient::controlKey("HDMI-A-1", "background"), QString("HDMI-A-1-background"));
        QCOMPARE(lwe::ControlClient::controlKey("", ""), QString("window"));
    }

    void handoffSendsEngineCompatibleJson() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.path().toUtf8());

        QLocalServer server;
        const QString socketPath = dir.filePath("linux-wallpaperengine/window.sock");
        QVERIFY(server.listen(socketPath));
        QByteArray received;
        connect(&server, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* client = server.nextPendingConnection();
            connect(client, &QLocalSocket::readyRead, this, [&, client]() {
                received += client->readAll();
                if (received.endsWith('\n')) {
                    client->write("{\"ok\":true}\n");
                    client->flush();
                    client->disconnectFromServer();
                }
            });
        });

        lwe::EngineSwitchRequest request;
        request.path = "/tmp/wp";
        request.properties.insert("ambience", "0.4");
        request.transition = "fade";
        request.transitionDurationMs = 1000;
        request.transitionMode = "freeze";
        request.hasVolume = true;
        request.volume = 80;
        QString err;
        QVERIFY(lwe::ControlClient::tryHandoff("window", request, &err));
        QTRY_VERIFY(!received.isEmpty());

        const QJsonObject o = QJsonDocument::fromJson(received).object();
        QCOMPARE(o.value("path").toString(), QString("/tmp/wp"));
        QCOMPARE(o.value("properties").toObject().value("ambience").toString(), QString("0.4"));
        QCOMPARE(o.value("transition").toInt(), 0);
        QCOMPARE(o.value("transition_time_ms").toInt(), 1000);
        QCOMPARE(o.value("transition_mode").toString(), QString("freeze"));
        QCOMPARE(o.value("volume").toDouble(), 80.0);
        QVERIFY(!o.contains("has_fps"));

        server.close();
        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR");
        else qputenv("XDG_RUNTIME_DIR", oldRuntime);
    }

    void propertiesLoadFromProjectJson() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile f(dir.filePath("project.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"general":{"properties":{"a":{"type":"slider","text":"A","min":0,"max":1,"value":0.25},"b":{"type":"bool","text":"B","value":true},"l":{"type":"text","text":"Header","value":false}}}})");
        f.close();
        lwe::WallpaperProperties p;
        QVERIFY(p.loadProject(dir.filePath("project.json")));
        QCOMPARE(p.count(), 2);
        QCOMPARE(p.all()[0].value, QString("0.25"));
        QCOMPARE(p.all()[1].value, QString("true"));
    }

    void propertyColorsAndConditions() {
        QCOMPARE(lwe::WallpaperProperties::colorToHex("0.28235 0.40392 0.54118"), QString("#48678a"));
        QCOMPARE(lwe::WallpaperProperties::colorToHex("1 0 0"), QString("#ff0000"));
        QCOMPARE(lwe::WallpaperProperties::hexToColor("#ff0000"), QString("1 0 0"));

        const QMap<QString, QString> vals{
            {"a", "true"}, {"b", "false"}, {"n", "1"}, {"mode", "night"}
        };
        QVERIFY(lwe::WallpaperProperties::evaluateCondition("", vals));
        QVERIFY(lwe::WallpaperProperties::evaluateCondition("a.value", vals));
        QVERIFY(lwe::WallpaperProperties::evaluateCondition("a.value && n.value == 1", vals));
        QVERIFY(lwe::WallpaperProperties::evaluateCondition("mode.value == 'night' || b.value", vals));
        QVERIFY(lwe::WallpaperProperties::evaluateCondition("!b.value && n.value > 0", vals));
        QVERIFY(!lwe::WallpaperProperties::evaluateCondition("b.value", vals));
        QVERIFY(!lwe::WallpaperProperties::evaluateCondition("missing.value", vals));
        QVERIFY(!lwe::WallpaperProperties::evaluateCondition("a.value && b.value", vals));
    }

    void wallpaperModelFilters() {
        lwe::WallpaperModel model;
        QVector<lwe::WallpaperProject> projects(3);
        projects[0].id = "10"; projects[0].title = "Rainy Night"; projects[0].type = lwe::WallpaperType::Scene;
        projects[0].path = "/wp/10"; projects[0].valid = true;
        projects[1].id = "20"; projects[1].title = "Cozy Winter"; projects[1].type = lwe::WallpaperType::Video;
        projects[1].path = "/wp/20"; projects[1].valid = true;
        projects[2].id = "30"; projects[2].title = "Winter Scene"; projects[2].type = lwe::WallpaperType::Scene;
        projects[2].path = "/wp/30"; projects[2].valid = true;
        model.setProjects(projects);
        QCOMPARE(model.rowCount(), 3);

        model.setSearchText("winter");
        QCOMPARE(model.rowCount(), 2);
        model.setFilterType("scene");
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.pathAt(0), QString("/wp/30"));

        model.setSearchText("");
        model.setFilterType("all");
        model.setOnlyFavorites(true);
        QCOMPARE(model.rowCount(), 0);
        model.setFavorites({"/wp/10", "/wp/20"});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(0, 0), lwe::WallpaperModel::FavoriteRole).toBool(), true);
    }

    void configRoundTrip() {
        QTemporaryDir dir;
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.fpsLimit = 45;
        lwe::MonitorConfig mc;
        mc.wallpaper = "path";
        mc.fps = 30;
        mc.volume = 80;
        cfg.monitors.insert("HDMI-A-1", mc);
        cfg.wallpaperProperties.insert("/tmp/wp", QVariantMap{{"a", "0.5"}});
        cfg.pauseOnFullscreen = true;
        cfg.autoRestartEngine = true;
        cfg.restoreOnHotplug = false;
        cfg.favorites.append("/tmp/fav");
        cfg.history.append("/tmp/hist");
        QVERIFY(lwe::Config::save(cfg, dir.filePath("cfg.json")));
        const auto loaded = lwe::Config::load(dir.filePath("cfg.json"));
        QCOMPARE(loaded.fpsLimit, 45);
        QCOMPARE(loaded.monitors.value("HDMI-A-1").fps, 30);
        QCOMPARE(loaded.wallpaperProperties.value("/tmp/wp").value("a").toString(), QString("0.5"));
        QCOMPARE(loaded.favorites, QStringList{"/tmp/fav"});
        QCOMPARE(loaded.history, QStringList{"/tmp/hist"});
        QVERIFY(loaded.pauseOnFullscreen);
        QVERIFY(loaded.autoRestartEngine);
        QVERIFY(!loaded.restoreOnHotplug);
    }

    void libraryFoldersVdfParser() {
        const QByteArray vdf =
            "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"/home/user/.local/share/Steam\"\n\t\t\"apps\"\n\t\t{\n\t\t\t\"431960\"\t\t\"123\"\n\t\t}\n\t}\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"/mnt/games/SteamLibrary\"\n\t}\n}\n";
        const QStringList paths = lwe::Paths::parseLibraryFolders(vdf);
        const QStringList expected{"/home/user/.local/share/Steam", "/mnt/games/SteamLibrary"};
        QCOMPARE(paths, expected);
    }

    void scannerFindsValidProject() {
        QTemporaryDir dir;
        QDir().mkpath(dir.filePath("root/123"));
        QFile f(dir.filePath("root/123/project.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"title":"Test","file":"scene.json","type":"scene","preview":"preview.png"})");
        f.close();
        lwe::SteamLibraryScanner scanner({dir.filePath("root")});
        const auto found = scanner.scan();
        QCOMPARE(found.size(), 1);
        QCOMPARE(found[0].title, QString("Test"));
        QCOMPARE(found[0].type, lwe::WallpaperType::Scene);
        QVERIFY(found[0].valid);
    }

    void monitorParsers() {
        const auto hypr = lwe::MonitorManager::parseHyprland(R"([{"id":0,"name":"HDMI-A-1","width":1920,"height":1080,"refreshRate":60,"x":0,"y":0,"focused":true,"disabled":false},{"name":"DP-2","disabled":true}])");
        QCOMPARE(hypr.size(), 1);
        QCOMPARE(hypr[0].id, 0);
        QCOMPARE(hypr[0].name, QString("HDMI-A-1"));
        QCOMPARE(hypr[0].width, 1920);
        QVERIFY(hypr[0].primary);

        const auto wlr = lwe::MonitorManager::parseWlrRandr(R"([{"name":"DP-1","make":"Dell","model":"U2723","enabled":true,"modes":[{"width":1920,"height":1080,"refresh":60000,"current":false},{"width":2560,"height":1440,"refresh":60000,"current":true}]}])");
        QCOMPARE(wlr.size(), 1);
        QCOMPARE(wlr[0].name, QString("DP-1"));
        QCOMPARE(wlr[0].width, 2560);
        QCOMPARE(wlr[0].refreshRate, 60.0);

        const auto sway = lwe::MonitorManager::parseSway(R"([{"name":"eDP-1","make":"LG","active":true,"current_mode":{"width":1920,"height":1080,"refresh":120000}}])");
        QCOMPARE(sway.size(), 1);
        QCOMPARE(sway[0].refreshRate, 120.0);

        const auto xrandr = lwe::MonitorManager::parseXrandr(
            "Screen 0: minimum 320 x 200\n"
            "HDMI-A-1 connected primary 1920x1080+0+0 344mm x 194mm\n"
            "   1920x1080     60.00*+  50.00  \n"
            "DP-1 disconnected (normal left inverted right x axis y axis)\n");
        QCOMPARE(xrandr.size(), 1);
        QCOMPARE(xrandr[0].name, QString("HDMI-A-1"));
        QCOMPARE(xrandr[0].width, 1920);
        QCOMPARE(xrandr[0].refreshRate, 60.0);
        QVERIFY(xrandr[0].primary);
    }

    void powerSupplyParsing() {
        auto makeSupply = [](const QString& root, const QString& name, const QMap<QString, QString>& files) {
            const QDir base = QDir(root).filePath(name);
            QDir().mkpath(base.path());
            for (auto it = files.begin(); it != files.end(); ++it) {
                QFile f(base.filePath(it.key()));
                QVERIFY(f.open(QIODevice::WriteOnly));
                f.write(it.value().toUtf8());
            }
        };

        QTemporaryDir batOnly;
        QVERIFY(batOnly.isValid());
        makeSupply(batOnly.path(), "BAT0", {{"type", "Battery\n"}, {"present", "1\n"}, {"status", "Discharging\n"}});
        QVERIFY(lwe::PowerSupply::hasBattery(batOnly.path()));
        QVERIFY(lwe::PowerSupply::isOnBattery(batOnly.path()));

        QTemporaryDir acOnline;
        QVERIFY(acOnline.isValid());
        makeSupply(acOnline.path(), "BAT0", {{"type", "Battery\n"}, {"present", "1\n"}});
        makeSupply(acOnline.path(), "AC0", {{"type", "Mains\n"}, {"online", "1\n"}});
        QVERIFY(lwe::PowerSupply::hasBattery(acOnline.path()));
        QVERIFY(!lwe::PowerSupply::isOnBattery(acOnline.path()));

        QTemporaryDir acOffline;
        QVERIFY(acOffline.isValid());
        makeSupply(acOffline.path(), "BAT0", {{"type", "Battery\n"}, {"present", "1\n"}});
        makeSupply(acOffline.path(), "AC0", {{"type", "Mains\n"}, {"online", "0\n"}});
        QVERIFY(lwe::PowerSupply::isOnBattery(acOffline.path()));

        QTemporaryDir desktop;
        QVERIFY(desktop.isValid());
        makeSupply(desktop.path(), "AC0", {{"type", "Mains\n"}, {"online", "0\n"}});
        QVERIFY(!lwe::PowerSupply::hasBattery(desktop.path()));
        QVERIFY(!lwe::PowerSupply::isOnBattery(desktop.path()));

        QTemporaryDir empty;
        QVERIFY(empty.isValid());
        QVERIFY(!lwe::PowerSupply::isOnBattery(empty.path()));
        QVERIFY(!lwe::PowerSupply::isOnBattery(empty.path() + "/nonexistent"));
    }

    void daemonBatteryPause() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QString psRoot = dir.filePath("power");
        QDir().mkpath(QDir(psRoot).filePath("BAT0"));
        auto writePs = [&](const QString& file, const QString& value) {
            QFile f(QDir(psRoot).filePath("BAT0/" + file));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(value.toUtf8());
        };
        writePs("type", "Battery\n");
        writePs("present", "1\n");
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        const QByteArray oldPsRoot = qgetenv("LWE_POWER_SUPPLY_ROOT");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_POWER_SUPPLY_ROOT", psRoot.toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        const QString fakeEngine = dir.filePath("fake-engine.sh");
        QFile script(fakeEngine);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nsleep 30\n");
        script.close();
        QVERIFY(QFile::setPermissions(fakeEngine, QFile::ExeOwner | QFile::ReadOwner));

        QFile wp(dir.filePath("wallpaper"));
        QVERIFY(wp.open(QIODevice::WriteOnly));
        wp.write("{}");
        wp.close();

        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = fakeEngine;
        cfg.pauseOnBattery = true;
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(daemon.applyWallpaper(wp.fileName(), ""));
        // Battery policy is re-evaluated explicitly (the 5s timer does the same live).
        QVERIFY(daemon.refreshPowerState());
        QVERIFY(daemon.isOutputPaused(""));
        QVERIFY(!daemon.paused()); // manual pause untouched

        // Plug in AC: a Mains supply coming online ends the battery pause.
        QDir().mkpath(QDir(psRoot).filePath("AC0"));
        QFile ac(QDir(psRoot).filePath("AC0/online"));
        QVERIFY(ac.open(QIODevice::WriteOnly));
        ac.write("1\n");
        ac.close();
        QFile acType(QDir(psRoot).filePath("AC0/type"));
        QVERIFY(acType.open(QIODevice::WriteOnly));
        acType.write("Mains\n");
        acType.close();
        QVERIFY(!daemon.refreshPowerState());
        QVERIFY(!daemon.isOutputPaused(""));

        QVERIFY(daemon.stopWallpaper(""));
        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR");
        else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        if (oldPsRoot.isEmpty()) qunsetenv("LWE_POWER_SUPPLY_ROOT");
        else qputenv("LWE_POWER_SUPPLY_ROOT", oldPsRoot);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void monitorOptionsOverride() {
        QTemporaryDir dir;
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.engineBinary = "/bin/true";
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(!daemon.setMonitorOptions("", {{"fps", 30}}));
        QVERIFY(daemon.setMonitorOptions("HDMI-A-1", {{"fps", 45}, {"scaling", "fill"}, {"volume", 40}, {"muted", true}}));
        const auto opts = daemon.monitorOptions("HDMI-A-1");
        QVERIFY(opts.value("customOptions").toBool());
        QCOMPARE(opts.value("fps").toInt(), 45);
        QCOMPARE(opts.value("scaling").toString(), QString("fill"));
        QCOMPARE(opts.value("volume").toInt(), 40);
        QVERIFY(opts.value("muted").toBool());
        QVERIFY(!daemon.setMonitorOptions("HDMI-A-1", {{"scaling", "invalid"}}));

        const auto loaded = lwe::Config::load(dir.filePath("cfg.json"));
        QVERIFY(loaded.monitors.value("HDMI-A-1").customOptions);
        QCOMPARE(loaded.monitors.value("HDMI-A-1").fps, 45);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonPauseAndActiveCount() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        const QString fakeEngine = dir.filePath("fake-engine.sh");
        QFile script(fakeEngine);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nsleep 30\n");
        script.close();
        QVERIFY(QFile::setPermissions(fakeEngine, QFile::ExeOwner | QFile::ReadOwner));

        QFile wp(dir.filePath("wallpaper"));
        QVERIFY(wp.open(QIODevice::WriteOnly));
        wp.write("{}");
        wp.close();

        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = fakeEngine;
        lwe::WallpaperDaemon daemon(cfg);
        QCOMPARE(daemon.activeCount(), 0);
        QVERIFY(daemon.applyWallpaper(wp.fileName(), ""));
        QCOMPARE(daemon.activeCount(), 1);
        QVERIFY(!daemon.paused());
        QVERIFY(daemon.setPaused(true));
        QVERIFY(daemon.paused());
        QVERIFY(daemon.setPaused(false));
        QVERIFY(!daemon.paused());
        QVERIFY(daemon.stopWallpaper(""));
        QCOMPARE(daemon.activeCount(), 0);

        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR");
        else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonFullscreenPausesOnlyOneOutput() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        const QString fakeEngine = dir.filePath("fake-engine.sh");
        QFile script(fakeEngine);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nsleep 30\n");
        script.close();
        QVERIFY(QFile::setPermissions(fakeEngine, QFile::ExeOwner | QFile::ReadOwner));

        QFile wp(dir.filePath("wallpaper"));
        QVERIFY(wp.open(QIODevice::WriteOnly));
        wp.write("{}");
        wp.close();

        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = fakeEngine;
        cfg.pauseOnFullscreen = true;
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(daemon.applyWallpaper(wp.fileName(), "DP-1"));
        QVERIFY(daemon.applyWallpaper(wp.fileName(), "HDMI-A-1"));
        QCOMPARE(daemon.activeCount(), 2);
        QVERIFY(!daemon.isOutputPaused("DP-1"));
        QVERIFY(!daemon.isOutputPaused("HDMI-A-1"));

        daemon.setFullscreenForOutput("HDMI-A-1", true);
        QVERIFY(daemon.isOutputPaused("HDMI-A-1"));
        QVERIFY(!daemon.isOutputPaused("DP-1"));
        QVERIFY(!daemon.paused()); // manual pause untouched

        // Manual pause still wins over the end of a fullscreen window.
        QVERIFY(daemon.setPaused(true));
        daemon.setFullscreenForOutput("HDMI-A-1", false);
        QVERIFY(daemon.isOutputPaused("HDMI-A-1"));
        QVERIFY(daemon.isOutputPaused("DP-1"));

        QVERIFY(daemon.setPaused(false));
        QVERIFY(!daemon.isOutputPaused("HDMI-A-1"));
        QVERIFY(!daemon.isOutputPaused("DP-1"));

        QVERIFY(daemon.stopWallpaper("DP-1"));
        QVERIFY(daemon.stopWallpaper("HDMI-A-1"));
        QCOMPARE(daemon.activeCount(), 0);

        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR");
        else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonStopsEngineOnDestruction() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        const QString pidFile = dir.filePath("engine.pid");
        const QString fakeEngine = dir.filePath("fake-engine.sh");
        QFile script(fakeEngine);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write(QString("#!/bin/sh\necho $$ > %1\nsleep 30\n").arg(pidFile).toUtf8());
        script.close();
        QVERIFY(QFile::setPermissions(fakeEngine, QFile::ExeOwner | QFile::ReadOwner));

        QFile wp(dir.filePath("wallpaper"));
        QVERIFY(wp.open(QIODevice::WriteOnly));
        wp.write("{}");
        wp.close();

        qint64 enginePid = 0;
        {
            lwe::AppConfig cfg = lwe::AppConfig::defaults();
            cfg.renderEngine = "external";
            cfg.engineBinary = fakeEngine;
            lwe::WallpaperDaemon daemon(cfg);
            QVERIFY(daemon.applyWallpaper(wp.fileName(), ""));
            QTRY_VERIFY(QFile::exists(pidFile));
            QFile pf(pidFile);
            QVERIFY(pf.open(QIODevice::ReadOnly));
            enginePid = pf.readAll().trimmed().toLongLong();
        } // daemon destruction must stop the owned engine process
        QVERIFY(enginePid > 0);
        QTRY_VERIFY(::kill(static_cast<pid_t>(enginePid), 0) != 0 && errno == ESRCH);

        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR");
        else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonHandoffCountsActive() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        // Fake external engine instance accepting handoff on the window socket.
        QLocalServer server;
        const QString socketPath = dir.filePath("runtime/linux-wallpaperengine/window.sock");
        QVERIFY(server.listen(socketPath));
        connect(&server, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* client = server.nextPendingConnection();
            connect(client, &QLocalSocket::readyRead, this, [client]() {
                client->readAll();
                client->write("{\"ok\":true}\n");
                client->flush();
                client->disconnectFromServer();
            });
        });

        QFile wp(dir.filePath("wallpaper"));
        QVERIFY(wp.open(QIODevice::WriteOnly));
        wp.write("{}");
        wp.close();

        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = "/bin/true";
        lwe::WallpaperDaemon daemon(cfg);
        QCOMPARE(daemon.activeCount(), 0);
        QVERIFY(daemon.applyWallpaper(wp.fileName(), ""));
        // Handoff target is external: active, but not owned/pausable by the daemon.
        QCOMPARE(daemon.activeCount(), 1);
        QVERIFY(daemon.stopWallpaper(""));
        QCOMPARE(daemon.activeCount(), 0);

        server.close();
        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR");
        else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonSettingsAndHistory() {
        QTemporaryDir dir;
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        lwe::WallpaperDaemon daemon(cfg);

        QVERIFY(daemon.updateSettings({
            {"fpsLimit", 999},
            {"volume", -5},
            {"scalingMode", "invalid"},
            {"pauseOnFullscreen", true},
            {"pauseOnFullscreenApps", "steam\nmpv, discord"},
            {"pauseOnBattery", true},
            {"autoRestartEngine", true},
            {"restoreOnHotplug", false},
            {"transitionMode", "continue"},
            {"workshopRoots", "/tmp/roots\n/tmp/roots2"}
        }));
        QCOMPARE(daemon.config().fpsLimit, 240);
        QCOMPARE(daemon.config().volume, 0);
        QCOMPARE(daemon.config().scalingMode, QString("fit"));
        QVERIFY(daemon.config().pauseOnFullscreen);
        QCOMPARE(daemon.config().pauseOnFullscreenApps, (QStringList{"steam", "mpv", "discord"}));
        QVERIFY(daemon.config().pauseOnBattery);
        QVERIFY(daemon.config().autoRestartEngine);
        QVERIFY(!daemon.config().restoreOnHotplug);
        QCOMPARE(daemon.config().transitionMode, QString("continue"));
        const QStringList expectedRoots{"/tmp/roots", "/tmp/roots2"};
        QCOMPARE(daemon.config().workshopRoots, expectedRoots);

        daemon.toggleFavorite("/tmp/wp1");
        QCOMPARE(daemon.favorites(), QStringList{"/tmp/wp1"});
        daemon.toggleFavorite("/tmp/wp1");
        QVERIFY(daemon.favorites().isEmpty());

        const auto reloaded = lwe::Config::load(dir.filePath("cfg.json"));
        QCOMPARE(reloaded.fpsLimit, 240);
        QVERIFY(reloaded.pauseOnFullscreen);
        QVERIFY(reloaded.pauseOnBattery);
        QCOMPARE(reloaded.pauseOnFullscreenApps, (QStringList{"steam", "mpv", "discord"}));
    }

    void configNativeDefaultsAndNewFields() {
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        QCOMPARE(cfg.renderEngine, QString("native"));
        QCOMPARE(cfg.nativeEngineBinary, QString());
        QVERIFY(cfg.showTrayIcon);
        QVERIFY(cfg.minimizeToTray);
        QVERIFY(cfg.closeToTray);
        QVERIFY(!cfg.startWithSystem);
        QVERIFY(cfg.startInBackground);
        QVERIFY(cfg.restoreOnStartup);
        QCOMPARE(cfg.fullscreenMode, 1);
        QVERIFY(!cfg.pauseOnMaximized);
        QCOMPARE(cfg.fpsOnBattery, 0);
        QCOMPARE(cfg.idlePauseSeconds, 0);
        QVERIFY(!cfg.pauseOnLock);
        QVERIFY(cfg.audioDevice.isEmpty());
        QVERIFY(!cfg.automuteOthers);
        QCOMPARE(cfg.audioSensitivity, 1.0f);
        QCOMPARE(cfg.pageSize, 24);
        QVERIFY(cfg.wallpaperEffects.isEmpty());
        QVERIFY(cfg.disabledObjects.isEmpty());
        QVERIFY(cfg.playlists.isEmpty());
        QVERIFY(cfg.activePlaylist.isEmpty());
        QVERIFY(!cfg.playlistRunning);

        cfg.renderEngine = "external";
        cfg.nativeEngineBinary = "/tmp/lwe-engine";
        cfg.showTrayIcon = false;
        cfg.minimizeToTray = false;
        cfg.closeToTray = false;
        cfg.startWithSystem = true;
        cfg.startInBackground = false;
        cfg.restoreOnStartup = false;
        cfg.fullscreenMode = 2;
        cfg.pauseOnMaximized = true;
        cfg.fpsOnBattery = 24;
        cfg.idlePauseSeconds = 300;
        cfg.pauseOnLock = true;
        cfg.audioDevice = "alsa_output.test";
        cfg.automuteOthers = true;
        cfg.audioSensitivity = 0.75f;
        cfg.pageSize = 48;
        cfg.wallpaperEffects.insert("/tmp/wp", QVariantMap{{"brightness", 0.8}});
        cfg.disabledObjects.insert("/tmp/wp", QStringList{"Layer 1"});
        cfg.playlists = QVariantList{QVariantMap{{"name","Day"},{"items", QStringList{"/a","/b"}},{"intervalMinutes", 15},{"shuffle", true},{"mode","interval"},{"schedule", QVariantList{}},{"transition","random"}}};
        cfg.activePlaylist = "Day";
        cfg.playlistRunning = true;
        lwe::MonitorConfig mc;
        mc.audioDevice = "monitor-dev";
        cfg.monitors.insert("HDMI-A-1", mc);

        const QJsonObject o = lwe::Config::toJson(cfg);
        const lwe::AppConfig back = lwe::Config::fromJson(o);
        QCOMPARE(back.renderEngine, QString("external"));
        QCOMPARE(back.nativeEngineBinary, QString("/tmp/lwe-engine"));
        QVERIFY(!back.showTrayIcon);
        QVERIFY(!back.minimizeToTray);
        QVERIFY(!back.closeToTray);
        QVERIFY(back.startWithSystem);
        QVERIFY(!back.startInBackground);
        QVERIFY(!back.restoreOnStartup);
        QCOMPARE(back.fullscreenMode, 2);
        QVERIFY(back.pauseOnMaximized);
        QCOMPARE(back.fpsOnBattery, 24);
        QCOMPARE(back.idlePauseSeconds, 300);
        QVERIFY(back.pauseOnLock);
        QCOMPARE(back.audioDevice, QString("alsa_output.test"));
        QVERIFY(back.automuteOthers);
        QCOMPARE(back.audioSensitivity, 0.75f);
        QCOMPARE(back.pageSize, 48);
        QCOMPARE(back.wallpaperEffects.value("/tmp/wp").toMap().value("brightness").toDouble(), 0.8);
        QCOMPARE(back.disabledObjects.value("/tmp/wp").toStringList(), (QStringList{"Layer 1"}));
        QCOMPARE(back.playlists.size(), 1);
        QCOMPARE(back.activePlaylist, QString("Day"));
        QVERIFY(back.playlistRunning);
        QCOMPARE(back.monitors.value("HDMI-A-1").audioDevice, QString("monitor-dev"));
    }

    void pathsDefaultAssetsDir() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString assets = dir.filePath("steamapps/common/wallpaper_engine/assets");
        QVERIFY(QDir().mkpath(assets));
        const QString found = lwe::Paths::findAssetsDirIn(QStringList{dir.path()});
        QCOMPARE(found, assets);
    }

    void wallpaperTypeImageAndFilterApplication() {
        QCOMPARE(lwe::wallpaperTypeFromString("image"), lwe::WallpaperType::Image);
        QCOMPARE(lwe::wallpaperTypeFromString("gif"), lwe::WallpaperType::Image);
        QCOMPARE(lwe::wallpaperTypeName(lwe::WallpaperType::Image), QString("image"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir root(dir.filePath("content/431960"));
        QVERIFY(root.mkpath("."));
        const QString appDir = root.filePath("100");
        QVERIFY(QDir().mkpath(appDir));
        QFile pj(appDir + "/project.json");
        QVERIFY(pj.open(QIODevice::WriteOnly));
        pj.write(R"({"title":"App","type":"application","file":"app.exe"})");
        pj.close();
        QFile f(appDir + "/app.exe");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
        f.close();

        lwe::SteamLibraryScanner scanner({root.path()});
        const auto projects = scanner.scan();
        QCOMPARE(projects.size(), 0);
    }

    void wallpaperResolverResolvesProjectDirFileAndPkg() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString proj = dir.filePath("sceneproj");
        QVERIFY(QDir().mkpath(proj));
        QFile pj(proj + "/project.json");
        QVERIFY(pj.open(QIODevice::WriteOnly));
        pj.write(R"({"title":"S","type":"scene","file":"scene.json","general":{"properties":{"speed":{"type":"slider","value":2,"min":0,"max":10}}}})");
        pj.close();
        QFile scene(proj + "/scene.json");
        QVERIFY(scene.open(QIODevice::WriteOnly));
        scene.write("{}");
        scene.close();

        const lwe::ResolvedWallpaper dirRes = lwe::WallpaperResolver::resolve(proj);
        QVERIFY(dirRes.valid);
        QCOMPARE(dirRes.type, lwe::WallpaperType::Scene);
        QCOMPARE(dirRes.absoluteMainFile, QFileInfo(proj + "/scene.json").absoluteFilePath());
        QCOMPARE(dirRes.projectJson, QFileInfo(proj + "/project.json").absoluteFilePath());
        const QMap<QString, QString> defs = lwe::WallpaperResolver::propertyDefaultsFor(proj);
        QCOMPARE(defs.value("speed"), QString("2"));

        const QString mp4 = dir.filePath("video.mp4");
        QFile vf(mp4);
        QVERIFY(vf.open(QIODevice::WriteOnly));
        vf.write("mp4");
        vf.close();
        const lwe::ResolvedWallpaper vid = lwe::WallpaperResolver::resolve(mp4);
        QVERIFY(vid.valid);
        QCOMPARE(vid.type, lwe::WallpaperType::Video);
        QCOMPARE(vid.absoluteMainFile, QFileInfo(mp4).absoluteFilePath());

        const QString pkgPath = dir.filePath("scene.pkg");
        auto u32 = [](quint32 v) { QByteArray b(4, '\0'); qToLittleEndian(v, reinterpret_cast<uchar*>(b.data())); return b; };
        auto str = [&](const QByteArray& v) { return u32((quint32)v.size()) + v; };
        const QByteArray pkgProject = R"({"title":"Pkg","type":"scene","file":"scene.json","general":{"properties":{"enabled":{"type":"bool","value":true}}}})";
        const QByteArray pkgScene = "{}";
        QByteArray table;
        table += str("PKGV0001");
        table += u32(2);
        QByteArray data;
        struct Rec { QByteArray name; quint32 off; quint32 size; };
        QVector<Rec> recs;
        recs.push_back({"project.json", (quint32)data.size(), (quint32)pkgProject.size()}); data += pkgProject;
        recs.push_back({"scene.json", (quint32)data.size(), (quint32)pkgScene.size()}); data += pkgScene;
        for (const Rec& r : recs) { table += str(r.name); table += u32(r.off); table += u32(r.size); }
        QFile pkg(pkgPath);
        QVERIFY(pkg.open(QIODevice::WriteOnly));
        pkg.write(table + data);
        pkg.close();

        const QByteArray oldCache = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", dir.filePath("cache").toUtf8());
        const lwe::ResolvedWallpaper pkgRes = lwe::WallpaperResolver::resolve(pkgPath);
        QVERIFY2(pkgRes.valid, qPrintable(pkgRes.reason));
        QCOMPARE(pkgRes.type, lwe::WallpaperType::Scene);
        QVERIFY(pkgRes.projectJson.endsWith("project.json"));
        const QMap<QString, QString> pkgDefs = lwe::WallpaperResolver::propertyDefaultsFor(pkgPath);
        QCOMPARE(pkgDefs.value("enabled"), QString("true"));
        if (oldCache.isEmpty()) qunsetenv("XDG_CACHE_HOME"); else qputenv("XDG_CACHE_HOME", oldCache);

        const lwe::ResolvedWallpaper missing = lwe::WallpaperResolver::resolve(dir.filePath("nope"));
        QVERIFY(!missing.valid);
    }

    void pauseRulesFullscreenModes() {
        const QByteArray json = R"([
            {"class":"firefox","initialClass":"firefox","mapped":true,"hidden":false,"monitor":0,"workspace":{"type":"0"},"fullscreen":2,"fullscreenClient":2},
            {"class":"mpv","initialClass":"mpv","mapped":true,"hidden":false,"monitor":1,"workspace":{"type":"0"},"fullscreen":1,"fullscreenClient":1}
        ])";
        const auto clients = lwe::PauseRules::parseHyprClients(json);
        QCOMPARE(clients.size(), 2);
        QMap<int, QString> names; names.insert(0, "DP-1"); names.insert(1, "HDMI-A-1");

        // fullscreenMode 2: only real fullscreen
        auto paused2 = lwe::PauseRules::fullscreenPausedOutputs(clients, names, 2, false, {});
        QVERIFY(paused2.contains("DP-1"));
        QVERIFY(!paused2.contains("HDMI-A-1"));

        // fullscreenMode 1: maximized/fullscreen counts
        auto paused1 = lwe::PauseRules::fullscreenPausedOutputs(clients, names, 1, false, {});
        QVERIFY(paused1.contains("DP-1"));
        QVERIFY(paused1.contains("HDMI-A-1"));

        // class filter
        auto filtered = lwe::PauseRules::fullscreenPausedOutputs(clients, names, 2, false, {"mpv"});
        QVERIFY(!filtered.contains("DP-1"));
        QVERIFY(!filtered.contains("HDMI-A-1")); // mpv is not real fullscreen

        QCOMPARE(lwe::PauseRules::effectiveFps(60, false, 15), 60);
        QCOMPARE(lwe::PauseRules::effectiveFps(60, true, 15), 15);
        QCOMPARE(lwe::PauseRules::effectiveFps(60, true, 0), 60);
    }

    void pauseRulesAutomute() {
        QVERIFY(!lwe::PauseRules::shouldAutomuteOthers({}, 1234, true));
        QVector<QVariantMap> inputs;
        inputs.push_back(QVariantMap{{"properties", QVariantMap{{"application.process.id", "1234"}}}, {"corked", false}});
        QVERIFY(!lwe::PauseRules::shouldAutomuteOthers(inputs, 1234, true)); // only own
        inputs.push_back(QVariantMap{{"properties", QVariantMap{{"application.process.id", "9999"}}}, {"corked", false}});
        QVERIFY(lwe::PauseRules::shouldAutomuteOthers(inputs, 1234, true));
        QVERIFY(!lwe::PauseRules::shouldAutomuteOthers(inputs, 1234, false));
        inputs.last().insert("corked", true);
        QVERIFY(!lwe::PauseRules::shouldAutomuteOthers(inputs, 1234, true));
    }

    void playlistSchedulerIntervalAndSchedule() {
        lwe::PlaylistEntry p;
        p.name = "Mix";
        p.items = {"/a", "/b", "/c"};
        p.intervalMinutes = 10;
        p.mode = "interval";
        QCOMPARE(lwe::PlaylistScheduler::nextInInterval(p, "/a"), QString("/b"));
        QCOMPARE(lwe::PlaylistScheduler::nextInInterval(p, "/c"), QString("/a"));
        p.shuffle = true;
        const QString next = lwe::PlaylistScheduler::nextInInterval(p, "/b", 1);
        QVERIFY(next == "/a" || next == "/c");

        lwe::PlaylistEntry day;
        day.mode = "schedule";
        day.schedule = {{QTime(8,0), "/morning"}, {QTime(20,0), "/night"}};
        QCOMPARE(lwe::PlaylistScheduler::currentAt(day, QTime(7,59)), QString("/night"));
        QCOMPARE(lwe::PlaylistScheduler::currentAt(day, QTime(8,0)), QString("/morning"));
        QCOMPARE(lwe::PlaylistScheduler::currentAt(day, QTime(21,0)), QString("/night"));
        auto nextAfter = lwe::PlaylistScheduler::nextAfter(day, QTime(21,0));
        QCOMPARE(nextAfter.first, QTime(8,0));
        QCOMPARE(nextAfter.second, QString("/morning"));
    }

    void autostartManagerWritesDesktopFile() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        qputenv("LWE_AUTOSTART_DIR", dir.path().toUtf8());
        const QString exe = dir.filePath("Linux Wallpaper Engine/bin/linux-wallpaper-engine");
        QVERIFY(lwe::AutostartManager::setEnabled(true, true, exe));
        const QString desktop = lwe::AutostartManager::desktopFilePath();
        QVERIFY(QFile::exists(desktop));
        QFile f(desktop);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(f.readAll());
        QVERIFY(content.contains("Type=Application"));
        QVERIFY(content.contains("Exec=\"" + exe + "\" --autostart --hidden"));
        QVERIFY(lwe::AutostartManager::isEnabled());

        QVERIFY(lwe::AutostartManager::setEnabled(true, false, exe));
        QFile f2(desktop);
        QVERIFY(f2.open(QIODevice::ReadOnly));
        const QString content2 = QString::fromUtf8(f2.readAll());
        QVERIFY(content2.contains("--autostart"));
        QVERIFY(!content2.contains("--hidden"));

        QVERIFY(lwe::AutostartManager::setEnabled(false, false, exe));
        QVERIFY(!QFile::exists(desktop));
        qunsetenv("LWE_AUTOSTART_DIR");
    }

    void singleInstanceHandsOffMessage() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.path().toUtf8());

        lwe::SingleInstance primary;
        QVERIFY(primary.tryAcquire());
        QVERIFY(primary.isPrimary());

        QJsonObject received;
        primary.setMessageHandler([&](const QJsonObject& msg) {
            received = msg;
            return QJsonObject{{"ok", true}};
        });

        const bool sent = lwe::SingleInstance::sendToPrimary(QJsonObject{{"cmd", "show"}}, 1000);
        QVERIFY(sent);
        QTRY_VERIFY(received.value("cmd").toString() == "show");

        // stale socket cleanup: release and leave a fake socket file, then reacquire
        // (simulate by creating a new instance after primary is gone)
        if (!oldRuntime.isEmpty()) qputenv("XDG_RUNTIME_DIR", oldRuntime);
        else qunsetenv("XDG_RUNTIME_DIR");
    }

    void wallpaperModelPaginationSortAndActiveOutputs() {
        QVector<lwe::WallpaperProject> items;
        for (int i = 1; i <= 30; ++i) {
            lwe::WallpaperProject p;
            p.id = QString::number(i);
            p.path = QString("/tmp/wp-%1").arg(i, 2, 10, QChar('0'));
            p.title = QString("Title %1").arg(i, 2, 10, QChar('0'));
            p.author = "A";
            p.type = lwe::WallpaperType::Scene;
            p.valid = true;
            items.push_back(p);
        }
        lwe::WallpaperModel model;
        model.setProjects(items);
        model.setPageSize(12);
        QCOMPARE(model.page(), 1);
        QCOMPARE(model.pageCount(), 3);
        QCOMPARE(model.totalFiltered(), 30);
        QCOMPARE(model.rowCount(), 12);

        model.setPage(2);
        QCOMPARE(model.page(), 2);
        QCOMPARE(model.rowCount(), 12);
        QCOMPARE(model.data(model.index(0, 0), lwe::WallpaperModel::TitleRole).toString(), QString("Title 13"));

        model.setSearchText("Title 30");
        QCOMPARE(model.page(), 1);
        QCOMPARE(model.totalFiltered(), 1);
        QCOMPARE(model.rowCount(), 1);

        model.setSearchText("");
        model.setSortBy("title");
        model.setSortAscending(false);
        QCOMPARE(model.page(), 1);
        QCOMPARE(model.data(model.index(0, 0), lwe::WallpaperModel::TitleRole).toString(), QString("Title 30"));

        QMap<QString, QString> active;
        active.insert("HDMI-A-1", "/tmp/wp-01");
        model.setActiveWallpapers(active);
        model.setSearchText("Title 01");
        QCOMPARE(model.data(model.index(0, 0), lwe::WallpaperModel::ActiveOutputsRole).toString(), QString("HDMI-A-1"));
    }

    void daemonMakeLaunchOptionsUsesWallpaperDefaults() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        QLocalServer server;
        const QString socketPath = dir.filePath("runtime/linux-wallpaperengine/window.sock");
        QVERIFY(server.listen(socketPath));
        QByteArray received;
        connect(&server, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* client = server.nextPendingConnection();
            connect(client, &QLocalSocket::readyRead, this, [client, &received]() {
                received += client->readAll();
                client->write("{\"ok\":true}\n");
                client->flush();
                client->disconnectFromServer();
            });
        });

        const QString wpA = dir.filePath("wpA");
        QVERIFY(QDir().mkpath(wpA));
        QFile pjA(wpA + "/project.json");
        QVERIFY(pjA.open(QIODevice::WriteOnly));
        pjA.write(R"({"title":"A","type":"scene","file":"scene.json","general":{"properties":{"speed":{"type":"slider","value":1}}}})");
        pjA.close();
        QFile scA(wpA + "/scene.json"); QVERIFY(scA.open(QIODevice::WriteOnly)); scA.write("{}"); scA.close();

        const QString wpB = dir.filePath("wpB");
        QVERIFY(QDir().mkpath(wpB));
        QFile pjB(wpB + "/project.json");
        QVERIFY(pjB.open(QIODevice::WriteOnly));
        pjB.write(R"({"title":"B","type":"scene","file":"scene.json","general":{"properties":{"speed":{"type":"slider","value":9}}}})");
        pjB.close();
        QFile scB(wpB + "/scene.json"); QVERIFY(scB.open(QIODevice::WriteOnly)); scB.write("{}"); scB.close();

        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = "/bin/true";
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(daemon.loadProperties(wpA));
        QVERIFY(daemon.setProperty("speed", "1")); // current UI is on A
        QVERIFY(daemon.applyWallpaper(wpB, ""));
        QTRY_VERIFY(!received.isEmpty());
        const QJsonObject o = QJsonDocument::fromJson(received).object();
        QCOMPARE(o.value("properties").toObject().value("speed").toString(), QString("9"));

        server.close();
        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR");
        else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonSettingsRoundTripNewFields() {
        QTemporaryDir dir;
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(daemon.updateSettings({
            {"renderEngine", "external"},
            {"showTrayIcon", false},
            {"pauseOnMaximized", true},
            {"fullscreenMode", 2},
            {"fpsOnBattery", 24},
            {"idlePauseSeconds", 120},
            {"pauseOnLock", true},
            {"audioDevice", "pulse"},
            {"automuteOthers", true},
            {"audioSensitivity", 0.5},
            {"pageSize", 48},
            {"startInBackground", false}
        }));
        const QVariantMap s = daemon.settings();
        QCOMPARE(s.value("renderEngine").toString(), QString("external"));
        QCOMPARE(s.value("showTrayIcon").toBool(), false);
        QCOMPARE(s.value("pauseOnMaximized").toBool(), true);
        QCOMPARE(s.value("fullscreenMode").toInt(), 2);
        QCOMPARE(s.value("fpsOnBattery").toInt(), 24);
        QCOMPARE(s.value("idlePauseSeconds").toInt(), 120);
        QCOMPARE(s.value("pauseOnLock").toBool(), true);
        QCOMPARE(s.value("audioDevice").toString(), QString("pulse"));
        QCOMPARE(s.value("automuteOthers").toBool(), true);
        QCOMPARE(s.value("audioSensitivity").toFloat(), 0.5f);
        QCOMPARE(s.value("pageSize").toInt(), 48);
        QCOMPARE(s.value("startInBackground").toBool(), false);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonActiveWallpapersMap() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        QLocalServer server;
        QVERIFY(server.listen(dir.filePath("runtime/linux-wallpaperengine/window.sock")));
        connect(&server, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* client = server.nextPendingConnection();
            connect(client, &QLocalSocket::readyRead, this, [client]() {
                client->readAll();
                client->write("{\"ok\":true}\n");
                client->flush();
                client->disconnectFromServer();
            });
        });

        QFile wp(dir.filePath("wallpaper")); QVERIFY(wp.open(QIODevice::WriteOnly)); wp.write("{}"); wp.close();
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = "/bin/true";
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(daemon.applyWallpaper(wp.fileName(), ""));
        const QVariantMap active = daemon.activeWallpapers();
        QCOMPARE(active.value("window").toString(), wp.fileName());

        server.close();
        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR");
        else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonBatteryFpsUpdatesWithoutRestart() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QString psRoot = dir.filePath("power");
        QDir().mkpath(QDir(psRoot).filePath("BAT0"));
        auto writePs = [&](const QString& file, const QString& value) {
            QFile f(QDir(psRoot).filePath("BAT0/" + file));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(value.toUtf8());
        };
        writePs("type", "Battery\n");
        writePs("status", "Discharging\n");
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        const QByteArray oldPsRoot = qgetenv("LWE_POWER_SUPPLY_ROOT");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_POWER_SUPPLY_ROOT", psRoot.toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        const QString pidFile = dir.filePath("pid.txt");
        const QString fakeEngine = dir.filePath("fake-engine.sh");
        QFile script(fakeEngine);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write(QString("#!/bin/sh\necho $$ > %1\nsleep 30\n").arg(pidFile).toUtf8());
        script.close();
        QVERIFY(QFile::setPermissions(fakeEngine, QFile::ExeOwner | QFile::ReadOwner));

        QFile wp(dir.filePath("wallpaper")); QVERIFY(wp.open(QIODevice::WriteOnly)); wp.write("{}"); wp.close();
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = fakeEngine;
        cfg.fpsLimit = 60;
        cfg.fpsOnBattery = 15;
        cfg.pauseOnBattery = false;
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(daemon.applyWallpaper(wp.fileName(), ""));
        QTRY_VERIFY(QFile::exists(pidFile));
        QFile pf(pidFile); QVERIFY(pf.open(QIODevice::ReadOnly));
        const qint64 pidBefore = pf.readAll().trimmed().toLongLong();
        QVERIFY(pidBefore > 0);

        QLocalServer server;
        QVERIFY(server.listen(dir.filePath("runtime/linux-wallpaperengine/window.sock")));
        QByteArray received;
        connect(&server, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* client = server.nextPendingConnection();
            connect(client, &QLocalSocket::readyRead, this, [client, &received]() {
                received += client->readAll();
                client->write("{\"ok\":true}\n");
                client->flush();
                client->disconnectFromServer();
            });
        });

        daemon.refreshPowerState();
        QTRY_VERIFY(received.contains("\"cmd\":\"fps\""));
        const QJsonObject o = QJsonDocument::fromJson(received.trimmed().split('\n').last()).object();
        QCOMPARE(o.value("cmd").toString(), QString("fps"));
        QCOMPARE(o.value("fps").toInt(), 15);

        QFile pf2(pidFile); QVERIFY(pf2.open(QIODevice::ReadOnly));
        const qint64 pidAfter = pf2.readAll().trimmed().toLongLong();
        QCOMPARE(pidAfter, pidBefore);

        server.close();
        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR"); else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        if (oldPsRoot.isEmpty()) qunsetenv("LWE_POWER_SUPPLY_ROOT"); else qputenv("LWE_POWER_SUPPLY_ROOT", oldPsRoot);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonIdleAndLockPause() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        const QString fakeEngine = dir.filePath("fake-engine.sh");
        QFile script(fakeEngine);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nsleep 30\n");
        script.close();
        QVERIFY(QFile::setPermissions(fakeEngine, QFile::ExeOwner | QFile::ReadOwner));

        QFile wp(dir.filePath("wallpaper")); QVERIFY(wp.open(QIODevice::WriteOnly)); wp.write("{}"); wp.close();
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = fakeEngine;
        cfg.idlePauseSeconds = 60;
        cfg.pauseOnLock = true;
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(daemon.applyWallpaper(wp.fileName(), ""));
        QTRY_COMPARE(daemon.activeCount(), 1);

        daemon.setLogindHintsForTests([]() { return true; }, []() { return false; });
        daemon.refreshPowerState();
        QVERIFY(daemon.isOutputPaused(""));

        daemon.setLogindHintsForTests([]() { return false; }, []() { return true; });
        daemon.refreshPowerState();
        QVERIFY(daemon.isOutputPaused(""));

        daemon.setLogindHintsForTests([]() { return false; }, []() { return false; });
        daemon.refreshPowerState();
        QVERIFY(!daemon.isOutputPaused(""));

        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR"); else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void daemonAutomuteDoesNotChangeUserMuted() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("runtime/linux-wallpaperengine"));
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.filePath("runtime").toUtf8());
        qputenv("LWE_CONFIG_FILE", dir.filePath("cfg.json").toUtf8());

        QLocalServer server;
        QVERIFY(server.listen(dir.filePath("runtime/linux-wallpaperengine/window.sock")));
        QByteArray received;
        connect(&server, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* client = server.nextPendingConnection();
            connect(client, &QLocalSocket::readyRead, this, [client, &received]() {
                received += client->readAll();
                client->write("{\"ok\":true}\n");
                client->flush();
                client->disconnectFromServer();
            });
        });

        const QString fakeEngine = dir.filePath("fake-engine.sh");
        QFile script(fakeEngine);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nsleep 30\n");
        script.close();
        QVERIFY(QFile::setPermissions(fakeEngine, QFile::ExeOwner | QFile::ReadOwner));
        QFile wp(dir.filePath("wallpaper")); QVERIFY(wp.open(QIODevice::WriteOnly)); wp.write("{}"); wp.close();

        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.renderEngine = "external";
        cfg.engineBinary = fakeEngine;
        cfg.muted = false;
        cfg.volume = 80;
        cfg.automuteOthers = true;
        lwe::WallpaperDaemon daemon(cfg);
        QVERIFY(daemon.applyWallpaper(wp.fileName(), ""));
        QTRY_COMPARE(daemon.activeCount(), 1);
        daemon.setSinkInputsReaderForTests([]() {
            return QVector<QVariantMap>{
                QVariantMap{{"properties", QVariantMap{{"application.process.id", "99999"}}}, {"corked", false}}
            };
        });
        daemon.refreshPowerState();
        QTRY_VERIFY(received.contains("\"cmd\":\"volume\""));
        QVERIFY(!daemon.config().muted); // user setting unchanged
        QCOMPARE(daemon.config().volume, 80);

        server.close();
        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR"); else qputenv("XDG_RUNTIME_DIR", oldRuntime);
        qunsetenv("LWE_CONFIG_FILE");
    }

    void engineBackendBuildsNativeArgs() {
        lwe::AppConfig cfg;
        cfg.renderEngine = "native";
        cfg.nativeEngineBinary = "/usr/bin/lwe-engine";
        lwe::EngineBackend backend(cfg);
        lwe::LaunchOptions opt;
        opt.wallpaperPath = "/tmp/wp.mp4";
        opt.screenRoot = "HDMI-A-1";
        opt.layer = "background";
        opt.fps = 30;
        opt.volume = 70;
        opt.muted = false;
        opt.audioSensitivity = 1.5f;
        opt.transition = "fade";
        opt.transitionDurationMs = 900;
        opt.transitionMode = "freeze";
        opt.effectsJson = "{\"brightness\":1.0}";
        opt.properties.insert("speed", "2");
        opt.disableObjects = {"Layer A"};
        const QStringList args = backend.buildArgs(opt);
        QVERIFY(args.contains("/tmp/wp.mp4"));
        QVERIFY(args.contains("--screen-root"));
        QVERIFY(args.contains("HDMI-A-1"));
        QVERIFY(args.contains("--fps"));
        QVERIFY(args.contains("30"));
        QVERIFY(args.contains("--volume"));
        QVERIFY(args.contains("70"));
        QVERIFY(args.contains("--audio-sensitivity"));
        QVERIFY(args.contains("--effects"));
        QVERIFY(args.contains("--disable-object"));
        QVERIFY(args.contains("Layer A"));
        QVERIFY(args.contains("--set-property"));
        QVERIFY(args.contains("speed=2"));
        QVERIFY(!args.contains("--silent"));
    }

    void engineBackendExternalArgsUnchanged() {
        lwe::AppConfig cfg;
        cfg.renderEngine = "external";
        cfg.assetsDir = "/assets";
        lwe::EngineBackend backend(cfg);
        lwe::LaunchOptions opt;
        opt.wallpaperPath = "/tmp/wp.mp4";
        opt.screenRoot = "HDMI-A-1";
        opt.layer = "background";
        opt.fps = 30;
        opt.volume = 70;
        opt.muted = false;
        opt.transition = "fade";
        opt.transitionDurationMs = 900;
        opt.transitionMode = "freeze";
        opt.properties.insert("speed", "2");
        const QStringList args = backend.buildArgs(opt);
        QCOMPARE(args.mid(0, 4), (QStringList{"--assets-dir", "/assets", "/tmp/wp.mp4", "--screen-root"}));
        QVERIFY(args.contains("--set-property"));
        QVERIFY(!args.contains("--audio-sensitivity"));
        QVERIFY(!args.contains("--disable-object"));
        QVERIFY(!args.contains("--window"));
    }

    void controlClientSendCommandRequiresAckAndTimeout() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", dir.path().toUtf8());
        QDir().mkpath(lwe::Paths::controlSocketDir());
        QLocalServer server;
        QVERIFY(server.listen(lwe::ControlClient::socketPath("window")));
        connect(&server, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* c = server.nextPendingConnection();
            connect(c, &QLocalSocket::readyRead, this, [c]() { c->readAll(); c->write("{\"ok\":true}\n"); c->flush(); c->disconnectFromServer(); });
        });
        QJsonObject reply;
        QVERIFY(lwe::ControlClient::sendCommand("window", QJsonObject{{"cmd","pause"}}, &reply, 500));
        QCOMPARE(reply.value("ok").toBool(), true);
        server.close();
        QFile::remove(lwe::ControlClient::socketPath("window"));

        QLocalServer bad;
        QVERIFY(bad.listen(lwe::ControlClient::socketPath("window")));
        connect(&bad, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* c = bad.nextPendingConnection();
            connect(c, &QLocalSocket::readyRead, this, [c]() { c->readAll(); c->write("{\"ok\":false}\n"); c->flush(); c->disconnectFromServer(); });
        });
        QVERIFY(!lwe::ControlClient::sendCommand("window", QJsonObject{{"cmd","pause"}}, nullptr, 300));
        bad.close();
        QFile::remove(lwe::ControlClient::socketPath("window"));

        QLocalServer hang;
        QVERIFY(hang.listen(lwe::ControlClient::socketPath("window2")));
        connect(&hang, &QLocalServer::newConnection, this, [&]() {
            QLocalSocket* c = hang.nextPendingConnection();
            connect(c, &QLocalSocket::readyRead, this, [c]() { c->readAll(); /* no reply */ });
        });
        QVERIFY(!lwe::ControlClient::sendCommand("window2", QJsonObject{{"cmd","pause"}}, nullptr, 100));

        if (oldRuntime.isEmpty()) qunsetenv("XDG_RUNTIME_DIR"); else qputenv("XDG_RUNTIME_DIR", oldRuntime);
    }

    void windowLifecycleTrayRules() {
        QVERIFY(lwe::WindowLifecycle::shouldHideOnClose(true, true));
        QVERIFY(!lwe::WindowLifecycle::shouldHideOnClose(true, false));
        QVERIFY(!lwe::WindowLifecycle::shouldHideOnClose(false, true));
        QVERIFY(lwe::WindowLifecycle::shouldHideOnMinimize(true, true));
        QVERIFY(!lwe::WindowLifecycle::shouldHideOnMinimize(false, true));
        QVERIFY(!lwe::WindowLifecycle::shouldHideOnMinimize(true, false));
    }

    void pkgReaderExtractsSyntheticPkgSafely() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString pkgPath = dir.filePath("scene.pkg");

        auto u32 = [](quint32 v) { QByteArray b(4, '\0'); qToLittleEndian(v, reinterpret_cast<uchar*>(b.data())); return b; };
        auto str = [&](const QByteArray& v) { return u32(v.size()) + v; };
        const QByteArray scene = "{\"ok\":true}";
        const QByteArray tex = "TEXDATA";
        QByteArray table;
        table += str("PKGV0001");
        table += u32(2);
        QByteArray data;
        struct Rec { QByteArray name; quint32 off; quint32 size; };
        QVector<Rec> recs;
        recs.push_back({"scene.json", (quint32)data.size(), (quint32)scene.size()}); data += scene;
        recs.push_back({"materials/a.tex", (quint32)data.size(), (quint32)tex.size()}); data += tex;
        for (const Rec& r : recs) {
            table += str(r.name);
            table += u32(r.off);
            table += u32(r.size);
        }
        QFile pkg(pkgPath);
        QVERIFY(pkg.open(QIODevice::WriteOnly));
        pkg.write(table + data);
        pkg.close();

        lwe::PkgReader reader;
        QString err;
        QVERIFY2(reader.load(pkgPath, &err), qPrintable(err));
        QCOMPARE(reader.version(), QString("PKGV0001"));
        QCOMPARE(reader.entries().size(), 2);

        const QString outDir = dir.filePath("out");
        QVERIFY2(reader.extractTo(outDir, &err), qPrintable(err));
        QFile outScene(outDir + "/scene.json");
        QVERIFY(outScene.open(QIODevice::ReadOnly));
        QCOMPARE(outScene.readAll(), scene);
        QFile outTex(outDir + "/materials/a.tex");
        QVERIFY(outTex.open(QIODevice::ReadOnly));
        QCOMPARE(outTex.readAll(), tex);
    }

    void pkgReaderRejectsTraversal() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString pkgPath = dir.filePath("bad.pkg");
        auto u32 = [](quint32 v) { QByteArray b(4, '\0'); qToLittleEndian(v, reinterpret_cast<uchar*>(b.data())); return b; };
        auto str = [&](const QByteArray& v) { return u32(v.size()) + v; };
        QByteArray table;
        table += str("PKGV0001");
        table += u32(1);
        table += str("../evil.txt");
        table += u32(0);
        table += u32(4);
        QFile pkg(pkgPath);
        QVERIFY(pkg.open(QIODevice::WriteOnly));
        pkg.write(table + QByteArray("evil"));
        pkg.close();
        lwe::PkgReader reader;
        QString err;
        QVERIFY(!reader.load(pkgPath, &err));
    }

    void texReaderParsesUncompressedRgba8() {
        auto u32 = [](quint32 v){ QByteArray b(4,'\0'); qToLittleEndian(v, reinterpret_cast<uchar*>(b.data())); return b; };
        QByteArray tex;
        tex += QByteArray("TEXV0005"); tex += char(0);
        tex += QByteArray("TEXI0001"); tex += char(0);
        tex += u32(0); // unk
        tex += u32(0); // flags
        tex += u32(2); // tex width
        tex += u32(2); // tex height
        tex += u32(2); // img width
        tex += u32(2); // img height
        tex += u32(0); // format
        tex += QByteArray("TEXB0004"); tex += char(0);
        tex += u32(1); // imageCount
        tex += u32(0); // unk
        tex += u32(0); // unk
        tex += u32(1); // mipCount
        tex += u32(2); // mip w
        tex += u32(2); // mip h
        tex += u32(0); // not compressed
        QByteArray pixels;
        // 2x2 RGBA: red, green, blue, white
        pixels += QByteArray::fromHex("ff0000ff");
        pixels += QByteArray::fromHex("00ff00ff");
        pixels += QByteArray::fromHex("0000ffff");
        pixels += QByteArray::fromHex("ffffffff");
        tex += u32(pixels.size()); // decompressed
        tex += u32(pixels.size()); // compressed/stored
        tex += pixels;

        lwe::TexReader reader;
        QString err;
        QVERIFY2(reader.loadFromData(tex, &err), qPrintable(err));
        QCOMPARE(reader.image().width(), 2);
        QCOMPARE(reader.image().height(), 2);
        QCOMPARE(reader.image().pixelColor(0,0), QColor(255,0,0,255));
        QCOMPARE(reader.image().pixelColor(1,0), QColor(0,255,0,255));
    }
};

QTEST_MAIN(CoreTests)
#include "CoreTests.moc"
