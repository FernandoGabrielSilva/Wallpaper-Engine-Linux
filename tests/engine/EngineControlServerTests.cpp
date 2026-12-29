#include "engine/EngineControlServer.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QtTest>
#include <QCoreApplication>

class EngineControlServerTests : public QObject {
    Q_OBJECT
private slots:
    void pingReturnsOk() {
        const QJsonObject r = lwe::EngineControlServer::handleCommand(QJsonObject{{"cmd", "ping"}});
        QVERIFY(r.value("ok").toBool());
        QVERIFY(r.value("pong").toBool());
    }

    void pausePlayReturnOk() {
        QVERIFY(lwe::EngineControlServer::handleCommand(QJsonObject{{"cmd", "pause"}}).value("ok").toBool());
        QVERIFY(lwe::EngineControlServer::handleCommand(QJsonObject{{"cmd", "play"}}).value("ok").toBool());
    }

    void malformedJsonReturnsError() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString path = dir.filePath("sock");
        lwe::EngineControlServer server;
        QVERIFY(server.listen(path));

        QLocalSocket sock;
        sock.connectToServer(path);
        QVERIFY(sock.waitForConnected(1000));
        QCoreApplication::processEvents();
        sock.write("{bad json\n");
        QVERIFY(sock.waitForBytesWritten(1000));
        for (int i=0;i<20 && sock.bytesAvailable()==0;i++) { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); sock.waitForReadyRead(20); }
        QVERIFY(sock.bytesAvailable() > 0);
        const QByteArray line = sock.readLine().trimmed();
        const QJsonObject r = QJsonDocument::fromJson(line).object();
        QCOMPARE(r.value("ok").toBool(), false);
        QVERIFY(!r.value("error").toString().isEmpty());
    }

    void handlesPartialLines() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString path = dir.filePath("sock2");
        lwe::EngineControlServer server;
        QVERIFY(server.listen(path));

        QLocalSocket sock;
        sock.connectToServer(path);
        QVERIFY(sock.waitForConnected(1000));
        QCoreApplication::processEvents();
        sock.write("{\"cmd\":\"pin"); // partial
        QVERIFY(sock.waitForBytesWritten(1000));
        QCoreApplication::processEvents();
        QTest::qWait(20);
        sock.write("g\"}\n");
        QVERIFY(sock.waitForBytesWritten(1000));
        for (int i=0;i<20 && sock.bytesAvailable()==0;i++) { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); sock.waitForReadyRead(20); }
        QVERIFY(sock.bytesAvailable() > 0);
        const QByteArray line = sock.readLine().trimmed();
        const QJsonObject r = QJsonDocument::fromJson(line).object();
        QCOMPARE(r.value("ok").toBool(), true);
        QCOMPARE(r.value("pong").toBool(), true);
    }
};

QTEST_GUILESS_MAIN(EngineControlServerTests)
#include "EngineControlServerTests.moc"
