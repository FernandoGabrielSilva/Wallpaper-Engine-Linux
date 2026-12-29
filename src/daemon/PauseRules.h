#pragma once
#include <QByteArray>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

namespace lwe {

struct HyprClientInfo {
    QString windowClass;
    QString initialClass;
    bool mapped = false;
    bool hidden = false;
    int monitorId = -1;
    QString workspaceType;
    int fullscreen = 0;
    int fullscreenClient = 0;
};

class PauseRules {
public:
    static QVector<HyprClientInfo> parseHyprClients(const QByteArray& json);
    static bool clientTriggersPause(const HyprClientInfo& c, int fullscreenMode, bool pauseOnMaximized,
                                    const QStringList& classFilter);
    static QSet<QString> fullscreenPausedOutputs(const QVector<HyprClientInfo>& clients,
                                                 const QMap<int, QString>& monitorNamesById,
                                                 int fullscreenMode, bool pauseOnMaximized,
                                                 const QStringList& classFilter);
    static int effectiveFps(int configuredFps, bool onBattery, int fpsOnBattery);
    static bool shouldAutomuteOthers(const QVector<QVariantMap>& sinkInputs, quint64 ownPid, bool automuteEnabled);
};

} // namespace lwe
