#include "engine/EngineRenderLogic.h"
#include <QtTest>

class EngineRenderLogicTests : public QObject {
    Q_OBJECT
private slots:
    void parsesEffectsPayload() {
        const auto fx = lwe::EngineRenderLogic::parseEffectsJson(R"({"brightness":1.2,"contrast":0.9,"saturation":1.1,"vignette":0.3})");
        QCOMPARE(fx.brightness, 1.2f);
        QCOMPARE(fx.contrast, 0.9f);
        QCOMPARE(fx.saturation, 1.1f);
        QCOMPARE(fx.vignette, 0.3f);
    }

    void filtersDisabledObjects() {
        QVERIFY(lwe::EngineRenderLogic::isObjectDisabled("Layer A", {"layer a", "B"}));
        QVERIFY(!lwe::EngineRenderLogic::isObjectDisabled("Layer C", {"layer a", "B"}));
    }

    void appliesSwitchCommandToState() {
        QVariantMap state;
        state["source"] = "/a.mp4";
        state["muted"] = false;
        const auto out = lwe::EngineRenderLogic::applySwitchCommand(state, QJsonObject{{"path","/b.mp4"},{"muted",true},{"volume",0.5}});
        QCOMPARE(out.value("source").toString(), QString("/b.mp4"));
        QCOMPARE(out.value("muted").toBool(), true);
        QCOMPARE(out.value("volume").toDouble(), 0.5);
    }
};

QTEST_GUILESS_MAIN(EngineRenderLogicTests)
#include "EngineRenderLogicTests.moc"
