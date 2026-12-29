#pragma once
#include <QByteArray>
#include <QImage>
#include <QString>

namespace lwe {

class TexReader {
public:
    bool load(const QString& path, QString* error = nullptr);
    bool loadFromData(const QByteArray& data, QString* error = nullptr);
    QImage image() const { return m_image; }
    QString formatName() const { return m_formatName; }

private:
    QImage m_image;
    QString m_formatName;
};

} // namespace lwe
