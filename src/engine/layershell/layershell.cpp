#include "layershell.h"
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandscreen_p.h>
#include <QtWaylandClient/private/qwaylandsurface_p.h>
#include <QtWaylandClient/private/qwaylandwindow_p.h>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <wayland-client.h>

namespace lwe {

static QString windowPropString(QWindow* w, const char* name, const QString& fallback) {
    if (!w) return fallback;
    const QVariant v = w->property(name);
    if (!v.isValid()) return fallback;
    const QString s = v.toString();
    return s.isEmpty() ? fallback : s;
}

static int windowPropInt(QWindow* w, const char* name, int fallback) {
    if (!w) return fallback;
    const QVariant v = w->property(name);
    if (!v.isValid()) return fallback;
    bool ok = false;
    const int n = v.toInt(&ok);
    return ok ? n : fallback;
}

static bool windowPropBool(QWindow* w, const char* name, bool fallback) {
    if (!w) return fallback;
    const QVariant v = w->property(name);
    if (!v.isValid()) return fallback;
    return v.toBool();
}

LayerShellIntegration::LayerShellIntegration()
    : QtWaylandClient::QWaylandShellIntegrationTemplate<LayerShellIntegration>(4) {}

QtWaylandClient::QWaylandShellSurface* LayerShellIntegration::createShellSurface(QtWaylandClient::QWaylandWindow* window) {
    return new LayerShellSurface(this, window);
}

int LayerShellSurface::layerFromWindow() const {
    const QString layer = windowPropString(m_window->window(), "lweLayer", "background").toLower();
    if (layer == "overlay") return QtWayland::zwlr_layer_shell_v1::layer_overlay;
    if (layer == "top") return QtWayland::zwlr_layer_shell_v1::layer_top;
    if (layer == "bottom") return QtWayland::zwlr_layer_shell_v1::layer_bottom;
    return QtWayland::zwlr_layer_shell_v1::layer_background;
}

QString LayerShellSurface::scopeFromWindow() const {
    return windowPropString(m_window->window(), "lweScope", "lwe-wallpaper");
}

LayerShellSurface::LayerShellSurface(LayerShellIntegration* shell, QtWaylandClient::QWaylandWindow* window)
    : QtWaylandClient::QWaylandShellSurface(window)
    , m_shell(shell)
    , m_window(window) {
    QWindow* qwin = window->window();
    const int layer = layerFromWindow();
    const QByteArray scope = scopeFromWindow().toUtf8();

    struct wl_output* output = nullptr;
    if (window->waylandScreen())
        output = window->waylandScreen()->output();

    init(shell->get_layer_surface(window->waylandSurface()->object(), output, layer, scope.constData()));

    set_anchor(anchor_top | anchor_bottom | anchor_left | anchor_right);

    const int defaultExclusive = (layer <= 1) ? -1 : 0;
    const int exclusive = windowPropInt(qwin, "lweExclusiveZone", defaultExclusive);
    set_exclusive_zone(exclusive);

    const bool keyboard = windowPropBool(qwin, "lweKeyboard", false);
    set_keyboard_interactivity(keyboard ? keyboard_interactivity_on_demand : keyboard_interactivity_none);

    const bool mouse = windowPropBool(qwin, "lweMouseInput", false);
    if (!mouse) {
        qwin->setFlag(Qt::WindowTransparentForInput, true);
    }

    const QSize size = qwin->size();
    setWindowSize(size.isValid() ? size : QSize(1920, 1080));
    applyInputRegion();
}

LayerShellSurface::~LayerShellSurface() {
    if (isInitialized()) destroy();
}

bool LayerShellSurface::isExposed() const {
    return m_configured;
}

void LayerShellSurface::applyConfigure() {
    window()->resizeFromApplyConfigure(window()->window()->size(), QPoint());
    window()->applyConfigureWhenPossible();
}

void LayerShellSurface::setWindowSize(const QSize& size) {
    if (isInitialized()) set_size(size.width(), size.height());
    applyInputRegion();
}

void LayerShellSurface::applyInputRegion() {
    QWindow* qwin = m_window->window();
    const bool mouse = windowPropBool(qwin, "lweMouseInput", false);
    if (mouse) {
        wl_surface_set_input_region(m_window->waylandSurface()->object(), nullptr);
        return;
    }
    auto* display = m_window->display();
    if (!display || !display->compositor()) return;
    struct wl_region* region = wl_compositor_create_region(display->compositor()->object());
    // empty region => no input
    wl_surface_set_input_region(m_window->waylandSurface()->object(), region);
    wl_region_destroy(region);
}

void LayerShellSurface::zwlr_layer_surface_v1_configure(uint32_t serial, uint32_t width, uint32_t height) {
    ack_configure(serial);
    m_configured = true;
    if (width > 0 && height > 0) {
        window()->resizeFromApplyConfigure(QSize(width, height), QPoint());
    } else {
        applyConfigure();
    }
    window()->applyConfigureWhenPossible();
    window()->updateExposure();
}

void LayerShellSurface::zwlr_layer_surface_v1_closed() {
    window()->window()->close();
}

} // namespace lwe
