#include "MprisMonitor.h"

namespace lwe {

MprisMonitor::MprisMonitor(QObject* parent) : QObject(parent) {}

void MprisMonitor::start() { m_running = true; }
void MprisMonitor::stop() { m_running = false; }

MprisMetadata MprisMonitor::parseMetadataMap(const QVariantMap& metadata, const QString& playbackStatus) {
    MprisMetadata out;
    out.title = metadata.value("xesam:title").toString();
    const QVariant artist = metadata.value("xesam:artist");
    if (artist.canConvert<QStringList>()) out.artist = artist.toStringList().join(", ");
    else out.artist = artist.toString();
    out.album = metadata.value("xesam:album").toString();
    out.playbackStatus = playbackStatus;
    return out;
}

} // namespace lwe
