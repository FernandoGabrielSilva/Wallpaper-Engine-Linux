#include "layershell.h"
#include <QtWaylandClient/private/qwaylandshellintegrationplugin_p.h>

namespace lwe {

class LayerShellIntegrationPlugin : public QtWaylandClient::QWaylandShellIntegrationPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QWaylandShellIntegrationFactoryInterface_iid FILE "plugin.json")
public:
    QtWaylandClient::QWaylandShellIntegration* create(const QString& key, const QStringList&) override {
        if (key == QLatin1String("lwe-layer-shell"))
            return new LayerShellIntegration();
        return nullptr;
    }
};

} // namespace lwe

#include "plugin.moc"
