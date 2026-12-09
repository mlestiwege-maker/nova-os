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

void show_context_menu(int x, int y) {
    (void)x; (void)y;
    log(LogLevel::INFO, "Context menu shown (stub)");
}

void draw_taskbar() {
    log(LogLevel::INFO, "Taskbar drawn (stub)");
}

}
