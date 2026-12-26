#include "backend/ControlClient.h"
#include "core/Config.h"
#include "core/WallpaperProperties.h"
#include "steam/SteamLibraryScanner.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

class CoreTests : public QObject {
    Q_OBJECT

private slots:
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

    void propertiesLoadFromProjectJson() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile f(dir.filePath("project.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"general":{"properties":{"a":{"type":"slider","text":"A","min":0,"max":1,"value":0.25},"b":{"type":"bool","text":"B","value":true},"l":{"type":"text","text":"Header","value":false}}}})");
        f.close();
        lwe::WallpaperProperties p;
        QVERIFY(p.loadProject(dir.filePath("project.json")));
        QCOMPARE(p.count(), 3);
        QCOMPARE(p.all()[0].value, QString("0.25"));
        QCOMPARE(p.all()[1].value, QString("true"));
        QCOMPARE(p.all()[2].value, QString());
    }

    void configRoundTrip() {
        QTemporaryDir dir;
        lwe::AppConfig cfg = lwe::AppConfig::defaults();
        cfg.fpsLimit = 45;
        cfg.monitors.insert("HDMI-A-1", lwe::MonitorConfig{"path", "fit", 30, 80, false});
        cfg.wallpaperProperties.insert("/tmp/wp", QVariantMap{{"a", "0.5"}});
        QVERIFY(lwe::Config::save(cfg, dir.filePath("cfg.json")));
        const auto loaded = lwe::Config::load(dir.filePath("cfg.json"));
        QCOMPARE(loaded.fpsLimit, 45);
        QCOMPARE(loaded.monitors.value("HDMI-A-1").fps, 30);
        QCOMPARE(loaded.wallpaperProperties.value("/tmp/wp").value("a").toString(), QString("0.5"));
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
};

QTEST_MAIN(CoreTests)
#include "CoreTests.moc"
