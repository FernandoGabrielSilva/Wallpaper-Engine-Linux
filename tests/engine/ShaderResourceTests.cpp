#include <QFile>
#include <QtTest>

class ShaderResourceTests : public QObject {
    Q_OBJECT
private slots:
    void transitionShaderResourceExists() {
        QVERIFY(QFile::exists(":/shaders/transitions.frag.qsb"));
    }
    void effectsShaderResourceExists() {
        QVERIFY(QFile::exists(":/shaders/effects.frag.qsb"));
    }
};

QTEST_GUILESS_MAIN(ShaderResourceTests)
#include "ShaderResourceTests.moc"
