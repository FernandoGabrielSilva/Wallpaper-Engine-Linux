#include "app/WindowLifecycle.h"

namespace lwe {

bool WindowLifecycle::shouldHideOnClose(bool closeToTray, bool trayAvailable) {
    return closeToTray && trayAvailable;
}

bool WindowLifecycle::shouldHideOnMinimize(bool minimizeToTray, bool trayAvailable) {
    return minimizeToTray && trayAvailable;
}

} // namespace lwe
