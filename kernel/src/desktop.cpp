#include "desktop.hpp"
#include "graphics.hpp"
#include "logger.hpp"

namespace nova::desktop {

void initialize() {
    log(LogLevel::INFO, "Desktop subsystem initialized");
}

void render() {
    log(LogLevel::INFO, "Desktop rendered");
}

}
