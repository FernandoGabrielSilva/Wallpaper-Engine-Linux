#pragma once
#include <QtWaylandClient/private/qwaylandshellintegration_p.h>
#include <QtWaylandClient/private/qwaylandshellsurface_p.h>
#include "qwayland-wlr-layer-shell-unstable-v1.h"

namespace lwe {

class LayerShellIntegration;

class LayerShellSurface : public QtWaylandClient::QWaylandShellSurface,
                          public QtWayland::zwlr_layer_surface_v1 {
    Q_OBJECT
public:
    LayerShellSurface(LayerShellIntegration* shell, QtWaylandClient::QWaylandWindow* window);
    ~LayerShellSurface() override;

    bool isExposed() const override;
    void applyConfigure() override;
    void setWindowSize(const QSize& size) override;
    bool wantsDecorations() const override { return false; }

protected:
    void zwlr_layer_surface_v1_configure(uint32_t serial, uint32_t width, uint32_t height) override;
    void zwlr_layer_surface_v1_closed() override;

private:
    void applyInputRegion();
    int layerFromWindow() const;
    QString scopeFromWindow() const;

    LayerShellIntegration* m_shell = nullptr;
    QtWaylandClient::QWaylandWindow* m_window = nullptr;
    bool m_configured = false;
};

class LayerShellIntegration : public QtWaylandClient::QWaylandShellIntegrationTemplate<LayerShellIntegration>,
                              public QtWayland::zwlr_layer_shell_v1 {
public:
    LayerShellIntegration();
    QtWaylandClient::QWaylandShellSurface* createShellSurface(QtWaylandClient::QWaylandWindow* window) override;
};

} // namespace lwe
