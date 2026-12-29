#include "backend/WallpaperProcess.h"
#include "core/Logger.h"
#include <signal.h>
#include <sys/types.h>
#include <unistd.h>

namespace lwe {

WallpaperProcess::WallpaperProcess(EngineBackend backend, QObject* parent)
    : QObject(parent), m_backend(std::move(backend)) {
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::started, this, [this]() {
        m_paused = false;
        m_expectedStop = false;
        m_ownsProcess = true;
        m_externalActive = false;
        Logger::info("engine", "engine process started pid=" + QString::number(m_process.processId()));
        emit started();
    });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus) {
                m_paused = false;
                m_ownsProcess = false;
                m_externalActive = false;
                Logger::info("engine", "engine process exited code=" + QString::number(code));
                emit stopped(code);
            });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        m_lastError = QStringLiteral("engine process error: %1").arg(static_cast<int>(e));
        Logger::error("engine", m_lastError + " (" + m_process.errorString() + ")");
        emit errorOccurred(m_lastError);
    });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, [this]() {
        while (m_process.canReadLine()) {
            const QString line = QString::fromUtf8(m_process.readLine()).trimmed();
            if (!line.isEmpty()) emit outputLine(line);
        }
    });
}

bool WallpaperProcess::apply(const LaunchOptions& opt, QString* error) {
    QString reason;
    if (!m_backend.isAvailable(&reason)) {
        m_lastError = reason;
        if (error) *error = reason;
        Logger::error("engine", reason);
        return false;
    }
    if (opt.wallpaperPath.isEmpty()) {
        m_lastError = "wallpaper path is empty";
        if (error) *error = m_lastError;
        return false;
    }

    // Try handoff to an existing instance for the same output/layer.
    const QString key = m_backend.controlKeyFor(opt);
    m_lastControlKey = key;
    m_lastWasNative = m_backend.isNative();
    QString handoffError;
    if (ControlClient::tryHandoff(key, m_backend.toSwitchRequest(opt), &handoffError)) {
        Logger::info("engine", "handoff accepted by running instance key=" + key);
        // If we own the target process, the started/finished signals keep the
        // ownership flags correct; external targets are tracked separately.
        if (!ownsProcess()) m_externalActive = true;
        if (error) error->clear();
        return true;
    }
    Logger::info("engine", "no live handoff target (key=" + key + "): " + handoffError + "; starting new process");

    if (m_process.state() != QProcess::NotRunning) {
        Logger::info("engine", "stopping previous managed process before starting new one");
        stop();
    }

    const QStringList args = m_backend.buildArgs(opt);
    m_expectedStop = false;
    m_externalActive = false;
    Logger::info("engine", "starting: " + m_backend.binary() + " " + args.join(' '));
    m_process.setProgram(m_backend.binary());
    m_process.setArguments(args);
    m_process.start();
    if (!m_process.waitForStarted(3000)) {
        m_ownsProcess = false;
        m_lastError = "failed to start engine: " + m_process.errorString();
        if (error) *error = m_lastError;
        Logger::error("engine", m_lastError);
        return false;
    }
    m_ownsProcess = true;
    if (error) error->clear();
    return true;
}

void WallpaperProcess::stop() {
    m_externalActive = false;
    if (m_process.state() == QProcess::NotRunning) {
        m_paused = false;
        m_ownsProcess = false;
        return;
    }
    if (m_paused) setPaused(false);
    m_expectedStop = true;
    m_process.terminate();
    if (!m_process.waitForFinished(2000)) {
        Logger::warn("engine", "engine did not exit after terminate; killing");
        m_process.kill();
        m_process.waitForFinished(2000);
    }
    m_paused = false;
    m_ownsProcess = false;
}

bool WallpaperProcess::setPaused(bool paused) {
    if (paused == m_paused) return true;
    if (!ownsProcess()) {
        Logger::warn("engine", "cannot pause an external engine instance (handoff); restart it managed to enable pause");
        return false;
    }

    if (m_lastWasNative && !m_lastControlKey.isEmpty()) {
        const QJsonObject cmd{{"cmd", paused ? "pause" : "play"}};
        if (ControlClient::sendCommand(m_lastControlKey, cmd, nullptr, 1500)) {
            m_paused = paused;
            Logger::info("engine", QString("engine key=%1 %2 via socket").arg(m_lastControlKey, paused ? "paused" : "resumed"));
            return true;
        }
        Logger::warn("engine", "native pause command failed; falling back to SIGSTOP/SIGCONT");
    }

    const qint64 pid = m_process.processId();
    if (pid <= 0) return false;
    if (::kill(static_cast<pid_t>(pid), paused ? SIGSTOP : SIGCONT) != 0) {
        Logger::error("engine", QString("kill(%1, %2) failed").arg(pid).arg(paused ? "SIGSTOP" : "SIGCONT"));
        return false;
    }
    m_paused = paused;
    Logger::info("engine", QString("engine pid=%1 %2").arg(pid).arg(paused ? "paused" : "resumed"));
    return true;
}

bool WallpaperProcess::isRunning() const {
    return m_process.state() != QProcess::NotRunning;
}

bool WallpaperProcess::isActive() const {
    return ownsProcess() || m_externalActive;
}

} // namespace lwe
