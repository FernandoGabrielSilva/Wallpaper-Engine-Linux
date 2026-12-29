#pragma once
#include <QJsonObject>
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <functional>
#include <memory>

namespace lwe {

class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(QObject* parent = nullptr);
    ~SingleInstance() override;

    bool tryAcquire();
    bool isPrimary() const;
    static bool sendToPrimary(const QJsonObject& message, int timeoutMs = 2000);
    void setMessageHandler(std::function<QJsonObject(const QJsonObject&)> handler);

signals:
    void messageReceived(const QJsonObject& message);

private:
    void handleNewConnection();
    QString socketPath() const;
    QString lockPath() const;

    std::unique_ptr<QLockFile> m_lock;
    QLocalServer* m_server = nullptr;
    std::function<QJsonObject(const QJsonObject&)> m_handler;
    bool m_primary = false;
};

} // namespace lwe
