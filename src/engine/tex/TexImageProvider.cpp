#include "TexImageProvider.h"
#include "TexDecoder.h"
#include <QFileInfo>
#include <QUrl>

namespace lwe {

TexImageProvider::TexImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage TexImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const QString path = QUrl::fromPercentEncoding(id.toUtf8());
    const TexDecodeResult res = TexDecoder::decodeFile(path);
    QImage img = res.ok ? res.image : QImage();
    if (size) *size = img.size();
    if (!img.isNull() && requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0)
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}

} // namespace lwe
