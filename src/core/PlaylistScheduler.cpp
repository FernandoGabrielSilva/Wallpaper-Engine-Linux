#include "core/PlaylistScheduler.h"
#include <QRandomGenerator>
#include <QVariantList>
#include <algorithm>

namespace lwe {

PlaylistEntry PlaylistEntry::fromVariant(const QVariantMap& m) {
    PlaylistEntry p;
    p.name = m.value("name").toString();
    p.items = m.value("items").toStringList();
    p.intervalMinutes = qMax(1, m.value("intervalMinutes", 30).toInt());
    p.shuffle = m.value("shuffle").toBool();
    p.mode = m.value("mode", "interval").toString();
    p.transition = m.value("transition", "random").toString();
    const QVariantList sched = m.value("schedule").toList();
    for (const QVariant& v : sched) {
        const QVariantMap sm = v.toMap();
        const QTime t = QTime::fromString(sm.value("time").toString(), "HH:mm");
        const QString wp = sm.value("wallpaper").toString();
        if (t.isValid() && !wp.isEmpty()) p.schedule.push_back({t, wp});
    }
    std::sort(p.schedule.begin(), p.schedule.end(), [](const SchedulePoint& a, const SchedulePoint& b) { return a.time < b.time; });
    return p;
}

QVariantMap PlaylistEntry::toVariant() const {
    QVariantMap m;
    m["name"] = name;
    m["items"] = items;
    m["intervalMinutes"] = intervalMinutes;
    m["shuffle"] = shuffle;
    m["mode"] = mode;
    m["transition"] = transition;
    QVariantList sched;
    for (const SchedulePoint& sp : schedule)
        sched.push_back(QVariantMap{{"time", sp.time.toString("HH:mm")}, {"wallpaper", sp.wallpaper}});
    m["schedule"] = sched;
    return m;
}

bool PlaylistEntry::isValid() const {
    if (name.trimmed().isEmpty()) return false;
    if (mode == "schedule") return !schedule.isEmpty();
    return !items.isEmpty();
}

QString PlaylistScheduler::nextInInterval(const PlaylistEntry& entry, const QString& current, quint32 seed) {
    if (entry.items.isEmpty()) return {};
    if (entry.items.size() == 1) return entry.items.first();
    if (entry.shuffle) {
        QStringList candidates;
        for (const QString& item : entry.items) if (item != current) candidates.push_back(item);
        if (candidates.isEmpty()) return entry.items.first();
        if (seed == 0) return candidates.at(QRandomGenerator::global()->bounded(candidates.size()));
        return candidates.at(int(seed % quint32(candidates.size())));
    }
    const int idx = entry.items.indexOf(current);
    if (idx < 0) return entry.items.first();
    return entry.items.at((idx + 1) % entry.items.size());
}

QString PlaylistScheduler::currentAt(const PlaylistEntry& entry, const QTime& now) {
    if (entry.schedule.isEmpty()) return {};
    QString chosen = entry.schedule.last().wallpaper;
    for (const SchedulePoint& sp : entry.schedule) {
        if (sp.time <= now) chosen = sp.wallpaper;
        else break;
    }
    return chosen;
}

QPair<QTime, QString> PlaylistScheduler::nextAfter(const PlaylistEntry& entry, const QTime& now) {
    if (entry.schedule.isEmpty()) return {};
    for (const SchedulePoint& sp : entry.schedule) {
        if (sp.time > now) return {sp.time, sp.wallpaper};
    }
    return {entry.schedule.first().time, entry.schedule.first().wallpaper};
}

} // namespace lwe
