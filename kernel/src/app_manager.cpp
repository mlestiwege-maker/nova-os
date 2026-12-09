#include "app_manager.hpp"
#include "logger.hpp"

namespace nova::app_manager {

void initialize() {
    log(LogLevel::INFO, "Application manager initialized (stub)");
}

void launch_app(const char *name) {
    (void)name;
    log(LogLevel::INFO, "App launched (stub)");
}

}
