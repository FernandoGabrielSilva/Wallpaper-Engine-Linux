#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantMap>

namespace lwe {

struct MprisMetadata {
    QString title;
    QString artist;
    QString album;
    QString playbackStatus;
    QString playerService;
};

class MprisMonitor : public QObject {
    Q_OBJECT
public:
    explicit MprisMonitor(QObject* parent = nullptr);
    void start();
    void stop();
    MprisMetadata current() const { return m_current; }

    static MprisMetadata parseMetadataMap(const QVariantMap& metadata, const QString& playbackStatus = QString());

signals:
    void changed(const lwe::MprisMetadata& meta);

private slots:
    void refreshPlayers();
    void handlePropertiesChanged(const QString& interface, const QVariantMap& changed, const QStringList& invalidated);
    void handleNameOwnerChanged(const QString& name, const QString& oldOwner, const QString& newOwner);

private:
    void connectToPlayer(const QString& service);
    void disconnectPlayers();
    void updateFromPlayer(const QString& service);

    MprisMetadata m_current;
    QStringList m_players;
    QString m_activePlayer;
    bool m_running = false;
};

} // namespace lwe
