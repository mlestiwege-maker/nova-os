#include "graphics.hpp"
#include "logger.hpp"

namespace nova::graphics {

void initialize() {
    log(LogLevel::INFO, "Graphics subsystem initialized (stub)");
}

void draw_pixel(int x, int y, unsigned color) {
    (void)x; (void)y; (void)color;
    log(LogLevel::INFO, "Draw pixel (stub)");
}

}
