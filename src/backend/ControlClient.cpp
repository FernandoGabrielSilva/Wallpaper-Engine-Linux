#include "backend/ControlClient.h"
#include "core/Paths.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>

namespace lwe {

static bool isSafeChar(QChar c) {
    const char ch = c.toLatin1();
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-';
}

QString ControlClient::controlKey(const QString& screenRoot, const QString& layer) {
    QString key = screenRoot.isEmpty() ? QStringLiteral("window") : screenRoot;
    if (!layer.isEmpty()) key += "-" + layer;
    for (int i = 0; i < key.size(); ++i) {
        if (!isSafeChar(key[i])) key[i] = '-';
    }
    return key;
}

QString ControlClient::socketPath(const QString& key) {
    return QDir(Paths::controlSocketDir()).filePath(key + ".sock");
}

QStringList ControlClient::transitionNames() {
    static const QStringList kEffects = {
        "fade", "mosaic", "diffuse", "horizontal_slide", "vertical_slide", "horizontal_fade",
        "vertical_fade", "clouds", "burnt_paper", "circular", "zipper", "door", "lines", "zoom",
        "drip", "pixelate", "bricks", "paint", "fade_to_black", "twister", "black_hole", "crt",
        "radial_wipe", "glass_shatter", "bullets", "ice", "boilover"
    };
    return kEffects;
}

int ControlClient::transitionIndex(const QString& name) {
    const QString t = name.trimmed().toLower();
    if (t == "none") return -1;
    if (t == "random") return -2;
    const int idx = transitionNames().indexOf(t);
    return idx >= 0 ? idx : 0; // fade
}

QByteArray ControlClient::encodeRequest(const EngineSwitchRequest& r) {
    QJsonObject o;
    o["path"] = r.path;
    o["is_pkg"] = r.isPkg;
    QJsonObject props;
    for (auto it = r.properties.constBegin(); it != r.properties.constEnd(); ++it) {
        props.insert(it.key(), it.value().toString());
    }
    o["properties"] = props;
    o["transition"] = transitionIndex(r.transition);
    o["transition_time_ms"] = r.transitionDurationMs;
    o["transition_mode"] = r.transitionMode == "continue" ? "continue" : "freeze";
    if (!r.scaling.isEmpty()) o["scaling"] = r.scaling;
    if (r.hasVolume) o["volume"] = r.volume;
    if (r.hasMuted) o["muted"] = r.muted;
    if (!r.audioDevice.isEmpty()) o["audio_device"] = r.audioDevice;
    if (r.hasAudioProcessing) o["audio_processing"] = r.audioProcessing;
    if (r.hasFps) o["fps"] = r.fps;
    if (r.toggleDebugUi) o["toggle_debug_ui"] = true;
    return QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n";
}

bool ControlClient::tryHandoff(const QString& key, const EngineSwitchRequest& request, QString* error) {
    const QString path = socketPath(key);
    QLocalSocket sock;
    sock.connectToServer(path);
    if (!sock.waitForConnected(250)) {
        if (error) *error = sock.errorString();
        return false;
    }
    const QByteArray payload = encodeRequest(request);
    if (sock.write(payload) != payload.size() || !sock.waitForBytesWritten(250)) {
        if (error) *error = QStringLiteral("failed to send control request");
        sock.disconnectFromServer();
        return false;
    }
    // Best-effort read of ack; engine may reply asynchronously.
    if (sock.waitForReadyRead(150)) {
        const QByteArray reply = sock.readAll();
        if (reply.contains("\"ok\":false")) {
            if (error) *error = QStringLiteral("engine rejected request");
            sock.disconnectFromServer();
            return false;
        }
    }
    if (error) error->clear();
    sock.disconnectFromServer();
    return true;
}


bool ControlClient::sendCommand(const QString& key, const QJsonObject& cmd, QJsonObject* reply, int timeoutMs) {
    const QString path = socketPath(key);
    QLocalSocket sock;
    sock.connectToServer(path);
    if (!sock.waitForConnected(timeoutMs)) return false;
    const QByteArray payload = QJsonDocument(cmd).toJson(QJsonDocument::Compact) + "\n";
    if (sock.write(payload) != payload.size() || !sock.waitForBytesWritten(timeoutMs)) {
        sock.disconnectFromServer();
        return false;
    }
    QByteArray line;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (sock.bytesAvailable() > 0 || sock.waitForReadyRead(20)) {
            line += sock.readAll();
            const int nl = line.indexOf('\n');
            if (nl >= 0) { line = line.left(nl); break; }
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        if (sock.state() != QLocalSocket::ConnectedState && sock.bytesAvailable() <= 0) {
            line += sock.readAll();
            break;
        }
    }
    if (line.isEmpty()) line = sock.readAll();
    sock.disconnectFromServer();
    const int nl = line.indexOf('\n');
    const QByteArray payloadLine = (nl >= 0 ? line.left(nl) : line).trimmed();
    const QJsonDocument doc = QJsonDocument::fromJson(payloadLine);
    if (!doc.isObject()) return false;
    const QJsonObject obj = doc.object();
    if (reply) *reply = obj;
    return obj.value("ok").toBool(false);
}
} // namespace lwe