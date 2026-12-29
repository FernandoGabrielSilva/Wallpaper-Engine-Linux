#include "core/PkgMaterializer.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include "core/PkgReader.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>

namespace lwe {

QString PkgMaterializer::cacheDirFor(const QString& pkgPath) {
    const QFileInfo fi(pkgPath);
    const QByteArray key = fi.absoluteFilePath().toUtf8() + "|" +
                           QByteArray::number(fi.size()) + "|" +
                           QByteArray::number(fi.lastModified().toMSecsSinceEpoch());
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex());
    return QDir(Paths::cacheDir()).filePath("pkg/" + hash);
}

QString PkgMaterializer::materialize(const QString& pkgPath, QString* error) {
    PkgReader reader;
    if (!reader.load(pkgPath, error)) return {};

    const QString outDir = cacheDirFor(pkgPath);
    const QString marker = QDir(outDir).filePath(".lwe-materialized");
    if (QFileInfo::exists(marker) && QFileInfo::exists(QDir(outDir).filePath("project.json"))) {
        return outDir;
    }

    QDir().mkpath(outDir);
    if (!reader.extractTo(outDir, error)) return {};

    QFile mark(marker);
    if (mark.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        mark.write(pkgPath.toUtf8());
        mark.close();
    }
    Logger::info("pkg", "materialized " + pkgPath + " -> " + outDir);
    return outDir;
}

} // namespace lwe
