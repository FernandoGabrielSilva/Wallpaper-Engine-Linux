#pragma once
#include <QObject>
#include <QVariantMap>

namespace lwe {

struct MprisMetadata {
    QString title;
    QString artist;
    QString album;
    QString playbackStatus;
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

private:
    MprisMetadata m_current;
    bool m_running = false;
};

} // namespace lwe
