#include "engine/audio/AudioSpectrum.h"
#include "engine/audio/MprisMonitor.h"
#include <QtTest>

class AudioMprisTests : public QObject {
    Q_OBJECT
private slots:
    void parsesMprisMetadata() {
        QVariantMap meta;
        meta["xesam:title"] = "Song";
        meta["xesam:artist"] = QStringList{"Artist A", "Artist B"};
        meta["xesam:album"] = "Album";
        const auto out = lwe::MprisMonitor::parseMetadataMap(meta, "Playing");
        QCOMPARE(out.title, QString("Song"));
        QCOMPARE(out.artist, QString("Artist A, Artist B"));
        QCOMPARE(out.album, QString("Album"));
        QCOMPARE(out.playbackStatus, QString("Playing"));
    }

    void normalizesSensitivityAndBands() {
        QCOMPARE(lwe::AudioSpectrum::normalizeSensitivity(-1.0f), 0.0f);
        QCOMPARE(lwe::AudioSpectrum::normalizeSensitivity(2.0f), 2.0f);
        QCOMPARE(lwe::AudioSpectrum::normalizeSensitivity(100.0f), 10.0f);

        const QVector<float> in{0.1f, 0.5f, 2.0f};
        const QVector<float> out = lwe::AudioSpectrum::normalizeBands(in, 2.0f);
        QCOMPARE(out.size(), 3);
        QVERIFY(qAbs(out[0] - 0.2f) < 0.001f);
        QVERIFY(qAbs(out[1] - 1.0f) < 0.001f);
        QVERIFY(qAbs(out[2] - 1.0f) < 0.001f); // clamped
    }

    void audioStartStopNoCrashWhenUnavailable() {
        lwe::AudioSpectrum audio;
        audio.start();
        QTest::qWait(50);
        audio.stop();
        QVERIFY(true);
    }
};

QTEST_GUILESS_MAIN(AudioMprisTests)
#include "AudioMprisTests.moc"
