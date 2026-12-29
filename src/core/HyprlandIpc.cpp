#include "core/HyprlandIpc.h"
#include "core/Logger.h"
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace lwe {

HyprlandIpc::~HyprlandIpc() {
    stop();
}

HyprlandIpc::HyprlandIpc(QObject* parent) : QObject(parent) {
    m_reconnectTimer.setInterval(2000);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &HyprlandIpc::start);
    connect(&m_socket, &QLocalSocket::readyRead, this, &HyprlandIpc::readEvents);
    connect(&m_socket, &QLocalSocket::disconnected, this, &HyprlandIpc::onDisconnected);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [](QLocalSocket::LocalSocketError error) {
        if (error != QLocalSocket::ConnectionRefusedError && error != QLocalSocket::ServerNotFoundError) {
            Logger::warn("hyprland", "event socket error: " + QString::number(static_cast<int>(error)));
        }
    });
    connect(&m_activeWindowProc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, &HyprlandIpc::onActiveWindowFinished);
}

QString HyprlandIpc::socketPath() {
    const QByteArray sig = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.isEmpty()) return {};
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) return {};
    return runtime + "/hypr/" + QString::fromUtf8(sig) + "/.socket2.sock";
}

bool HyprlandIpc::isAvailable() {
    const QString path = socketPath();
    return !path.isEmpty() && QFileInfo::exists(path);
}

void HyprlandIpc::start() {
    m_manualStop = false;
    if (!isAvailable()) {
        if (!m_warnedUnavailable) {
            Logger::info("hyprland", "event socket unavailable; fullscreen pause/autorestore disabled");
            m_warnedUnavailable = true;
        }
        m_reconnectTimer.start();
        return;
    }
    m_warnedUnavailable = false;
    if (m_socket.state() != QLocalSocket::UnconnectedState) return;
    m_socket.connectToServer(socketPath(), QIODevice::ReadOnly);
    if (m_socket.waitForConnected(1000)) {
        m_reconnectTimer.stop();
        Logger::info("hyprland", "connected to event socket");
        refreshActiveWindow();
    } else {
        Logger::warn("hyprland", "could not connect to event socket: " + m_socket.errorString());
        m_reconnectTimer.start();
    }
}

void HyprlandIpc::stop() {
    m_manualStop = true;
    m_reconnectTimer.stop();
    if (m_socket.state() != QLocalSocket::UnconnectedState) m_socket.disconnectFromServer();
    if (m_activeWindowProc.state() != QProcess::NotRunning) {
        m_activeWindowProc.kill();
        m_activeWindowProc.waitForFinished(500);
    }
}

bool HyprlandIpc::isConnected() const {
    return m_socket.state() == QLocalSocket::ConnectedState;
}

void HyprlandIpc::onDisconnected() {
    m_buffer.clear();
    setFullscreen(false);
    if (!m_manualStop) {
        Logger::warn("hyprland", "event socket disconnected; retrying");
        m_reconnectTimer.start();
        emit monitorsChanged();
    }
}

void HyprlandIpc::setFullscreen(bool value, int monitorId, const QString& windowClass) {
    const bool changed = value != m_fullscreen;
    const int previousMonitorId = m_fullscreenMonitorId;
    m_fullscreen = value;
    if (monitorId >= 0) m_fullscreenMonitorId = monitorId;
    if (!windowClass.isEmpty()) m_activeWindowClass = windowClass;
    if (changed) {
        Logger::info("hyprland", value ? "fullscreen active" : "fullscreen inactive");
        emit fullscreenChanged(value);
        emit fullscreenMonitorChanged(m_fullscreenMonitorId, value, m_activeWindowClass);
    } else if (value && monitorId >= 0 && monitorId != previousMonitorId) {
        // Same fullscreen state, but now we know which monitor it belongs to.
        emit fullscreenMonitorChanged(monitorId, true, m_activeWindowClass);
    }
}

void HyprlandIpc::readEvents() {
    m_buffer += m_socket.readAll();
    int idx;
    while ((idx = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(idx);
        m_buffer.remove(0, idx + 1);
        const int sep = line.indexOf(">>");
        if (sep < 0) continue;
        const QString event = QString::fromUtf8(line.left(sep));
        const QString data = QString::fromUtf8(line.mid(sep + 2));
        if (event == QLatin1String("fullscreen")) {
            setFullscreen(data.trimmed() != "0");
            // The socket event does not say which monitor is fullscreen; refine it
            // from the active window (its "monitor" id) asynchronously.
            refreshActiveWindow();
        } else if (event == QLatin1String("activewindow") || event == QLatin1String("activewindowv2")) {
            m_activeWindowClass = data.section(',', 0, 0);
            emit activeWindowChanged(m_activeWindowClass);
            refreshActiveWindow();
        } else if (event == QLatin1String("monitoradded") || event == QLatin1String("monitorremoved")) {
            Logger::info("hyprland", "monitor topology changed: " + event + " " + data);
            emit monitorsChanged();
        }
    }
}

void HyprlandIpc::refreshActiveWindow() {
    if (m_activeWindowProc.state() != QProcess::NotRunning) return;
    m_activeWindowProc.start("hyprctl", {"activewindow", "-j"});
}

void HyprlandIpc::onActiveWindowFinished(int exitCode, QProcess::ExitStatus status) {
    if (exitCode != 0 || status != QProcess::NormalExit) return;
    const auto doc = QJsonDocument::fromJson(m_activeWindowProc.readAllStandardOutput());
    if (!doc.isObject()) return;
    const QJsonObject o = doc.object();
    setFullscreen(o.value("fullscreen").toInt(0) != 0, o.value("monitor").toInt(-1), o.value("class").toString());
}

} // namespace lwe
