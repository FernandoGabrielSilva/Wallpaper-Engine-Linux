#pragma once
#include <QString>
#include <QStringList>

namespace lwe {

class Paths {
public:
    static QString configDir();
    static QString configFile();
    static QString dataDir();
    static QString cacheDir();
    static QString runtimeDir();
    static QString controlSocketDir();
    static QString controlSocketPath(const QString& key);

    static QString defaultEngineBinary();
    static QStringList defaultWorkshopRoots();
    static QString defaultSteamRoot();
};

} // namespace lwe
