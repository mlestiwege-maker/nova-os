#include "usermode.hpp"
#include "logger.hpp"

namespace nova::usermode {

void initialize() {
    log(LogLevel::INFO, "User-mode subsystem initialized (stub)");
}

void enter_user_mode() {
    log(LogLevel::WARNING, "User mode not implemented yet");
}

}
