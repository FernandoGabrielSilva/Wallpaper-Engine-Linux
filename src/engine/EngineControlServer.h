#pragma once
#include <QJsonObject>
#include <QLocalServer>
#include <QObject>

namespace lwe {

class EngineControlServer : public QObject {
    Q_OBJECT
public:
    explicit EngineControlServer(QObject* parent = nullptr);
    bool listen(const QString& socketPath);
    void close();
    QString socketPath() const { return m_socketPath; }

    static QJsonObject handleCommand(const QJsonObject& cmd);

signals:
    void commandReceived(const QJsonObject& cmd, QJsonObject* reply);

private:
    void handleConnection();
    QLocalServer m_server;
    QString m_socketPath;
};

} // namespace lwe
