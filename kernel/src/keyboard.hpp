#ifndef NOVA_KEYBOARD_HPP
#define NOVA_KEYBOARD_HPP

#include <cstdint>

namespace nova::keyboard {

void enqueue_scancode(std::uint8_t scancode);
bool read_scancode(std::uint8_t *scancode);

}

#endif
