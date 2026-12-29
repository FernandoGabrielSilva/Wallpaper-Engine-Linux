#pragma once
#include <QString>

namespace lwe {

class AutostartManager {
public:
    static QString autostartDir();
    static QString desktopFilePath();
    static bool isEnabled();
    static bool setEnabled(bool enabled, bool startInBackground, const QString& executablePath);
    static QString buildDesktopContent(bool startInBackground, const QString& executablePath);
};

} // namespace lwe
