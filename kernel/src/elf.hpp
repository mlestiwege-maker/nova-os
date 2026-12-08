#ifndef NOVA_ELF_HPP
#define NOVA_ELF_HPP

#include <cstdint>

namespace nova::elf {

bool load_executable(const void *image, std::size_t size);

}

#endif
