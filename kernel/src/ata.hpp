#ifndef NOVA_ATA_HPP
#define NOVA_ATA_HPP

#include <cstdint>

namespace nova::ata {

struct DeviceInfo {
    bool present;
    std::uint64_t sector_count;
    char model[41];
};

void initialize();
bool device_info(unsigned index, DeviceInfo *info);
bool read_sector(unsigned index, std::uint64_t lba, void *buffer);
bool write_sector(unsigned index, std::uint64_t lba, const void *buffer);
bool flush(unsigned index);

}

#endif
