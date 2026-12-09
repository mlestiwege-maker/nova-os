#include <cstddef>
#include "app_manager.hpp"
#include "logger.hpp"

namespace {

struct App {
    char name[32];
    bool used;
};

App apps[8]{};

}

namespace nova::app_manager {

void initialize() {
    log(LogLevel::INFO, "Application manager initialized");
}

void launch_app(const char *name) {
    for (std::size_t i = 0; i < 8; ++i) {
        if (!apps[i].used) {
            for (std::size_t j = 0; j < 31 && name[j] != '\0'; ++j) apps[i].name[j] = name[j];
            apps[i].name[31] = '\0';
            apps[i].used = true;
            log(LogLevel::INFO, "App launched");
            return;
        }
    }
    log(LogLevel::WARNING, "No free app slot");
}

}
