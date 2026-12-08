#include "mouse.hpp"

#include <cstddef>
#include <cstdint>

namespace {

constexpr std::uint16_t data_port = 0x60;
constexpr std::uint16_t status_port = 0x64;
constexpr std::size_t poll_limit = 100000;
constexpr std::size_t queue_size = 32;
constexpr std::size_t queue_mask = queue_size - 1;

volatile nova::mouse::Event events[queue_size]{};
volatile std::uint8_t head = 0;
volatile std::uint8_t tail = 0;
std::uint8_t packet[3]{};
std::uint8_t packet_index = 0;
std::uint8_t previous_buttons = 0;

std::uint8_t inb(std::uint16_t port) {
    std::uint8_t value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

void outb(std::uint16_t port, std::uint8_t value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

bool wait_input_empty() {
    for (std::size_t i = 0; i < poll_limit; ++i) {
        if ((inb(status_port) & 0x02) == 0) return true;
    }
    return false;
}

bool wait_output_full() {
    for (std::size_t i = 0; i < poll_limit; ++i) {
        if ((inb(status_port) & 0x01) != 0) return true;
    }
    return false;
}

bool controller_command(std::uint8_t command) {
    if (!wait_input_empty()) return false;
    outb(status_port, command);
    return true;
}

bool send_mouse_byte(std::uint8_t value) {
    if (!controller_command(0xD4) || !wait_input_empty()) return false;
    outb(data_port, value);
    if (!wait_output_full()) return false;
    return inb(data_port) == 0xFA;
}

void enqueue(std::int16_t dx, std::int16_t dy, std::uint8_t buttons) {
    const std::uint8_t next = static_cast<std::uint8_t>((head + 1) & queue_mask);
    if (next == tail) tail = static_cast<std::uint8_t>((tail + 1) & queue_mask);
    events[head].dx = dx;
    events[head].dy = dy;
    events[head].buttons = buttons;
    head = next;
}

}

namespace nova::mouse {

bool initialize() {
    packet_index = 0;
    previous_buttons = 0;
    head = 0;
    tail = 0;

    // Enable the auxiliary port and turn on its interrupt in the 8042.
    if (!controller_command(0xA8) || !controller_command(0x20) ||
        !wait_output_full()) return false;
    std::uint8_t command_byte = inb(data_port);
    command_byte = static_cast<std::uint8_t>((command_byte | 0x02) & ~0x20);
    if (!controller_command(0x60) || !wait_input_empty()) return false;
    outb(data_port, command_byte);

    if (!send_mouse_byte(0xF6) || !send_mouse_byte(0xF4)) return false;
    return true;
}

void handle_irq() {
    const std::uint8_t value = inb(data_port);
    if (packet_index == 0 && (value & 0x08) == 0) return;
    packet[packet_index++] = value;
    if (packet_index != 3) return;
    packet_index = 0;

    const std::uint8_t flags = packet[0];
    if ((flags & 0xC0) != 0) return; // Ignore overflowed motion reports.
    const auto dx = static_cast<std::int16_t>(
        static_cast<std::int8_t>(packet[1]));
    const auto raw_dy = static_cast<std::int16_t>(
        static_cast<std::int8_t>(packet[2]));
    const std::int16_t dy = static_cast<std::int16_t>(-raw_dy);
    const std::uint8_t buttons = flags & 0x07;
    if (dx != 0 || dy != 0 || buttons != previous_buttons) {
        enqueue(dx, dy, buttons);
        previous_buttons = buttons;
    }
}

bool read_event(Event *event) {
    if (event == nullptr || tail == head) return false;
    const volatile Event &queued = events[tail];
    event->dx = queued.dx;
    event->dy = queued.dy;
    event->buttons = queued.buttons;
    tail = static_cast<std::uint8_t>((tail + 1) & queue_mask);
    return true;
}

}
