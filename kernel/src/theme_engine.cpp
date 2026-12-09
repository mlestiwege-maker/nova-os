#include "theme_engine.hpp"
#include "logger.hpp"

namespace nova::theme_engine {

void initialize() {
    log(LogLevel::INFO, "Theme engine initialized (stub)");
}

void apply_theme(const char *name) {
    (void)name;
    log(LogLevel::INFO, "Theme applied (stub)");
}

}
