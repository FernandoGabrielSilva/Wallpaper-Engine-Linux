#pragma once
#include <QObject>
#include <QLocalSocket>
#include <QProcess>
#include <QString>
#include <QTimer>

namespace lwe {

// Listens to Hyprland's event socket (.socket2.sock) for fullscreen and monitor changes.
// No Hyprland plugin is required. Reconnects automatically after compositor restarts.
class HyprlandIpc : public QObject {
    Q_OBJECT
public:
    explicit HyprlandIpc(QObject* parent = nullptr);
    ~HyprlandIpc() override;

    static bool isAvailable();
    static QString socketPath();

    void start();
    void stop();
    bool isConnected() const;

signals:
    void fullscreenChanged(bool fullscreen);
    // monitorId is the Hyprland monitor id of the fullscreen window, or -1 when unknown.
    // windowClass is the active window class when known (may be empty).
    void fullscreenMonitorChanged(int monitorId, bool fullscreen, const QString& windowClass);
    void monitorsChanged();
    void activeWindowChanged(const QString& windowInfo);

private:
    void readEvents();
    void onDisconnected();
    void refreshActiveWindow();
    void onActiveWindowFinished(int exitCode, QProcess::ExitStatus status);
    void setFullscreen(bool value, int monitorId = -1, const QString& windowClass = {});

    QLocalSocket m_socket;
    QProcess m_activeWindowProc;
    QTimer m_reconnectTimer;
    QByteArray m_buffer;
    bool m_fullscreen = false;
    int m_fullscreenMonitorId = -1;
    QString m_activeWindowClass;
    bool m_manualStop = false;
    bool m_warnedUnavailable = false;
};

} // namespace lwe
