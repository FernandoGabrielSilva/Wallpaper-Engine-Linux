#pragma once
#include "backend/EngineBackend.h"
#include <QObject>
#include <QProcess>

namespace lwe {

class WallpaperProcess : public QObject {
    Q_OBJECT
public:
    explicit WallpaperProcess(EngineBackend backend, QObject* parent = nullptr);
    void setBackend(EngineBackend backend) { m_backend = std::move(backend); }

    // Applies wallpaper: handoff to running instance when possible, otherwise starts a new process.
    bool apply(const LaunchOptions& opt, QString* error = nullptr);
    void stop();

    // Freezes/resumes the managed engine process (SIGSTOP/SIGCONT).
    // External instances reached via handoff cannot be paused by the daemon.
    bool setPaused(bool paused);
    bool isPaused() const { return m_paused; }
    bool wasExpectedStop() const { return m_expectedStop; }
    bool isRunning() const;
    // True when this object spawned the process (pausable via SIGSTOP/SIGCONT).
    bool ownsProcess() const { return m_ownsProcess && m_process.state() != QProcess::NotRunning; }
    // True when a wallpaper is active, either in a process we spawned or in an
    // external instance that accepted a handoff for this slot.
    bool isActive() const;
    QString lastError() const { return m_lastError; }

signals:
    void started();
    void stopped(int exitCode);
    void errorOccurred(const QString& message);
    void outputLine(const QString& line);

private:
    EngineBackend m_backend;
    QProcess m_process;
    QString m_lastError;
    QString m_lastControlKey;
    bool m_lastWasNative = false;
    bool m_paused = false;
    bool m_expectedStop = false;
    bool m_ownsProcess = false;
    bool m_externalActive = false;
};

} // namespace lwe
