#include "graphics.hpp"
#include "logger.hpp"

namespace {

limine_framebuffer *fb = nullptr;

}

namespace nova::graphics {

void initialize() {
    log(LogLevel::INFO, "Graphics subsystem initialized");
}

void set_framebuffer(limine_framebuffer *framebuffer) {
    fb = framebuffer;
}

void draw_pixel(int x, int y, unsigned color) {
    if (fb == nullptr) return;
    if (x < 0 || y < 0 || static_cast<std::size_t>(x) >= fb->width ||
        static_cast<std::size_t>(y) >= fb->height) return;
    auto *pixels = static_cast<volatile std::uint32_t *>(fb->address);
    const std::size_t stride = fb->pitch / 4;
    pixels[static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x)] = color;
}

}
