#pragma once
#include <QObject>
#include <QLocalSocket>
#include <QProcess>
#include <QString>

namespace lwe {

// Listens to Hyprland's event socket (.socket2.sock) for fullscreen and monitor changes.
// No Hyprland plugin is required.
class HyprlandIpc : public QObject {
    Q_OBJECT
public:
    explicit HyprlandIpc(QObject* parent = nullptr);
    ~HyprlandIpc() override = default;

    static bool isAvailable();
    static QString socketPath();

    void start();
    void stop();
    bool isConnected() const;

signals:
    void fullscreenChanged(bool fullscreen);
    void monitorsChanged();
    void activeWindowChanged(const QString& windowInfo);

private:
    void readEvents();
    void refreshActiveWindow();
    void onActiveWindowFinished(int exitCode, QProcess::ExitStatus status);
    void setFullscreen(bool value);

    QLocalSocket m_socket;
    QProcess m_activeWindowProc;
    QByteArray m_buffer;
    bool m_fullscreen = false;
};

} // namespace lwe
