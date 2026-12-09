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

void draw_desktop_icons() {
    log(LogLevel::INFO, "Desktop icons drawn (stub)");
}

void set_resolution(unsigned width, unsigned height) {
    (void)width; (void)height;
    log(LogLevel::INFO, "Resolution set (stub)");
}

void navigate_launcher(int direction) {
    (void)direction;
    log(LogLevel::INFO, "Launcher navigation (stub)");
}

}
