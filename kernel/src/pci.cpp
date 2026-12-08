#include "pci.hpp"
#include "logger.hpp"

#include <cstdint>

namespace {

void outl(std::uint16_t port, std::uint32_t value) {
    asm volatile("outl %0, %1" : : "a"(value), "Nd"(port));
}

std::uint32_t inl(std::uint16_t port) {
    std::uint32_t value;
    asm volatile("inl %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

}

namespace nova::pci {

std::uint32_t config_address(std::uint8_t bus, std::uint8_t device,
                             std::uint8_t function, std::uint8_t offset) {
    return (1U << 31) | (static_cast<std::uint32_t>(bus) << 16) |
           (static_cast<std::uint32_t>(device) << 11) |
           (static_cast<std::uint32_t>(function) << 8) |
           (offset & 0xFCU);
}

std::uint32_t config_read32(std::uint8_t bus, std::uint8_t device,
                            std::uint8_t function, std::uint8_t offset) {
    outl(0xCF8, config_address(bus, device, function, offset));
    return inl(0xCFC);
}

std::uint16_t config_read16(std::uint8_t bus, std::uint8_t device,
                            std::uint8_t function, std::uint8_t offset) {
    const std::uint32_t value = config_read32(bus, device, function, offset);
    return static_cast<std::uint16_t>((value >> ((offset & 2) * 8)) & 0xFFFFU);
}

void initialize() {
    log(LogLevel::INFO, "PCI enumeration started");
    for (std::uint16_t bus = 0; bus < 256; ++bus) {
        for (std::uint8_t device = 0; device < 32; ++device) {
            const std::uint16_t vendor = config_read16(
                static_cast<std::uint8_t>(bus), device, 0, 0);
            if (vendor == 0xFFFF) continue;
            const std::uint16_t device_id = config_read16(
                static_cast<std::uint8_t>(bus), device, 0, 2);
            (void)device_id;
        }
    }
    log(LogLevel::INFO, "PCI enumeration complete");
}

}
