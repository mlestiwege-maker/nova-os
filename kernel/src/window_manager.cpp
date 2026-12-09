#include "window_manager.hpp"
#include "logger.hpp"

#include <cstddef>

namespace {

struct Window {
    char title[32];
    std::size_t width;
    std::size_t height;
    bool used;
    bool focused;
    bool minimized;
    bool maximized;
    int x;
    int y;
};

Window windows[8]{};

}

namespace nova::window_manager {

void initialize() {
    log(LogLevel::INFO, "Window manager initialized");
}

void create_window(const char *title, std::size_t width, std::size_t height) {
    for (std::size_t i = 0; i < 8; ++i) {
        if (!windows[i].used) {
            for (std::size_t j = 0; j < 31 && title[j] != '\0'; ++j) windows[i].title[j] = title[j];
            windows[i].title[31] = '\0';
            windows[i].width = width;
            windows[i].height = height;
            windows[i].used = true;
            windows[i].focused = true;
            windows[i].minimized = false;
            windows[i].maximized = false;
            windows[i].x = 100;
            windows[i].y = 100;
            log(LogLevel::INFO, "Window created");
            return;
        }
    }
    log(LogLevel::WARNING, "No free window slot");
}

void focus_window(std::size_t id) {
    if (id >= 8 || !windows[id].used) return;
    for (std::size_t i = 0; i < 8; ++i) windows[i].focused = false;
    windows[id].focused = true;
    log(LogLevel::INFO, "Window focused");
}

void close_window(std::size_t id) {
    if (id >= 8 || !windows[id].used) return;
    windows[id].used = false;
    log(LogLevel::INFO, "Window closed");
}

void minimize_window(std::size_t id) {
    if (id >= 8 || !windows[id].used) return;
    windows[id].minimized = true;
    windows[id].focused = false;
    log(LogLevel::INFO, "Window minimized");
}

void maximize_window(std::size_t id) {
    if (id >= 8 || !windows[id].used) return;
    windows[id].maximized = !windows[id].maximized;
    log(LogLevel::INFO, "Window maximized toggled");
}

}
