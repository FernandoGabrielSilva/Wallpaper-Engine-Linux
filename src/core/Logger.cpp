#include "core/Logger.h"
#include <QDateTime>
#include <QTextStream>

namespace lwe {

LogLevel Logger::s_level = LogLevel::Info;

static const char* levelName(LogLevel level) {
    switch (level) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warn: return "WARN";
    case LogLevel::Error: return "ERROR";
    }
    return "INFO";
}

void Logger::setLevel(LogLevel level) { s_level = level; }
LogLevel Logger::level() { return s_level; }

void Logger::log(LogLevel level, const QString& tag, const QString& message) {
    if (static_cast<int>(level) < static_cast<int>(s_level)) return;
    const QString ts = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    QTextStream err(stderr);
    err << ts << " [" << levelName(level) << "] [" << tag << "] " << message << '\n';
    err.flush();
}

void Logger::debug(const QString& tag, const QString& message) { log(LogLevel::Debug, tag, message); }
void Logger::info(const QString& tag, const QString& message) { log(LogLevel::Info, tag, message); }
void Logger::warn(const QString& tag, const QString& message) { log(LogLevel::Warn, tag, message); }
void Logger::error(const QString& tag, const QString& message) { log(LogLevel::Error, tag, message); }

} // namespace lwe
