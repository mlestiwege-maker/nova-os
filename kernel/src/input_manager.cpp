#include <cstddef>
#include "input_manager.hpp"
#include "logger.hpp"

namespace {

struct Event {
    int type;
    bool used;
};

Event events[64]{};

}

namespace nova::input_manager {

void initialize() {
    log(LogLevel::INFO, "Input manager initialized");
}

void handle_event(int type) {
    for (std::size_t i = 0; i < 64; ++i) {
        if (!events[i].used) {
            events[i].type = type;
            events[i].used = true;
            log(LogLevel::INFO, "Input event queued");
            return;
        }
    }
    log(LogLevel::WARNING, "Input queue full");
}

}
