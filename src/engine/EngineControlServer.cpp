#include "EngineControlServer.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <memory>

namespace lwe {

EngineControlServer::EngineControlServer(QObject* parent) : QObject(parent) {
    connect(&m_server, &QLocalServer::newConnection, this, &EngineControlServer::handleConnection);
}

bool EngineControlServer::listen(const QString& socketPath) {
    close();
    m_socketPath = socketPath;
    QDir().mkpath(QFileInfo(m_socketPath).absolutePath());
    QFile::remove(m_socketPath);
    return m_server.listen(m_socketPath);
}

void EngineControlServer::close() {
    if (m_server.isListening()) m_server.close();
    if (!m_socketPath.isEmpty()) QFile::remove(m_socketPath);
}

QJsonObject EngineControlServer::handleCommand(const QJsonObject& cmd) {
    const QString name = cmd.value("cmd").toString(cmd.value("action").toString());
    if (name.isEmpty() && !cmd.contains("path")) {
        return QJsonObject{{"ok", false}, {"error", "missing command"}};
    }
    if (name == "ping") return QJsonObject{{"ok", true}, {"pong", true}};
    if (name == "pause" || name == "play" || name == "resume" || name == "stop" || name == "quit"
        || name == "fps" || name == "volume" || name == "scaling" || name == "property"
        || name == "effects" || name == "objects" || name == "audio" || name == "screenshot") {
        return QJsonObject{{"ok", true}};
    }
    if (cmd.contains("path") || name == "switch") return QJsonObject{{"ok", true}};
    if (name.isEmpty()) return QJsonObject{{"ok", false}, {"error", "missing command"}};
    return QJsonObject{{"ok", false}, {"error", "unknown command"}};
}

void EngineControlServer::handleConnection() {
    while (QLocalSocket* client = m_server.nextPendingConnection()) {
        auto buffer = std::make_shared<QByteArray>();
        connect(client, &QLocalSocket::readyRead, this, [this, client, buffer]() {
            buffer->append(client->readAll());
            while (true) {
                const int nl = buffer->indexOf('\n');
                if (nl < 0) break;
                const QByteArray line = buffer->left(nl).trimmed();
                buffer->remove(0, nl + 1);
                if (line.isEmpty()) continue;
                QJsonParseError parseError;
                const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
                QJsonObject reply;
                if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
                    reply = QJsonObject{{"ok", false}, {"error", "malformed json"}};
                } else {
                    const QJsonObject cmd = doc.object();
                    reply = handleCommand(cmd);
                    QJsonObject enriched = reply;
                    emit commandReceived(cmd, &enriched);
                    reply = enriched;
                }
                client->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + "\n");
                client->flush();
            }
        });
        connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
    }
}

} // namespace lwe
