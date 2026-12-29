#include "engine/scene/SceneLoader.h"
#include <QtTest>

class SceneLoaderTests : public QObject {
    Q_OBJECT
private slots:
    void mapsOriginYUpToQtCoordinates() {
        const auto p = lwe::SceneLoader::mapOriginToItem(960.0, 540.0, 600.0, 338.0, 3.2, 3.2, 1920.0, 1080.0);
        QCOMPARE(p.x, 0.0);
        // width=1920 height=1081.6; x = 960-960=0; y=(1080-540)-(540.8)=540-540.8=-0.8
        QCOMPARE(qRound(p.y * 10.0), qRound(-0.8 * 10.0));
    }

    void samplesScalarKeyframesLinearly() {
        QJsonArray frames;
        frames.push_back(QJsonObject{{"time", 0.0}, {"value", 0.0}});
        frames.push_back(QJsonObject{{"time", 1.0}, {"value", 10.0}});
        QCOMPARE(lwe::SceneLoader::sampleScalarKeyframes(frames, 0.0, -1), 0.0);
        QCOMPARE(lwe::SceneLoader::sampleScalarKeyframes(frames, 0.5, -1), 5.0);
        QCOMPARE(lwe::SceneLoader::sampleScalarKeyframes(frames, 2.0, -1), 10.0);
    }

    void resolvesUserVisibilityBinding() {
        const QByteArray scene = R"({
          "objects":[
            {"id":1,"name":"A","image":"a.png","origin":"0 0 0","size":"10 10","scale":"1 1 1","visible":{"user":"showA","value":true}},
            {"id":2,"name":"B","image":"b.png","origin":"0 0 0","size":"10 10","scale":"1 1 1","visible":{"user":"showB","value":true}}
          ]
        })";
        QVariantMap props;
        props["showA"] = false;
        props["showB"] = true;
        const auto doc = lwe::SceneLoader::load(scene, props);
        QCOMPARE(doc.layers.size(), 2);
        QCOMPARE(doc.layers[0].visible, false);
        QCOMPARE(doc.layers[1].visible, true);
    }
};

QTEST_GUILESS_MAIN(SceneLoaderTests)
#include "SceneLoaderTests.moc"
