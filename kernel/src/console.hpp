#ifndef NOVA_CONSOLE_HPP
#define NOVA_CONSOLE_HPP

#include <cstddef>
#include <cstdint>

namespace nova::console {

using InputSink = void (*)(const char *line, std::size_t cursor);
using PromptSink = void (*)(const char *path);
using KeySink = bool (*)(char key);
using MouseSink = void (*)(std::int16_t dx, std::int16_t dy,
                           std::uint8_t buttons);
using RefreshSink = void (*)();
using ClearSink = void (*)();

void set_input_sink(InputSink sink);
void set_prompt_sink(PromptSink sink);
void set_key_sink(KeySink sink);
void set_mouse_sink(MouseSink sink);
void set_refresh_sink(RefreshSink sink);
void set_clear_sink(ClearSink sink);
void task();

}

#endif
