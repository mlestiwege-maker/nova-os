#include "window_manager.hpp"
#include "graphics.hpp"
#include "logger.hpp"

#include <cstddef>

namespace {

struct Slot {
    nova::window_manager::Window window;
    bool used;
};

Slot slots[8]{};

}

namespace nova::window_manager {

void initialize() {
    log(LogLevel::INFO, "Window manager initialized");
    create_window("NOVA Window", 200, 150, 300, 200);
}

int create_window(const char *title, int x, int y, int width, int height) {
    for (std::size_t i = 0; i < 8; ++i) {
        if (!slots[i].used) {
            slots[i].used = true;
            slots[i].window.id = static_cast<int>(i);
            slots[i].window.x = x;
            slots[i].window.y = y;
            slots[i].window.width = width;
            slots[i].window.height = height;
            slots[i].window.state = WindowState::Normal;
            slots[i].window.focused = true;
            slots[i].window.visible = true;
            slots[i].window.draggable = true;
            slots[i].window.resizable = true;
            slots[i].window.title = title;
            log(LogLevel::INFO, "Window created");
            return static_cast<int>(i);
        }
    }
    log(LogLevel::WARNING, "No free window slot");
    return -1;
}

void close_window(int id) {
    if (id < 0 || id >= 8 || !slots[id].used) return;
    slots[id].used = false;
    slots[id].window.state = WindowState::Closed;
    log(LogLevel::INFO, "Window closed");
}

void minimize_window(int id) {
    if (id < 0 || id >= 8 || !slots[id].used) return;
    slots[id].window.state = WindowState::Minimized;
    slots[id].window.visible = false;
    log(LogLevel::INFO, "Window minimized");
}

void maximize_window(int id) {
    if (id < 0 || id >= 8 || !slots[id].used) return;
    slots[id].window.state = WindowState::Maximized;
    log(LogLevel::INFO, "Window maximized");
}

void restore_window(int id) {
    if (id < 0 || id >= 8 || !slots[id].used) return;
    slots[id].window.state = WindowState::Normal;
    slots[id].window.visible = true;
    log(LogLevel::INFO, "Window restored");
}

void focus_window(int id) {
    if (id < 0 || id >= 8 || !slots[id].used) return;
    for (std::size_t i = 0; i < 8; ++i) slots[i].window.focused = false;
    slots[id].window.focused = true;
    log(LogLevel::INFO, "Window focused");
}

void move_window(int id, int x, int y) {
    if (id < 0 || id >= 8 || !slots[id].used) return;
    slots[id].window.x = x;
    slots[id].window.y = y;
    log(LogLevel::INFO, "Window moved");
}

void resize_window(int id, int width, int height) {
    if (id < 0 || id >= 8 || !slots[id].used) return;
    slots[id].window.width = width;
    slots[id].window.height = height;
    log(LogLevel::INFO, "Window resized");
}

void render_windows() {
    for (std::size_t i = 0; i < 8; ++i) {
        if (!slots[i].used || !slots[i].window.visible) continue;
        for (int y = 0; y < 20; ++y) {
            for (int x = 0; x < (int)slots[i].window.width; ++x) {
                nova::graphics::draw_pixel(slots[i].window.x + x, slots[i].window.y + y, 0x00FF0000);
            }
        }
    }
    log(LogLevel::INFO, "Windows rendered");
}

}
