#ifndef NOVA_WINDOW_MANAGER_HPP
#define NOVA_WINDOW_MANAGER_HPP

#include <cstdint>

namespace nova::window_manager {

enum class WindowState { Normal, Minimized, Maximized, Closed };

struct Window {
    int id;
    int x;
    int y;
    int width;
    int height;
    WindowState state;
    bool focused;
    bool visible;
    bool draggable;
    bool resizable;
    const char *title;
};

void initialize();
int create_window(const char *title, int x, int y, int width, int height);
void close_window(int id);
void minimize_window(int id);
void maximize_window(int id);
void restore_window(int id);
void focus_window(int id);
void move_window(int id, int x, int y);
void resize_window(int id, int width, int height);
void render_windows();

}

#endif
