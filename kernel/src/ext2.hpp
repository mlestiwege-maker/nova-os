#ifndef NOVA_EXT2_HPP
#define NOVA_EXT2_HPP

#include <cstdint>

namespace nova::ext2 {

void initialize();
bool read_sector(unsigned index, unsigned lba, void *buffer);

}

#endif
