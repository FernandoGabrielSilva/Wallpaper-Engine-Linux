#pragma once
#include <QObject>
#include <QTcpServer>
#include <QUrl>

namespace lwe {

class WebLocalServer : public QObject {
    Q_OBJECT
public:
    explicit WebLocalServer(QObject* parent = nullptr);
    bool start(const QString& rootDir);
    QUrl baseUrl() const;
    void stop();
    QString rootDir() const { return m_rootDir; }

private:
    void handleConnection();
    QByteArray handleRequest(const QByteArray& request, int* statusCode = nullptr);

    QTcpServer m_server;
    QString m_rootDir;
};

} // namespace lwe
