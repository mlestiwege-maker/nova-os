#ifndef NOVA_VMM_HPP
#define NOVA_VMM_HPP

#include <cstdint>

namespace nova::vmm {

// Map one physical device page into the existing HHDM as uncached memory.
bool map_mmio_page(std::uint64_t physical_address);

}

#endif
