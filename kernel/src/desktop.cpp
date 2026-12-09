#include "desktop.hpp"
#include "graphics.hpp"
#include "logger.hpp"

namespace nova::desktop {

void initialize() {
    log(LogLevel::INFO, "Desktop subsystem initialized");
}

void render() {
    for (int y = 0; y < 100; ++y) {
        for (int x = 0; x < 100; ++x) {
            nova::graphics::draw_pixel(x, y, 0x00336699);
        }
    }
    log(LogLevel::INFO, "Desktop rendered");
}

}
