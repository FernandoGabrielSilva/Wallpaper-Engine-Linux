#pragma once
#include <QQuickImageProvider>

namespace lwe {

class TexImageProvider : public QQuickImageProvider {
public:
    TexImageProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

} // namespace lwe
