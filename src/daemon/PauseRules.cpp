#include "daemon/PauseRules.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace lwe {

QVector<HyprClientInfo> PauseRules::parseHyprClients(const QByteArray& json) {
    QVector<HyprClientInfo> out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    for (const QJsonValue& v : doc.array()) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        HyprClientInfo c;
        c.windowClass = o.value("class").toString();
        c.initialClass = o.value("initialClass").toString();
        c.mapped = o.value("mapped").toBool(false);
        c.hidden = o.value("hidden").toBool(false);
        c.monitorId = o.value("monitor").toInt(-1);
        c.workspaceType = o.value("workspace").toObject().value("type").toString();
        c.fullscreen = o.value("fullscreen").toInt(0);
        c.fullscreenClient = o.value("fullscreenClient").toInt(0);
        out.push_back(c);
    }
    return out;
}

static bool classMatchesFilter(const HyprClientInfo& c, const QStringList& classFilter) {
    if (classFilter.isEmpty()) return true;
    for (const QString& f : classFilter) {
        const QString needle = f.trimmed();
        if (needle.isEmpty()) continue;
        if (c.windowClass.compare(needle, Qt::CaseInsensitive) == 0) return true;
        if (c.initialClass.compare(needle, Qt::CaseInsensitive) == 0) return true;
    }
    return false;
}

bool PauseRules::clientTriggersPause(const HyprClientInfo& c, int fullscreenMode, bool pauseOnMaximized,
                                     const QStringList& classFilter) {
    if (!c.mapped || c.hidden) return false;
    if (!classMatchesFilter(c, classFilter)) return false;
    const int fs = qMax(c.fullscreen, c.fullscreenClient);
    if (fullscreenMode == 2) return fs >= 2;
    // mode 1 (default): fullscreen or maximized counts.
    if (fs >= 1) return true;
    if (pauseOnMaximized && fs >= 1) return true;
    return false;
}

QSet<QString> PauseRules::fullscreenPausedOutputs(const QVector<HyprClientInfo>& clients,
                                                  const QMap<int, QString>& monitorNamesById,
                                                  int fullscreenMode, bool pauseOnMaximized,
                                                  const QStringList& classFilter) {
    QSet<QString> out;
    for (const HyprClientInfo& c : clients) {
        if (!clientTriggersPause(c, fullscreenMode, pauseOnMaximized, classFilter)) continue;
        const QString name = monitorNamesById.value(c.monitorId);
        if (!name.isEmpty()) out.insert(name);
        else out.insert(QStringLiteral("*"));
    }
    return out;
}

int PauseRules::effectiveFps(int configuredFps, bool onBattery, int fpsOnBattery) {
    if (onBattery && fpsOnBattery > 0) return fpsOnBattery;
    return configuredFps;
}

bool PauseRules::shouldAutomuteOthers(const QVector<QVariantMap>& sinkInputs, quint64 ownPid, bool automuteEnabled) {
    if (!automuteEnabled) return false;
    for (const QVariantMap& input : sinkInputs) {
        const QVariantMap props = input.value("properties").toMap();
        bool ok = false;
        const quint64 pid = props.value("application.process.id").toString().toULongLong(&ok);
        if (!ok) {
            const qulonglong pidNum = props.value("application.process.id").toULongLong(&ok);
            if (ok && pidNum == ownPid) continue;
        } else if (pid == ownPid) {
            continue;
        }
        const QString pidStr = props.value("application.process.id").toString();
        if (!pidStr.isEmpty() && pidStr.toULongLong() == ownPid) continue;
        if (input.value("corked").toBool()) continue;
        // Another active sink input exists.
        return true;
    }
    return false;
}

} // namespace lwe
