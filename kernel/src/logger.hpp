
#pragma once

namespace nova {

enum class LogLevel {
    INFO,
    WARNING,
    ERROR
};

using LogSink = void (*)(LogLevel, const char *);

void set_log_sink(LogSink sink);
void log(LogLevel level, const char *message);

}
