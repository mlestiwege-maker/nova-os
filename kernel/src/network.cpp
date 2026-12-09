#include "network.hpp"
#include "pci.hpp"
#include "logger.hpp"

namespace nova::network {

void initialize() {
    log(LogLevel::INFO, "Network subsystem initialized");
}

void send_packet(const void *data, std::size_t size) {
    (void)data;
    (void)size;
    log(LogLevel::INFO, "Network send_packet (stub)");
}

void detect_devices() {
    nova::pci::initialize();
    log(LogLevel::INFO, "Network devices detected (stub)");
}

}
