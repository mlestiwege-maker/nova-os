#include "network.hpp"
#include "logger.hpp"

namespace nova::network {

void initialize() {
    log(LogLevel::INFO, "Network subsystem initialized (stub)");
}

void send_packet(const void *data, std::size_t size) {
    (void)data;
    (void)size;
    log(LogLevel::INFO, "Network send_packet (stub)");
}

}
