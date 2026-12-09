#ifndef NOVA_VFS_HPP
#define NOVA_VFS_HPP

#include <cstdint>

namespace nova::vfs {

void initialize();
bool create_file(const char *name);
bool read_file(const char *name, void *buffer, std::size_t size);
void list_files();
void mount(const char *device);
bool read_sector(unsigned index, unsigned lba, void *buffer);
bool write_sector(unsigned index, unsigned lba, const void *buffer);

}

#endif
