#pragma once
#include <QByteArray>
#include <QImage>
#include <QString>
#include <QVector>

namespace lwe {

struct TexSpriteFrame {
    double x = 0;
    double y = 0;
    double w = 0;
    double h = 0;
    double duration = 0;
};

struct TexDecodeResult {
    bool ok = false;
    bool isVideo = false;
    QImage image;
    QByteArray videoBytes;
    QVector<TexSpriteFrame> frames;
    QString error;
    int width = 0;
    int height = 0;
    double totalDuration = 0;
};

class TexDecoder {
public:
    static TexDecodeResult decode(const QByteArray& bytes, int imageIndex = 0);
    static TexDecodeResult decodeFile(const QString& path, int imageIndex = 0);
};

} // namespace lwe
