#pragma once

namespace lwe {

class WindowLifecycle {
public:
    static bool shouldHideOnClose(bool closeToTray, bool trayAvailable);
    static bool shouldHideOnMinimize(bool minimizeToTray, bool trayAvailable);
};

} // namespace lwe
