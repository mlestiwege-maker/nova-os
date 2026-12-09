#include "compositor.hpp"
#include "desktop.hpp"
#include "window_manager.hpp"
#include "logger.hpp"

namespace nova::compositor {

void initialize() {
    log(LogLevel::INFO, "Compositor initialized");
}

void compose() {
    nova::desktop::render();
    nova::window_manager::render_windows();
    log(LogLevel::INFO, "Compositor compose");
}

void enable_double_buffer() {
    log(LogLevel::INFO, "Double buffering enabled (stub)");
}

}
