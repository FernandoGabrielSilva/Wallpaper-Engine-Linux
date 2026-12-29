#pragma once
#include <QString>

namespace lwe {

// Reads Linux power-supply state from sysfs (no UPower/D-Bus dependency).
// The PS root can be overridden with LWE_POWER_SUPPLY_ROOT (used by tests).
class PowerSupply {
public:
    static bool hasBattery(const QString& sysfsRoot = {});
    // True when a battery is present and no AC-like supply is online.
    // Desktops without any battery always return false.
    static bool isOnBattery(const QString& sysfsRoot = {});
};

} // namespace lwe
