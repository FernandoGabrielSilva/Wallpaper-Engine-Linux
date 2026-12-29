#include "engine/pkg/PkgArchive.h"
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

class PkgArchiveTests : public QObject {
    Q_OBJECT
private:
    static QByteArray u32(quint32 v) { QByteArray b(4, '\0'); qToLittleEndian(v, reinterpret_cast<uchar*>(b.data())); return b; }
    static QByteArray str(const QByteArray& v) { return u32(v.size()) + v; }

    static QByteArray makePkg(const QList<QPair<QByteArray,QByteArray>>& entries, bool lenPrefix=true) {
        QByteArray table;
        const QByteArray magic = "PKGV0001";
        if (lenPrefix) table += str(magic);
        else table += magic;
        table += u32(entries.size());
        QByteArray data;
        struct Rec { QByteArray name; quint32 off; quint32 size; };
        QList<Rec> recs;
        for (const auto& e : entries) {
            recs.push_back({e.first, quint32(data.size()), quint32(e.second.size())});
            data += e.second;
        }
        for (const auto& r : recs) {
            table += str(r.name);
            table += u32(r.off);
            table += u32(r.size);
        }
        return table + data;
    }

private slots:
    void readsSyntheticPkgWithLengthPrefix() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString path = dir.filePath("a.pkg");
        QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(makePkg({{"scene.json", "{\"ok\":true}"}, {"materials/a.tex", "TEX"}}, true));
        f.close();
        lwe::PkgArchive pkg;
        QString err;
        QVERIFY2(pkg.open(path, &err), qPrintable(err));
        QVERIFY(pkg.contains("scene.json"));
        QCOMPARE(pkg.read("SCENE.JSON").trimmed(), QByteArray("{\"ok\":true}"));
        QCOMPARE(pkg.read("materials/a.tex"), QByteArray("TEX"));
    }

    void readsSyntheticPkgWithoutLengthPrefix() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString path = dir.filePath("b.pkg");
        QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(makePkg({{"scene.json", "{}"}}, false));
        f.close();
        lwe::PkgArchive pkg;
        QString err;
        QVERIFY2(pkg.open(path, &err), qPrintable(err));
        QVERIFY(pkg.contains("scene.json"));
    }

    void rejectsTraversal() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString path = dir.filePath("bad.pkg");
        QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(makePkg({{"../evil.txt", "x"}}, true));
        f.close();
        lwe::PkgArchive pkg;
        QString err;
        QVERIFY(!pkg.open(path, &err));
        QVERIFY(err.contains("unsafe", Qt::CaseInsensitive));
    }

    void materializesToCacheOnly() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString path = dir.filePath("m.pkg");
        QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(makePkg({{"scene.json", "{}"}, {"sub/file.txt", "hi"}}, true));
        f.close();
        lwe::PkgArchive pkg;
        QString err;
        QVERIFY2(pkg.open(path, &err), qPrintable(err));
        QString outDir;
        QVERIFY2(pkg.materialize(dir.filePath("cache"), &outDir, &err), qPrintable(err));
        QVERIFY(QFileInfo(outDir).isDir());
        QCOMPARE(QFile(outDir + "/scene.json").size(), qint64(2));
        QCOMPARE(QFile(outDir + "/sub/file.txt").size(), qint64(2));
    }

    void materializeRefusesSymlinkEscape() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString path = dir.filePath("m.pkg");
        QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(makePkg({{"scene.json", "{}"}}, true));
        f.close();
        lwe::PkgArchive pkg;
        QString err;
        QVERIFY2(pkg.open(path, &err), qPrintable(err));

        const QString cacheRoot = dir.filePath("cache");
        // precompute out dir? Easier: materialize once, then replace scene.json with symlink and materialize again.
        QString outDir;
        QVERIFY2(pkg.materialize(cacheRoot, &outDir, &err), qPrintable(err));
        QFile::remove(outDir + "/scene.json");
        QVERIFY(QFile::link(dir.filePath("outside.txt"), outDir + "/scene.json"));
        QString outDir2;
        err.clear();
        QVERIFY(!pkg.materialize(cacheRoot, &outDir2, &err));
        QVERIFY(err.contains("symlink", Qt::CaseInsensitive));
    }
};

QTEST_GUILESS_MAIN(PkgArchiveTests)
#include "PkgArchiveTests.moc"
