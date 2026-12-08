#ifndef NOVA_MOUSE_HPP
#define NOVA_MOUSE_HPP

#include <cstdint>

namespace nova::mouse {

struct Event {
    std::int16_t dx;
    std::int16_t dy;
    std::uint8_t buttons;
};

bool initialize();
void handle_irq();
bool read_event(Event *event);

}

#endif
