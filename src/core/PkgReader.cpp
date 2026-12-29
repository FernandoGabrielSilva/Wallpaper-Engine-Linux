#include "core/PkgReader.h"
#include "core/Logger.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QtEndian>

namespace lwe {

static bool readU32(const QByteArray& b, qsizetype& pos, quint32& out) {
    if (pos < 0 || pos + 4 > b.size()) return false;
    out = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(b.constData() + pos));
    pos += 4;
    return true;
}

static bool readBytes(const QByteArray& b, qsizetype& pos, qsizetype n, QByteArray& out) {
    if (n < 0 || pos < 0 || pos + n > b.size()) return false;
    out = b.mid(pos, n);
    pos += n;
    return true;
}

bool PkgReader::isPkgPath(const QString& path) {
    return path.trimmed().toLower().endsWith(QStringLiteral(".pkg"));
}

static bool isSafeRelativeName(const QString& name) {
    if (name.isEmpty()) return false;
    if (name.contains('\\')) return false;
    if (name.startsWith('/')) return false;
    if (name.contains(':')) return false;
    const QStringList parts = name.split('/', Qt::KeepEmptyParts);
    for (const QString& p : parts) {
        if (p.isEmpty() || p == "." || p == "..") return false;
    }
    return true;
}

bool PkgReader::load(const QString& pkgPath, QString* error) {
    m_entries.clear();
    m_dataBlock.clear();
    m_version.clear();
    m_pkgPath = QFileInfo(pkgPath).absoluteFilePath();

    QFile f(m_pkgPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("cannot open pkg: ") + f.errorString();
        return false;
    }
    const QByteArray all = f.readAll();
    if (all.size() < 16) {
        if (error) *error = QStringLiteral("pkg too small");
        return false;
    }

    qsizetype pos = 0;
    quint32 magicLen = 0;
    if (!readU32(all, pos, magicLen) || magicLen < 4 || magicLen > 64) {
        if (error) *error = QStringLiteral("invalid pkg magic length");
        return false;
    }
    QByteArray magic;
    if (!readBytes(all, pos, magicLen, magic)) {
        if (error) *error = QStringLiteral("truncated pkg magic");
        return false;
    }
    m_version = QString::fromLatin1(magic);
    if (!m_version.startsWith(QStringLiteral("PKGV"))) {
        if (error) *error = QStringLiteral("unsupported pkg magic: ") + m_version;
        return false;
    }

    quint32 count = 0;
    if (!readU32(all, pos, count) || count > 100000) {
        if (error) *error = QStringLiteral("invalid pkg entry count");
        return false;
    }

    QVector<PkgEntry> entries;
    entries.reserve(static_cast<int>(count));
    for (quint32 i = 0; i < count; ++i) {
        quint32 nameLen = 0;
        if (!readU32(all, pos, nameLen) || nameLen == 0 || nameLen > 4096) {
            if (error) *error = QStringLiteral("invalid pkg entry name length");
            return false;
        }
        QByteArray nameBytes;
        if (!readBytes(all, pos, nameLen, nameBytes)) {
            if (error) *error = QStringLiteral("truncated pkg entry name");
            return false;
        }
        const QString name = QString::fromUtf8(nameBytes);
        quint32 offset = 0;
        quint32 size = 0;
        if (!readU32(all, pos, offset) || !readU32(all, pos, size)) {
            if (error) *error = QStringLiteral("truncated pkg entry metadata");
            return false;
        }
        if (!isSafeRelativeName(name)) {
            if (error) *error = QStringLiteral("unsafe pkg entry: ") + name;
            return false;
        }
        entries.push_back(PkgEntry{name, offset, size});
    }

    const qsizetype dataBase = pos;
    if (dataBase > all.size()) {
        if (error) *error = QStringLiteral("invalid pkg data base");
        return false;
    }
    m_dataBlock = all.mid(dataBase);
    // Validate ranges.
    for (const PkgEntry& e : entries) {
        const qsizetype end = static_cast<qsizetype>(e.offset) + static_cast<qsizetype>(e.size);
        if (end < 0 || end > m_dataBlock.size()) {
            if (error) *error = QStringLiteral("pkg entry out of bounds: ") + e.name;
            m_entries.clear();
            m_dataBlock.clear();
            return false;
        }
    }
    m_entries = entries;
    return true;
}

bool PkgReader::extractTo(const QString& destinationDir, QString* error) const {
    if (m_pkgPath.isEmpty() || m_entries.isEmpty() && m_dataBlock.isEmpty()) {
        // allow empty? but usually not
    }
    QDir dest(destinationDir);
    if (!dest.exists() && !dest.mkpath(".")) {
        if (error) *error = QStringLiteral("cannot create destination: ") + destinationDir;
        return false;
    }

    const QString destAbs = dest.absolutePath();
    for (const PkgEntry& e : m_entries) {
        if (!isSafeRelativeName(e.name)) {
            if (error) *error = QStringLiteral("unsafe pkg entry: ") + e.name;
            return false;
        }
        const QString outPath = dest.absoluteFilePath(e.name);
        const QString outAbs = QFileInfo(outPath).absoluteFilePath();
        if (!outAbs.startsWith(destAbs + '/')) {
            if (error) *error = QStringLiteral("pkg path escapes destination: ") + e.name;
            return false;
        }
        if (!dest.mkpath(QFileInfo(outPath).path())) {
            if (error) *error = QStringLiteral("cannot create directory for: ") + e.name;
            return false;
        }
        QFileInfo fi(outPath);
        if (fi.exists() && fi.isSymLink()) {
            if (error) *error = QStringLiteral("refusing to overwrite symlink: ") + e.name;
            return false;
        }
        QSaveFile out(outPath);
        if (!out.open(QIODevice::WriteOnly)) {
            if (error) *error = QStringLiteral("cannot write: ") + outPath;
            return false;
        }
        const qsizetype off = static_cast<qsizetype>(e.offset);
        const qsizetype sz = static_cast<qsizetype>(e.size);
        if (out.write(m_dataBlock.constData() + off, sz) != sz) {
            if (error) *error = QStringLiteral("short write: ") + outPath;
            return false;
        }
        if (!out.commit()) {
            if (error) *error = QStringLiteral("commit failed: ") + outPath;
            return false;
        }
    }
    return true;
}

} // namespace lwe
