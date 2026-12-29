#pragma once
#include <QByteArray>
#include <QString>
#include <QVector>

namespace lwe {

struct PkgEntry {
    QString name;
    quint32 offset = 0; // relative to data block
    quint32 size = 0;
};

class PkgReader {
public:
    bool load(const QString& pkgPath, QString* error = nullptr);
    bool extractTo(const QString& destinationDir, QString* error = nullptr) const;

    QString version() const { return m_version; }
    QVector<PkgEntry> entries() const { return m_entries; }
    QString pkgPath() const { return m_pkgPath; }

    static bool isPkgPath(const QString& path);

private:
    QString m_pkgPath;
    QString m_version;
    QByteArray m_dataBlock;
    QVector<PkgEntry> m_entries;
};

} // namespace lwe
