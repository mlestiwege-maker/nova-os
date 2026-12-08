#include "elf.hpp"
#include "logger.hpp"

namespace nova::elf {

bool load_executable(const void *image, std::size_t size) {
    (void)image;
    (void)size;
    log(LogLevel::WARNING, "ELF loader stub");
    return false;
}

}
