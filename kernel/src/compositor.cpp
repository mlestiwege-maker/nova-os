#include "compositor.hpp"
#include "desktop.hpp"
#include "logger.hpp"

namespace nova::compositor {

void initialize() {
    log(LogLevel::INFO, "Compositor initialized");
}

void compose() {
    nova::desktop::render();
    log(LogLevel::INFO, "Compositor compose");
}

}
