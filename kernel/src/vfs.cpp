#include "vfs.hpp"
#include "logger.hpp"

namespace nova::vfs {

void initialize() {
    log(LogLevel::INFO, "VFS initialized");
}

bool create_file(const char *name) {
    (void)name;
    log(LogLevel::INFO, "VFS create_file (stub)");
    return true;
}

bool read_file(const char *name, void *buffer, std::size_t size) {
    (void)name;
    (void)buffer;
    (void)size;
    log(LogLevel::INFO, "VFS read_file (stub)");
    return false;
}

void list_files() {
    log(LogLevel::INFO, "VFS list_files (stub)");
}

}
