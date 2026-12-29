#include "engine/tex/TexDecoder.h"
#include <QByteArray>
#include <QColor>
#include <QtEndian>
#include <QtTest>
#ifdef __has_include
#  if __has_include(<lz4.h>)
#    include <lz4.h>
#    define LWE_HAS_LZ4 1
#  endif
#endif

static QByteArray u32(quint32 v){ QByteArray b(4,'\0'); qToLittleEndian(v,reinterpret_cast<uchar*>(b.data())); return b; }
static QByteArray makeTex(quint32 w, quint32 h, quint32 decompSize, quint32 compSize, const QByteArray& payload, quint32 isCompressed=0, const QByteArray& texb="TEXB0004") {
    QByteArray t;
    t += QByteArray("TEXV0005"); t += char(0);
    t += QByteArray("TEXI0001"); t += char(0);
    t += u32(0); t += u32(0); // unk, flags
    t += u32(w); t += u32(h); t += u32(w); t += u32(h); t += u32(0); // format
    t += texb; t += char(0);
    t += u32(1); // imageCount
    t += u32(0); t += u32(0); // unk
    t += u32(1); // mipCount
    t += u32(w); t += u32(h);
    t += u32(isCompressed);
    t += u32(decompSize);
    t += u32(compSize);
    t += payload;
    return t;
}

class TexDecoderTests : public QObject {
    Q_OBJECT
private slots:
    void rgba8Uncompressed() {
        QByteArray pixels;
        pixels += QByteArray::fromHex("ff0000ff");
        pixels += QByteArray::fromHex("00ff00ff");
        pixels += QByteArray::fromHex("0000ffff");
        pixels += QByteArray::fromHex("ffffffff");
        const auto res = lwe::TexDecoder::decode(makeTex(2,2,pixels.size(),pixels.size(),pixels,0));
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.image.width(), 2);
        QCOMPARE(res.image.height(), 2);
        QCOMPARE(res.image.pixelColor(0,0), QColor(255,0,0,255));
        QCOMPARE(res.image.pixelColor(1,1), QColor(255,255,255,255));
    }

    void rg8AndR8() {
        QByteArray rg; rg += QByteArray::fromHex("80ff"); // R,G
        auto resRg = lwe::TexDecoder::decode(makeTex(1,1,rg.size(),rg.size(),rg,0));
        QVERIFY2(resRg.ok, qPrintable(resRg.error));
        QCOMPARE(resRg.image.pixelColor(0,0), QColor(0x80,0xff,0,255));

        QByteArray r; r += char(0x7f);
        auto resR = lwe::TexDecoder::decode(makeTex(1,1,r.size(),r.size(),r,0));
        QVERIFY2(resR.ok, qPrintable(resR.error));
        QCOMPARE(resR.image.pixelColor(0,0), QColor(0x7f,0x7f,0x7f,255));
    }

    void lz4CompressedRgba8() {
#ifdef LWE_HAS_LZ4
        QByteArray pixels;
        for (int i=0;i<16;i++) pixels += QByteArray::fromHex("11223344");
        QByteArray comp;
        comp.resize(LZ4_compressBound(pixels.size()));
        const int n = LZ4_compress_default(pixels.constData(), comp.data(), pixels.size(), comp.size());
        QVERIFY(n > 0);
        comp.resize(n);
        const auto res = lwe::TexDecoder::decode(makeTex(4,4,pixels.size(),comp.size(),comp,1));
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.image.pixelColor(0,0), QColor(0x11,0x22,0x33,0x44));
#else
        QSKIP("LZ4 not available");
#endif
    }

    void detectsEmbeddedMp4() {
        QByteArray fake;
        fake += QByteArray("xxxx");
        fake += QByteArray("ftypisom");
        fake += QByteArray(32, '\0');
        const auto res = lwe::TexDecoder::decode(fake);
        QVERIFY(res.ok);
        QVERIFY(res.isVideo);
        QVERIFY(!res.videoBytes.isEmpty());
    }

    void rejectsMalformedBounds() {
        QByteArray bad = makeTex(2,2,16,16,QByteArray("short"),0);
        const auto res = lwe::TexDecoder::decode(bad);
        QVERIFY(!res.ok);
        QVERIFY(!res.error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TexDecoderTests)
#include "TexDecoderTests.moc"
