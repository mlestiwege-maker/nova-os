#include "input_manager.hpp"
#include "logger.hpp"

namespace nova::input_manager {

void initialize() {
    log(LogLevel::INFO, "Input manager initialized (stub)");
}

void handle_event(int type) {
    (void)type;
    log(LogLevel::INFO, "Input event handled (stub)");
}

}
