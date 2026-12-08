#include "ata.hpp"

#include <cstddef>
#include <cstdint>

namespace {

constexpr std::uint16_t data_port = 0x1F0;
constexpr std::uint16_t error_port = 0x1F1;
constexpr std::uint16_t sector_count_port = 0x1F2;
constexpr std::uint16_t lba_low_port = 0x1F3;
constexpr std::uint16_t lba_mid_port = 0x1F4;
constexpr std::uint16_t lba_high_port = 0x1F5;
constexpr std::uint16_t drive_port = 0x1F6;
constexpr std::uint16_t status_port = 0x1F7;
constexpr std::uint16_t alternate_status_port = 0x3F6;
constexpr std::uint8_t status_error = 0x01;
constexpr std::uint8_t status_device_fault = 0x20;
constexpr std::uint8_t status_drq = 0x08;
constexpr std::uint8_t status_busy = 0x80;
constexpr std::uint64_t lba28_limit = 1ULL << 28;
constexpr std::size_t poll_limit = 1000000;

nova::ata::DeviceInfo devices[2]{};

std::uint8_t inb(std::uint16_t port) {
    std::uint8_t value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

std::uint16_t inw(std::uint16_t port) {
    std::uint16_t value;
    asm volatile("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

void outw(std::uint16_t port, std::uint16_t value) {
    asm volatile("outw %0, %1" : : "a"(value), "Nd"(port));
}

void outb(std::uint16_t port, std::uint8_t value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

void delay_400ns() {
    for (unsigned i = 0; i < 4; ++i) (void)inb(alternate_status_port);
}

bool wait_not_busy(std::uint8_t *result) {
    for (std::size_t i = 0; i < poll_limit; ++i) {
        const std::uint8_t status = inb(status_port);
        if (status == 0 || status == 0xFF) return false;
        if ((status & status_busy) == 0) {
            if (result != nullptr) *result = status;
            return true;
        }
    }
    return false;
}

bool wait_data_ready() {
    for (std::size_t i = 0; i < poll_limit; ++i) {
        const std::uint8_t status = inb(status_port);
        if (status == 0 || status == 0xFF ||
            (status & (status_error | status_device_fault)) != 0) return false;
        if ((status & status_busy) == 0 && (status & status_drq) != 0) return true;
    }
    return false;
}

bool identify(unsigned index, nova::ata::DeviceInfo *info) {
    outb(drive_port, static_cast<std::uint8_t>(0xA0 | (index << 4)));
    delay_400ns();
    outb(sector_count_port, 0);
    outb(lba_low_port, 0);
    outb(lba_mid_port, 0);
    outb(lba_high_port, 0);
    outb(status_port, 0xEC); // ATA IDENTIFY DEVICE.

    std::uint8_t status = inb(status_port);
    if (status == 0 || status == 0xFF || !wait_not_busy(&status)) return false;
    if (inb(lba_mid_port) != 0 || inb(lba_high_port) != 0 ||
        (status & (status_error | status_device_fault)) != 0 || !wait_data_ready()) {
        return false; // ATAPI devices need IDENTIFY PACKET and are skipped here.
    }

    std::uint16_t words[256];
    for (std::size_t i = 0; i < 256; ++i) words[i] = inw(data_port);
    info->sector_count = static_cast<std::uint64_t>(words[60]) |
                         (static_cast<std::uint64_t>(words[61]) << 16);
    if (info->sector_count == 0) return false;
    for (std::size_t i = 0; i < 20; ++i) {
        const std::uint16_t word = words[27 + i];
        info->model[i * 2] = static_cast<char>(word >> 8);
        info->model[i * 2 + 1] = static_cast<char>(word & 0xFF);
    }
    info->model[40] = '\0';
    std::size_t end = 40;
    while (end != 0 && (info->model[end - 1] == ' ' || info->model[end - 1] == '\0')) {
        info->model[--end] = '\0';
    }
    info->present = true;
    return true;
}

}

namespace nova::ata {

void initialize() {
    devices[0] = {};
    devices[1] = {};
    for (unsigned index = 0; index < 2; ++index) (void)identify(index, &devices[index]);
}

bool device_info(unsigned index, DeviceInfo *info) {
    if (index >= 2 || info == nullptr || !devices[index].present) return false;
    *info = devices[index];
    return true;
}

bool read_sector(unsigned index, std::uint64_t lba, void *buffer) {
    if (index >= 2 || !devices[index].present || buffer == nullptr ||
        lba >= devices[index].sector_count || lba >= lba28_limit) return false;
    outb(drive_port, static_cast<std::uint8_t>(0xE0 | (index << 4) | ((lba >> 24) & 0x0F)));
    delay_400ns();
    outb(error_port, 0);
    outb(sector_count_port, 1);
    outb(lba_low_port, static_cast<std::uint8_t>(lba));
    outb(lba_mid_port, static_cast<std::uint8_t>(lba >> 8));
    outb(lba_high_port, static_cast<std::uint8_t>(lba >> 16));
    outb(status_port, 0x20); // READ SECTORS.
    if (!wait_data_ready()) return false;
    auto *words = static_cast<std::uint16_t *>(buffer);
    for (std::size_t i = 0; i < 256; ++i) words[i] = inw(data_port);
    delay_400ns();
    std::uint8_t status;
    return wait_not_busy(&status) &&
           (status & (status_error | status_device_fault)) == 0;
}

bool write_sector(unsigned index, std::uint64_t lba, const void *buffer) {
    if (index >= 2 || !devices[index].present || buffer == nullptr ||
        lba >= devices[index].sector_count || lba >= lba28_limit) return false;
    outb(drive_port, static_cast<std::uint8_t>(0xE0 | (index << 4) | ((lba >> 24) & 0x0F)));
    delay_400ns();
    outb(error_port, 0);
    outb(sector_count_port, 1);
    outb(lba_low_port, static_cast<std::uint8_t>(lba));
    outb(lba_mid_port, static_cast<std::uint8_t>(lba >> 8));
    outb(lba_high_port, static_cast<std::uint8_t>(lba >> 16));
    outb(status_port, 0x30); // WRITE SECTORS.
    if (!wait_data_ready()) return false;
    const auto *words = static_cast<const std::uint16_t *>(buffer);
    for (std::size_t i = 0; i < 256; ++i) outw(data_port, words[i]);
    delay_400ns();
    std::uint8_t status;
    return wait_not_busy(&status) &&
           (status & (status_error | status_device_fault)) == 0;
}

bool flush(unsigned index) {
    if (index >= 2 || !devices[index].present) return false;
    outb(drive_port, static_cast<std::uint8_t>(0xE0 | (index << 4)));
    delay_400ns();
    outb(status_port, 0xE7); // FLUSH CACHE.
    std::uint8_t status;
    return wait_not_busy(&status) &&
           (status & (status_error | status_device_fault)) == 0;
}

}
