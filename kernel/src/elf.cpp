#include "elf.hpp"
#include "logger.hpp"

namespace nova::elf {

bool load_executable(const void *image, std::size_t size) {
    if (image == nullptr || size < 4) return false;
    const unsigned char *bytes = static_cast<const unsigned char *>(image);
    if (bytes[0] != 0x7F || bytes[1] != 'E' || bytes[2] != 'L' || bytes[3] != 'F') {
        log(LogLevel::ERROR, "Invalid ELF magic");
        return false;
    }
    log(LogLevel::INFO, "ELF magic valid (stub loader)");
    return false;
}

}
