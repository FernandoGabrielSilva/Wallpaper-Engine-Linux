#pragma once
#include <QPair>
#include <QString>
#include <QStringList>
#include <QTime>
#include <QVariantMap>
#include <QVector>

namespace lwe {

struct SchedulePoint {
    QTime time;
    QString wallpaper;
};

struct PlaylistEntry {
    QString name;
    QStringList items;
    int intervalMinutes = 30;
    bool shuffle = false;
    QString mode = "interval"; // interval|schedule
    QVector<SchedulePoint> schedule;
    QString transition = "random";

    static PlaylistEntry fromVariant(const QVariantMap& m);
    QVariantMap toVariant() const;
    bool isValid() const;
};

class PlaylistScheduler {
public:
    static QString nextInInterval(const PlaylistEntry& entry, const QString& current, quint32 seed = 0);
    static QString currentAt(const PlaylistEntry& entry, const QTime& now);
    static QPair<QTime, QString> nextAfter(const PlaylistEntry& entry, const QTime& now);
};

} // namespace lwe
