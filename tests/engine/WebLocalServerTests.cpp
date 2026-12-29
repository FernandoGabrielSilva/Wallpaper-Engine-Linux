#include "engine/web/WebLocalServer.h"
#include <QDir>
#include <QFile>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>
#include <QCoreApplication>
#include <QElapsedTimer>

class WebLocalServerTests : public QObject {
    Q_OBJECT
private:
    static QByteArray httpGet(const QUrl& base, const QString& path, const QByteArray& extraHeaders = {}) {
        QTcpSocket sock;
        sock.connectToHost(base.host(), quint16(base.port()));
        if (!sock.waitForConnected(1000)) return {};
        QCoreApplication::processEvents();
        QByteArray req = "GET " + path.toUtf8() + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n" + extraHeaders + "\r\n";
        sock.write(req);
        sock.waitForBytesWritten(1000);
        QByteArray out;
        QElapsedTimer t; t.start();
        while (t.elapsed() < 2000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            if (sock.waitForReadyRead(20)) out += sock.readAll();
            if (sock.state() == QAbstractSocket::UnconnectedState) { out += sock.readAll(); break; }
        }
        out += sock.readAll();
        return out;
    }

private slots:
    void servesFileUnderRoot() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile f(dir.filePath("index.html")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("<h1>ok</h1>"); f.close();
        lwe::WebLocalServer srv;
        QVERIFY(srv.start(dir.path()));
        const QByteArray resp = httpGet(srv.baseUrl(), "/index.html");
        QVERIFY(resp.contains("200 OK"));
        QVERIFY(resp.contains("<h1>ok</h1>"));
    }

    void rejectsTraversal() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("root"));
        QFile f(dir.filePath("secret.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("secret"); f.close();
        lwe::WebLocalServer srv;
        QVERIFY(srv.start(dir.filePath("root")));
        const QByteArray resp = httpGet(srv.baseUrl(), "/../secret.txt");
        QVERIFY(!resp.contains("secret"));
        QVERIFY(resp.contains("403") || resp.contains("404"));
    }

    void rejectsSymlinkEscape() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QDir().mkpath(dir.filePath("root"));
        QFile secret(dir.filePath("secret.txt")); QVERIFY(secret.open(QIODevice::WriteOnly)); secret.write("topsecret"); secret.close();
        QVERIFY(QFile::link(dir.filePath("secret.txt"), dir.filePath("root/leak.txt")));
        lwe::WebLocalServer srv;
        QVERIFY(srv.start(dir.filePath("root")));
        const QByteArray resp = httpGet(srv.baseUrl(), "/leak.txt");
        QVERIFY(!resp.contains("topsecret"));
        QVERIFY(resp.contains("403") || resp.contains("404"));
    }

    void returns206And416ForRanges() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile f(dir.filePath("a.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("0123456789"); f.close();
        lwe::WebLocalServer srv;
        QVERIFY(srv.start(dir.path()));
        const QByteArray ok = httpGet(srv.baseUrl(), "/a.txt", "Range: bytes=2-5\r\n");
        QVERIFY(ok.contains("206"));
        QVERIFY(ok.contains("2345"));
        const QByteArray bad = httpGet(srv.baseUrl(), "/a.txt", "Range: bytes=999-1000\r\n");
        QVERIFY(bad.contains("416"));
    }
};

QTEST_GUILESS_MAIN(WebLocalServerTests)
#include "WebLocalServerTests.moc"
