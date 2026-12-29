#include "MprisMonitor.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusServiceWatcher>

namespace lwe {

static QStringList parseArtistVariant(const QVariant& artist) {
    if (artist.canConvert<QStringList>()) return artist.toStringList();
    const QString s = artist.toString().trimmed();
    if (s.isEmpty()) return {};
    return {s};
}

MprisMonitor::MprisMonitor(QObject* parent) : QObject(parent) {}

void MprisMonitor::start() {
    if (m_running) return;
    m_running = true;

    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;

    bus.connect(QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("/org/freedesktop/DBus"),
                QStringLiteral("org.freedesktop.DBus"),
                QStringLiteral("NameOwnerChanged"),
                this,
                SLOT(handleNameOwnerChanged(QString,QString,QString)));

    refreshPlayers();
}

void MprisMonitor::stop() {
    if (!m_running) return;
    m_running = false;
    disconnectPlayers();
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.disconnect(QStringLiteral("org.freedesktop.DBus"),
                       QStringLiteral("/org/freedesktop/DBus"),
                       QStringLiteral("org.freedesktop.DBus"),
                       QStringLiteral("NameOwnerChanged"),
                       this,
                       SLOT(handleNameOwnerChanged(QString,QString,QString)));
    }
}

MprisMetadata MprisMonitor::parseMetadataMap(const QVariantMap& metadata, const QString& playbackStatus) {
    MprisMetadata out;
    out.title = metadata.value(QStringLiteral("xesam:title")).toString();
    out.artist = parseArtistVariant(metadata.value(QStringLiteral("xesam:artist"))).join(QStringLiteral(", "));
    out.album = metadata.value(QStringLiteral("xesam:album")).toString();
    out.playbackStatus = playbackStatus;
    return out;
}

void MprisMonitor::refreshPlayers() {
    m_players.clear();
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    const QDBusReply<QStringList> reply = bus.interface()->registeredServiceNames();
    if (!reply.isValid()) return;
    for (const QString& name : reply.value()) {
        if (name.startsWith(QStringLiteral("org.mpris.MediaPlayer2."))) {
            m_players.push_back(name);
            connectToPlayer(name);
        }
    }
    // Pick an active/playing player if any.
    for (const QString& name : m_players) updateFromPlayer(name);
}

void MprisMonitor::connectToPlayer(const QString& service) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    bus.connect(service,
                QStringLiteral("/org/mpris/MediaPlayer2"),
                QStringLiteral("org.freedesktop.DBus.Properties"),
                QStringLiteral("PropertiesChanged"),
                this,
                SLOT(handlePropertiesChanged(QString,QVariantMap,QStringList)));
}

void MprisMonitor::disconnectPlayers() {
    auto bus = QDBusConnection::sessionBus();
    for (const QString& service : m_players) {
        if (!bus.isConnected()) break;
        bus.disconnect(service,
                       QStringLiteral("/org/mpris/MediaPlayer2"),
                       QStringLiteral("org.freedesktop.DBus.Properties"),
                       QStringLiteral("PropertiesChanged"),
                       this,
                       SLOT(handlePropertiesChanged(QString,QVariantMap,QStringList)));
    }
    m_players.clear();
    m_activePlayer.clear();
    m_current = {};
}

void MprisMonitor::handleNameOwnerChanged(const QString& name, const QString& oldOwner, const QString& newOwner) {
    Q_UNUSED(oldOwner);
    if (!m_running) return;
    if (!name.startsWith(QStringLiteral("org.mpris.MediaPlayer2."))) return;
    if (!newOwner.isEmpty()) {
        if (!m_players.contains(name)) {
            m_players.push_back(name);
            connectToPlayer(name);
            updateFromPlayer(name);
        }
    } else {
        m_players.removeAll(name);
        if (m_activePlayer == name) {
            m_activePlayer.clear();
            m_current = {};
            // pick another player
            for (const QString& p : m_players) updateFromPlayer(p);
            emit changed(m_current);
        }
    }
}

void MprisMonitor::handlePropertiesChanged(const QString& interface, const QVariantMap& changed, const QStringList& invalidated) {
    Q_UNUSED(invalidated);
    if (!m_running) return;
    if (interface != QStringLiteral("org.mpris.MediaPlayer2.Player")) return;

    // We don't know the service name from the slot signature; refresh active players.
    // This is cheap (few players) and keeps code simple/safe.
    const QString status = changed.value(QStringLiteral("PlaybackStatus")).toString();
    if (changed.contains(QStringLiteral("Metadata")) || !status.isEmpty()) {
        for (const QString& name : m_players) updateFromPlayer(name);
    }
}

void MprisMonitor::updateFromPlayer(const QString& service) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;

    QDBusInterface iface(service,
                         QStringLiteral("/org/mpris/MediaPlayer2"),
                         QStringLiteral("org.freedesktop.DBus.Properties"),
                         bus);
    if (!iface.isValid()) return;

    auto unwrapVariant = [](const QVariant& v) -> QVariant {
        if (v.canConvert<QDBusVariant>()) return qvariant_cast<QDBusVariant>(v).variant();
        if (v.userType() == qMetaTypeId<QDBusArgument>()) {
            // sometimes nested
        }
        return v;
    };

    const QDBusMessage statusMsg = iface.call(QStringLiteral("Get"),
                                              QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                              QStringLiteral("PlaybackStatus"));
    QString status;
    if (statusMsg.type() == QDBusMessage::ReplyMessage && !statusMsg.arguments().isEmpty()) {
        status = unwrapVariant(statusMsg.arguments().at(0)).toString();
    }

    const QDBusMessage metaMsg = iface.call(QStringLiteral("Get"),
                                            QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                            QStringLiteral("Metadata"));
    QVariantMap metadata;
    if (metaMsg.type() == QDBusMessage::ReplyMessage && !metaMsg.arguments().isEmpty()) {
        QVariant v = unwrapVariant(metaMsg.arguments().at(0));
        if (v.canConvert<QDBusArgument>()) {
            const QDBusArgument arg = v.value<QDBusArgument>();
            arg >> metadata;
        } else if (v.canConvert<QVariantMap>()) {
            metadata = v.toMap();
        }
    }

    MprisMetadata next = parseMetadataMap(metadata, status);
    next.playerService = service;

    // Prefer playing player; otherwise keep first known.
    const bool isPlaying = (status == QStringLiteral("Playing"));
    const bool activeMissing = m_activePlayer.isEmpty() || !m_players.contains(m_activePlayer);
    const bool shouldTake = isPlaying || activeMissing || (m_activePlayer == service);
    if (!shouldTake) return;

    const bool meaningful = !next.title.isEmpty() || !next.artist.isEmpty() || !next.playbackStatus.isEmpty();
    if (!meaningful && !isPlaying) return;

    const bool changedNow = (m_current.title != next.title || m_current.artist != next.artist
                             || m_current.album != next.album || m_current.playbackStatus != next.playbackStatus
                             || m_current.playerService != next.playerService);
    m_activePlayer = service;
    m_current = next;
    if (changedNow) emit changed(m_current);
}

} // namespace lwe
