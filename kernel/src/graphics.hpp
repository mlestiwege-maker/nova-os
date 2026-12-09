#ifndef NOVA_GRAPHICS_HPP
#define NOVA_GRAPHICS_HPP

#include <cstdint>
#include <limine.h>

namespace nova::graphics {

void initialize();
void set_framebuffer(limine_framebuffer *fb);
void draw_pixel(int x, int y, unsigned color);

}

#endif
