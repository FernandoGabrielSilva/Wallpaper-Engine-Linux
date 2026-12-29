#pragma once
#include <QString>
#include <QVariantMap>

namespace lwe {

struct EngineSwitchRequest {
    QString path;
    bool isPkg = false;
    QVariantMap properties; // name -> string value
    QString transition = "fade";
    int transitionDurationMs = 1000;
    QString transitionMode = "freeze";
    QString scaling;          // empty = keep
    bool hasVolume = false;
    float volume = 100.0f;
    bool hasMuted = false;
    bool muted = false;
    QString audioDevice;      // empty = keep
    bool hasAudioProcessing = false;
    bool audioProcessing = true;
    bool hasFps = false;
    int fps = 0;
    bool toggleDebugUi = false;
};

class ControlClient {
public:
    static QString controlKey(const QString& screenRoot, const QString& layer);
    static QString socketPath(const QString& key);
    // Returns true when a live instance accepted the request.
    static bool tryHandoff(const QString& key, const EngineSwitchRequest& request, QString* error = nullptr);
    static bool sendCommand(const QString& key, const QJsonObject& cmd, QJsonObject* reply = nullptr, int timeoutMs = 1500);
    static QByteArray encodeRequest(const EngineSwitchRequest& request);
    static QStringList transitionNames();
    static int transitionIndex(const QString& name);
};

} // namespace lwe
