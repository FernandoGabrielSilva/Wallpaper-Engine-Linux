#pragma once
#include <QString>

namespace lwe {

class PkgMaterializer {
public:
    static QString cacheDirFor(const QString& pkgPath);
    static QString materialize(const QString& pkgPath, QString* error = nullptr);
};

} // namespace lwe
