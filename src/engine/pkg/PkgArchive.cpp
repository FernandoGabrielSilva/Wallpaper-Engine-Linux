#include "PkgArchive.h"
#include "core/Logger.h"
#include <QCryptographicHash>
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

static bool isSafeRelativeName(const QString& name) {
    if (name.isEmpty()) return false;
    if (name.contains('\\')) return false;
    if (name.startsWith('/')) return false;
    if (name.contains(':')) return false;
    if (name.startsWith("./") || name.startsWith("../")) return false;
    const QStringList parts = name.split('/', Qt::KeepEmptyParts);
    for (const QString& p : parts) {
        if (p.isEmpty() || p == "." || p == "..") return false;
    }
    return true;
}

QString PkgArchive::normalizeName(const QString& name) const {
    return name.trimmed().toLower();
}

bool PkgArchive::open(const QString& path, QString* error) {
    m_entries.clear();
    m_names.clear();
    m_dataBlock.clear();
    m_version.clear();
    m_pkgPath = QFileInfo(path).absoluteFilePath();

    QFile f(m_pkgPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("cannot open pkg: ") + f.errorString();
        return false;
    }
    const QByteArray all = f.readAll();
    if (all.size() < 16) { if (error) *error = "pkg too small"; return false; }

    auto parseAt = [&](qsizetype pos, bool hasLenPrefix) -> bool {
        m_entries.clear(); m_names.clear(); m_dataBlock.clear(); m_version.clear();
        quint32 magicLen = 0;
        if (hasLenPrefix) {
            if (!readU32(all, pos, magicLen) || magicLen < 4 || magicLen > 64) return false;
        } else {
            // magic is literal "PKGV0001" (8 chars) null-terminated maybe not; detect
            magicLen = 8;
        }
        QByteArray magic;
        if (!readBytes(all, pos, magicLen, magic)) return false;
        const QString version = QString::fromLatin1(magic).trimmed();
        if (!version.startsWith("PKGV")) return false;

        quint32 count = 0;
        if (!readU32(all, pos, count) || count > 200000) return false;

        QHash<QString, Entry> entries;
        QStringList names;
        for (quint32 i = 0; i < count; ++i) {
            quint32 nameLen = 0;
            if (!readU32(all, pos, nameLen) || nameLen == 0 || nameLen > 4096) return false;
            QByteArray nameBytes;
            if (!readBytes(all, pos, nameLen, nameBytes)) return false;
            const QString name = QString::fromUtf8(nameBytes);
            quint32 offset = 0, size = 0;
            if (!readU32(all, pos, offset) || !readU32(all, pos, size)) return false;
            if (!isSafeRelativeName(name)) {
                if (error) *error = QStringLiteral("unsafe pkg entry: ") + name;
                return false;
            }
            const QString key = name.trimmed().toLower();
            entries.insert(key, Entry{offset, size});
            names.push_back(name);
        }

        const qsizetype dataBase = pos;
        if (dataBase > all.size()) return false;
        QByteArray dataBlock = all.mid(dataBase);
        // Validate ranges as relative offsets first.
        bool relativeOk = true;
        for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
            const qsizetype end = qsizetype(it->offset) + qsizetype(it->size);
            if (end < 0 || end > dataBlock.size()) { relativeOk = false; break; }
        }
        if (!relativeOk) {
            // Try absolute offsets.
            bool absOk = true;
            QHash<QString, Entry> absEntries;
            for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
                const qsizetype off = qsizetype(it->offset);
                const qsizetype end = off + qsizetype(it->size);
                if (off < dataBase || end < 0 || end > all.size()) { absOk = false; break; }
                absEntries.insert(it.key(), Entry{quint32(off - dataBase), it->size});
            }
            if (!absOk) return false;
            entries = absEntries;
        }

        m_version = version;
        m_entries = entries;
        m_names = names;
        m_dataBlock = dataBlock;
        return true;
    };

    // Variant A: u32 length prefix then "PKGV..."
    qsizetype pos0 = 0;
    if (parseAt(pos0, true)) return true;
    // Variant B: magic directly at 0
    if (parseAt(0, false)) return true;
    // Variant C: sometimes starts at offset 4
    if (all.size() > 4) {
        const QByteArray maybe = all.mid(4, 4);
        if (maybe == "PKGV") {
            if (parseAt(4, false)) return true;
        }
    }

    if (error && error->isEmpty()) *error = "unsupported pkg format";
    if (error && !error->isEmpty()) return false;
    if (error) *error = "unsupported pkg format";
    return false;
}

QStringList PkgArchive::entries() const {
    return m_names;
}

bool PkgArchive::contains(const QString& name) const {
    return m_entries.contains(normalizeName(name));
}

QByteArray PkgArchive::read(const QString& name, QString* error) const {
    const auto it = m_entries.constFind(normalizeName(name));
    if (it == m_entries.constEnd()) {
        if (error) *error = QStringLiteral("pkg entry not found: ") + name;
        return {};
    }
    const qsizetype off = qsizetype(it->offset);
    const qsizetype sz = qsizetype(it->size);
    if (off < 0 || sz < 0 || off + sz > m_dataBlock.size()) {
        if (error) *error = QStringLiteral("pkg entry out of bounds: ") + name;
        return {};
    }
    return m_dataBlock.mid(off, sz);
}

bool PkgArchive::materialize(const QString& cacheRoot, QString* outDir, QString* error) const {
    if (m_pkgPath.isEmpty()) { if (error) *error = "pkg not loaded"; return false; }
    const QFileInfo fi(m_pkgPath);
    const QByteArray key = fi.absoluteFilePath().toUtf8() + "|" + QByteArray::number(fi.size()) + "|" + QByteArray::number(fi.lastModified().toMSecsSinceEpoch());
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex());
    const QString dir = QDir(cacheRoot).filePath("pkg/" + hash);
    QDir().mkpath(dir);
    const QString destAbs = QDir(dir).absolutePath();

    for (const QString& name : m_names) {
        if (!isSafeRelativeName(name)) { if (error) *error = "unsafe pkg entry: " + name; return false; }
        const QString outPath = QDir(dir).absoluteFilePath(name);
        const QString outAbs = QFileInfo(outPath).absoluteFilePath();
        if (!outAbs.startsWith(destAbs + '/')) { if (error) *error = "pkg path escapes destination: " + name; return false; }
        if (!QDir().mkpath(QFileInfo(outPath).absolutePath())) { if (error) *error = "cannot create directory for: " + name; return false; }
        const QFileInfo outFi(outPath);
        if (outFi.isSymLink() || (outFi.exists() && !outFi.isFile())) { if (error) *error = "refusing to overwrite symlink: " + name; return false; }
        // if exists with same size, skip
        const QByteArray bytes = read(name, error);
        if (bytes.isNull() && error && !error->isEmpty()) return false;
        QSaveFile out(outPath);
        if (!out.open(QIODevice::WriteOnly)) { if (error) *error = "cannot write: " + outPath; return false; }
        if (out.write(bytes) != bytes.size()) { if (error) *error = "short write: " + outPath; return false; }
        if (!out.commit()) { if (error) *error = "commit failed: " + outPath; return false; }
    }

    if (outDir) *outDir = dir;
    return true;
}

} // namespace lwe
