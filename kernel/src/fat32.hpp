#ifndef NOVA_FAT32_HPP
#define NOVA_FAT32_HPP

#include <cstddef>
#include <cstdint>

namespace nova::fat32 {

struct FileInfo {
    char name[256];
    std::uint32_t first_cluster;
    std::uint32_t size;
    bool directory;
};

using EntryVisitor = void (*)(const FileInfo *entry);

bool mount(unsigned device_index);
bool is_mounted();
bool list_directory(const char *path, EntryVisitor visitor);
bool find_file(const char *path, FileInfo *info);
bool read_file_chunk(const FileInfo *info, std::uint32_t offset,
                     void *buffer, std::size_t capacity,
                     std::size_t *bytes_read);
bool write_file_exact(const FileInfo *info, const void *contents,
                      std::size_t length);

}

#endif
