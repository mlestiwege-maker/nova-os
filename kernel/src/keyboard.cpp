#include "keyboard.hpp"

#include <cstddef>

namespace {

constexpr std::size_t queue_size = 128;
constexpr std::size_t queue_mask = queue_size - 1;
volatile std::uint8_t queue[queue_size]{};
volatile std::uint8_t head = 0;
volatile std::uint8_t tail = 0;

}

namespace nova::keyboard {

void enqueue_scancode(std::uint8_t scancode) {
    const std::uint8_t next = static_cast<std::uint8_t>((head + 1) & queue_mask);
    if (next == tail) {
        tail = static_cast<std::uint8_t>((tail + 1) & queue_mask);
    }
    queue[head] = scancode;
    head = next;
}

bool read_scancode(std::uint8_t *scancode) {
    if (scancode == nullptr || tail == head) return false;
    *scancode = queue[tail];
    tail = static_cast<std::uint8_t>((tail + 1) & queue_mask);
    return true;
}

}
