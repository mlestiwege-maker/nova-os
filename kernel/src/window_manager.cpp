#include "window_manager.hpp"
#include "logger.hpp"

namespace nova::window_manager {

void initialize() {
    log(LogLevel::INFO, "Window manager initialized");
}

void create_window(const char *title, std::size_t width, std::size_t height) {
    (void)title;
    (void)width;
    (void)height;
    log(LogLevel::INFO, "Window created (stub)");
}

void focus_window(std::size_t id) {
    (void)id;
    log(LogLevel::INFO, "Window focused (stub)");
}

void close_window(std::size_t id) {
    (void)id;
    log(LogLevel::INFO, "Window closed (stub)");
}

}
