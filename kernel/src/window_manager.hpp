#ifndef NOVA_WINDOW_MANAGER_HPP
#define NOVA_WINDOW_MANAGER_HPP

#include <cstdint>

namespace nova::window_manager {

void initialize();
void create_window(const char *title, std::size_t width, std::size_t height);
void focus_window(std::size_t id);
void close_window(std::size_t id);
void minimize_window(std::size_t id);
void maximize_window(std::size_t id);
void move_window(std::size_t id, int x, int y);
void resize_window(std::size_t id, std::size_t width, std::size_t height);

}

#endif
