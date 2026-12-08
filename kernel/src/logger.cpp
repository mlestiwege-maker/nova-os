
#include "logger.hpp"

namespace nova {

namespace {
    LogSink active_sink = nullptr;
}

void set_log_sink(LogSink sink) {
    active_sink = sink;
}

void log(LogLevel level, const char *message) {
    if (active_sink != nullptr && message != nullptr) {
        active_sink(level, message);
    }
}

}
