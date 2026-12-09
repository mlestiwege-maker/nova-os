#include "vfs.hpp"
#include "ata.hpp"
#include "logger.hpp"



namespace {

struct File {
    char name[32];
    bool used;
};

File files[16]{};

}

namespace nova::vfs {

void initialize() {
    log(LogLevel::INFO, "VFS initialized");
}

bool create_file(const char *name) {
    if (name == nullptr) return false;
    for (std::size_t i = 0; i < 16; ++i) {
        if (!files[i].used) {
            for (std::size_t j = 0; j < 31 && name[j] != '\0'; ++j) files[i].name[j] = name[j];
            files[i].name[31] = '\0';
            files[i].used = true;
            log(LogLevel::INFO, "VFS file created");
            return true;
        }
    }
    return false;
}

bool read_file(const char *name, void *buffer, std::size_t size) {
    (void)name; (void)buffer; (void)size;
    log(LogLevel::INFO, "VFS read_file (stub)");
    return false;
}

void list_files() {
    log(LogLevel::INFO, "VFS files:");
    for (std::size_t i = 0; i < 16; ++i) {
        if (files[i].used) log(LogLevel::INFO, files[i].name);
    }
}

}
