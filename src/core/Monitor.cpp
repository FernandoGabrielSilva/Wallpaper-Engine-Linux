#include "core/Monitor.h"
#include "core/Logger.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace lwe {

QVector<MonitorInfo> MonitorManager::parseHyprland(const QByteArray& json) {
    QVector<MonitorInfo> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    for (const auto& v : doc.array()) {
        const QJsonObject o = v.toObject();
        MonitorInfo m;
        m.id = o.value("id").toInt(-1);
        m.name = o.value("name").toString();
        m.description = o.value("description").toString();
        m.make = o.value("make").toString();
        m.model = o.value("model").toString();
        m.width = o.value("width").toInt();
        m.height = o.value("height").toInt();
        m.refreshRate = o.value("refreshRate").toDouble();
        m.x = o.value("x").toInt();
        m.y = o.value("y").toInt();
        m.primary = o.value("focused").toBool();
        m.enabled = !o.value("disabled").toBool();
        if (!m.name.isEmpty() && m.enabled) out.push_back(m);
    }
    return out;
}

QVector<MonitorInfo> MonitorManager::parseWlrRandr(const QByteArray& json) {
    QVector<MonitorInfo> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    for (const auto& v : doc.array()) {
        const QJsonObject o = v.toObject();
        MonitorInfo m;
        m.name = o.value("name").toString();
        m.make = o.value("make").toString();
        m.model = o.value("model").toString();
        m.description = m.make + " " + m.model;
        m.enabled = o.value("enabled").toBool(true);
        const auto modes = o.value("modes").toArray();
        for (const auto& mv : modes) {
            const QJsonObject mo = mv.toObject();
            if (!mo.value("current").toBool(false)) continue;
            m.width = mo.value("width").toInt();
            m.height = mo.value("height").toInt();
            m.refreshRate = mo.value("refresh").toDouble() / 1000.0; // mHz -> Hz
            break;
        }
        if (!m.name.isEmpty() && m.enabled) out.push_back(m);
    }
    return out;
}

QVector<MonitorInfo> MonitorManager::parseSway(const QByteArray& json) {
    QVector<MonitorInfo> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    for (const auto& v : doc.array()) {
        const QJsonObject o = v.toObject();
        MonitorInfo m;
        m.name = o.value("name").toString();
        m.make = o.value("make").toString();
        m.model = o.value("model").toString();
        m.description = o.value("description").toString();
        m.enabled = o.value("active").toBool(true);
        const QJsonObject mode = o.value("current_mode").toObject();
        m.width = mode.value("width").toInt();
        m.height = mode.value("height").toInt();
        m.refreshRate = mode.value("refresh").toDouble() / 1000.0; // mHz -> Hz
        if (!m.name.isEmpty() && m.enabled) out.push_back(m);
    }
    return out;
}

QVector<MonitorInfo> MonitorManager::parseXrandr(const QByteArray& text) {
    QVector<MonitorInfo> out;
    static const QRegularExpression lineRe(
        R"(^(\S+)\s+(connected|disconnected)(?:\s+(primary))?\s*(?:(\d+)x(\d+)\+(\d+)\+(\d+))?)");
    static const QRegularExpression modeRe(R"(^\s*(\d+)x(\d+)\s+([\d.]+)\*)");
    const QStringList lines = QString::fromUtf8(text).split('\n');
    int current = -1;
    for (const QString& raw : lines) {
        const QString line = raw.trimmed();
        const auto match = lineRe.match(line);
        if (match.hasMatch()) {
            current = -1;
            if (match.captured(2) == "connected") {
                MonitorInfo m;
                m.name = match.captured(1);
                m.enabled = true;
                m.primary = !match.captured(3).isEmpty();
                m.width = match.captured(4).toInt();
                m.height = match.captured(5).toInt();
                m.x = match.captured(6).toInt();
                m.y = match.captured(7).toInt();
                out.push_back(m);
                current = out.size() - 1;
            }
            continue;
        }
        if (current < 0) continue;
        const auto modeMatch = modeRe.match(line);
        if (modeMatch.hasMatch()) {
            out[current].width = modeMatch.captured(1).toInt();
            out[current].height = modeMatch.captured(2).toInt();
            out[current].refreshRate = modeMatch.captured(3).toDouble();
        }
    }
    return out;
}

QVector<MonitorInfo> MonitorManager::detect() {
    const std::pair<const char*, QStringList> commands[] = {
        {"hyprctl", {"monitors", "-j"}},
        {"wlr-randr", {"--json"}},
        {"swaymsg", {"-t", "get_outputs"}},
        {"xrandr", {"--query"}},
    };
    for (const auto& [program, args] : commands) {
        const QString p = QString::fromLatin1(program);
        if (QStandardPaths::findExecutable(p).isEmpty()) continue;
        QProcess proc;
        proc.start(p, args);
        if (!proc.waitForFinished(1500)) {
            Logger::warn("monitor", p + " timed out");
            continue;
        }
        if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) continue;
        const QByteArray out = proc.readAllStandardOutput();
        QVector<MonitorInfo> monitors;
        if (p == "hyprctl") monitors = parseHyprland(out);
        else if (p == "wlr-randr") monitors = parseWlrRandr(out);
        else if (p == "swaymsg") monitors = parseSway(out);
        else if (p == "xrandr") monitors = parseXrandr(out);
        if (!monitors.isEmpty()) {
            Logger::info("monitor", QString("detected %1 monitor(s) via %2").arg(monitors.size()).arg(p));
            return monitors;
        }
    }
    Logger::warn("monitor", "no outputs detected; manual output name or window mode required");
    return {};
}

} // namespace lwe
