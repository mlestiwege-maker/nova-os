#include "ext2.hpp"
#include "ata.hpp"
#include "logger.hpp"

namespace nova::ext2 {

void initialize() {
    log(LogLevel::INFO, "EXT2 filesystem initialized");
}

bool read_sector(unsigned index, unsigned lba, void *buffer) {
    return nova::ata::read_sector(index, lba, buffer);
}

}
