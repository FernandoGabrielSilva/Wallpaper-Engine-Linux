#pragma once
#include <QString>

namespace lwe {

enum class LogLevel { Debug, Info, Warn, Error };

class Logger {
public:
    static void setLevel(LogLevel level);
    static LogLevel level();
    static void log(LogLevel level, const QString& tag, const QString& message);

    static void debug(const QString& tag, const QString& message);
    static void info(const QString& tag, const QString& message);
    static void warn(const QString& tag, const QString& message);
    static void error(const QString& tag, const QString& message);

private:
    static LogLevel s_level;
};

} // namespace lwe
