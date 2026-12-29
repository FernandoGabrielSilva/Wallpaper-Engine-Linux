#include "engine/scene/SceneScript.h"
#include <QtTest>

class SceneScriptTests : public QObject {
    Q_OBJECT
private slots:
    void updatesValueFromScript() {
        lwe::SceneScript script;
        QString err;
        const QString src = R"(
            module.exports.createScriptProperties = function() { return { value: 0 }; };
            module.exports.update = function(time, props) { return { value: props.base + time }; };
        )";
        QVERIFY2(script.load(src, &err), qPrintable(err));
        script.applyUserProperties({{"base", 10}});
        const QVariantMap out = script.update(5.0);
        QCOMPARE(out.value("value").toDouble(), 15.0);
    }

    void badScriptDisablesAfterThreeErrors() {
        lwe::SceneScript script;
        QString err;
        const QString src = R"(
            module.exports.update = function() { throw new Error("boom"); };
        )";
        QVERIFY2(script.load(src, &err), qPrintable(err));
        script.update(0.1);
        QVERIFY(!script.isDisabled());
        script.update(0.2);
        QVERIFY(!script.isDisabled());
        script.update(0.3);
        QVERIFY(script.isDisabled());
        QVERIFY(!script.lastError().isEmpty());
    }
};

QTEST_GUILESS_MAIN(SceneScriptTests)
#include "SceneScriptTests.moc"
