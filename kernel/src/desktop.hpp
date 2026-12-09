#ifndef NOVA_DESKTOP_HPP
#define NOVA_DESKTOP_HPP

namespace nova::desktop {

void initialize();
void render();
void show_context_menu(int x, int y);
void draw_taskbar();
void draw_desktop_icons();
void set_resolution(unsigned width, unsigned height);
void navigate_launcher(int direction);

}

#endif
