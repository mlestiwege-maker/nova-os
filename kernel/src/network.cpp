#include "network.hpp"
#include "pci.hpp"
#include "logger.hpp"

#include <cstddef>

namespace {

struct Packet {
    unsigned char data[64];
    std::size_t length;
    bool used;
};

Packet packets[16]{};

}

namespace nova::network {

void initialize() {
    log(LogLevel::INFO, "Network subsystem initialized");
}

void send_packet(const void *data, std::size_t size) {
    if (data == nullptr || size == 0 || size > 64) return;
    for (std::size_t i = 0; i < 16; ++i) {
        if (!packets[i].used) {
            const unsigned char *bytes = static_cast<const unsigned char *>(data);
            for (std::size_t j = 0; j < size; ++j) packets[i].data[j] = bytes[j];
            packets[i].length = size;
            packets[i].used = true;
            log(LogLevel::INFO, "Packet queued");
            return;
        }
    }
    log(LogLevel::WARNING, "Packet queue full");
}

void detect_devices() {
    nova::pci::initialize();
    log(LogLevel::INFO, "Network devices detected (stub)");
}

}
