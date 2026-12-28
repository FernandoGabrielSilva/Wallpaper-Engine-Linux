#pragma once
#include <QString>
#include <QVector>

namespace lwe {

struct MonitorInfo {
    int id = -1;         // Hyprland monitor id (-1 when the compositor does not provide one)
    QString name;        // e.g. HDMI-A-1 / DP-1 (matches engine -r)
    QString description;
    QString make;
    QString model;
    int width = 0;
    int height = 0;
    double refreshRate = 0.0;
    int x = 0;
    int y = 0;
    bool primary = false;
    bool enabled = true;
};

class MonitorManager {
public:
    // Detects connected outputs. Tries Hyprland, wlr-randr, swaymsg, then xrandr.
    static QVector<MonitorInfo> detect();

    // Pure parsers (testable without a compositor).
    static QVector<MonitorInfo> parseHyprland(const QByteArray& json);
    static QVector<MonitorInfo> parseWlrRandr(const QByteArray& json);
    static QVector<MonitorInfo> parseSway(const QByteArray& json);
    static QVector<MonitorInfo> parseXrandr(const QByteArray& text);
};

} // namespace lwe
