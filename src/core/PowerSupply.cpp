#include "core/PowerSupply.h"
#include <QDir>
#include <QFile>

namespace lwe {
namespace {

QString effectiveRoot(const QString& root) {
    if (!root.isEmpty()) return root;
    const QString env = qEnvironmentVariable("LWE_POWER_SUPPLY_ROOT");
    if (!env.isEmpty()) return env;
    return QStringLiteral("/sys/class/power_supply");
}

QString readTrimmed(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll()).trimmed();
}

struct Supplies {
    bool battery = false;
    bool acOnline = false;
};

Supplies scan(const QString& root) {
    Supplies out;
    const QDir dir(effectiveRoot(root));
    if (!dir.exists()) return out;
    const QStringList entries = dir.entryList(QDir::AllDirs | QDir::NoDotAndDotDot);
    for (const QString& name : entries) {
        const QString base = dir.filePath(name);
        const QString type = readTrimmed(base + "/type");
        const QString online = readTrimmed(base + "/online");
        const QString present = readTrimmed(base + "/present");
        if (type.compare("Battery", Qt::CaseInsensitive) == 0) {
            if (present != "0") out.battery = true; // empty/missing present counts as installed
        } else if (online == "1") {
            out.acOnline = true; // Mains, USB-C PD, wireless, ...
        }
    }
    return out;
}

} // namespace

bool PowerSupply::hasBattery(const QString& sysfsRoot) {
    return scan(sysfsRoot).battery;
}

bool PowerSupply::isOnBattery(const QString& sysfsRoot) {
    const Supplies s = scan(sysfsRoot);
    return s.battery && !s.acOnline;
}

} // namespace lwe
