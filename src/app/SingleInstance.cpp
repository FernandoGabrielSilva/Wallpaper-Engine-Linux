#include "app/SingleInstance.h"
#include "core/Paths.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>

namespace lwe {

SingleInstance::SingleInstance(QObject* parent) : QObject(parent) {}

SingleInstance::~SingleInstance() {
    if (m_server) {
        m_server->close();
        const QString path = socketPath();
        if (!path.isEmpty()) QFile::remove(path);
    }
}

QString SingleInstance::lockPath() const {
    return QDir(Paths::runtimeDir()).filePath("app.lock");
}

QString SingleInstance::socketPath() const {
    return QDir(Paths::runtimeDir()).filePath("app.sock");
}

bool SingleInstance::tryAcquire() {
    QDir().mkpath(Paths::runtimeDir());
    m_lock = std::make_unique<QLockFile>(lockPath());
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(100)) {
        m_primary = false;
        return false;
    }

    const QString sock = socketPath();
    QFile::remove(sock);
    m_server = new QLocalServer(this);
    connect(m_server, &QLocalServer::newConnection, this, &SingleInstance::handleNewConnection);
    if (!m_server->listen(sock)) {
        m_lock->unlock();
        m_lock.reset();
        m_server->deleteLater();
        m_server = nullptr;
        m_primary = false;
        return false;
    }
    m_primary = true;
    return true;
}

bool SingleInstance::isPrimary() const {
    return m_primary;
}

void SingleInstance::setMessageHandler(std::function<QJsonObject(const QJsonObject&)> handler) {
    m_handler = std::move(handler);
}

void SingleInstance::handleNewConnection() {
    qWarning() << "singleinstance newConnection pending" << (m_server && m_server->hasPendingConnections());
    while (m_server && m_server->hasPendingConnections()) {
        QLocalSocket* socket = m_server->nextPendingConnection();
        if (!socket) continue;
        auto process = [this, socket]() {
            while (socket->canReadLine() || socket->bytesAvailable() > 0) {
                QByteArray line = socket->canReadLine() ? socket->readLine().trimmed() : socket->readAll().trimmed();
                if (line.isEmpty()) continue;
                QJsonObject msg;
                const QJsonDocument doc = QJsonDocument::fromJson(line);
                if (doc.isObject()) msg = doc.object();
                QJsonObject reply{{"ok", true}};
                if (m_handler) reply = m_handler(msg);
                emit messageReceived(msg);
                socket->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + "\n");
                socket->flush();
            }
        };
        connect(socket, &QLocalSocket::readyRead, this, process);
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        if (socket->bytesAvailable() > 0) process();
    }
}

bool SingleInstance::sendToPrimary(const QJsonObject& message, int timeoutMs) {
    QLocalSocket socket;
    const QString sock = QDir(Paths::runtimeDir()).filePath("app.sock");
    socket.connectToServer(sock);
    if (!socket.waitForConnected(timeoutMs)) {
        qWarning() << "sendToPrimary connect failed" << sock << socket.errorString();
        return false;
    }
    socket.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + "\n");
    socket.flush();

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs && socket.bytesAvailable() <= 0) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (socket.state() != QLocalSocket::ConnectedState && socket.bytesAvailable() <= 0) break;
        if (socket.waitForReadyRead(20)) break;
    }

    const QByteArray reply = socket.readAll().trimmed();
    socket.disconnectFromServer();
    const QJsonDocument doc = QJsonDocument::fromJson(reply);
    if (!doc.isObject()) return false;
    return doc.object().value("ok").toBool(true);
}

} // namespace lwe
