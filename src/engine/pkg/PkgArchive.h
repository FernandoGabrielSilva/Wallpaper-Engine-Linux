#pragma once
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QHash>

namespace lwe {

class PkgArchive {
public:
    bool open(const QString& path, QString* error = nullptr);
    QStringList entries() const;
    bool contains(const QString& name) const;
    QByteArray read(const QString& name, QString* error = nullptr) const;
    bool materialize(const QString& cacheRoot, QString* outDir, QString* error = nullptr) const;
    QString pkgPath() const { return m_pkgPath; }
    QString version() const { return m_version; }

private:
    struct Entry { quint32 offset = 0; quint32 size = 0; };
    QString normalizeName(const QString& name) const;
    QString m_pkgPath;
    QString m_version;
    QByteArray m_dataBlock;
    QHash<QString, Entry> m_entries; // normalized lower-case key -> entry
    QStringList m_names; // original names
};

} // namespace lwe
