#include "vmm.hpp"
#include "pmm.hpp"

#include <cstdint>

namespace {

constexpr std::uint64_t page_size = 4096;
constexpr std::uint64_t address_mask = 0x000FFFFFFFFFF000ULL;
constexpr std::uint64_t present = 1;
constexpr std::uint64_t writable = 2;
constexpr std::uint64_t huge_page = 1ULL << 7;
constexpr std::uint64_t write_through = 1ULL << 3;
constexpr std::uint64_t cache_disable = 1ULL << 4;

std::uint64_t read_cr3() {
    std::uint64_t value;
    asm volatile("mov %%cr3, %0" : "=r"(value));
    return value & address_mask;
}

std::uint64_t *table_from_physical(std::uint64_t physical) {
    return static_cast<std::uint64_t *>(nova::pmm::physical_to_virtual(physical));
}

}

namespace nova::vmm {

bool map_mmio_page(std::uint64_t physical_address) {
    if ((physical_address & (page_size - 1)) != 0) {
        return false;
    }

    void *virtual_address = pmm::physical_to_virtual(physical_address);
    if (virtual_address == nullptr) {
        return false;
    }
    const std::uint64_t virtual_bits =
        reinterpret_cast<std::uintptr_t>(virtual_address);
    const std::uint16_t indices[4] = {
        static_cast<std::uint16_t>((virtual_bits >> 39) & 0x1FF),
        static_cast<std::uint16_t>((virtual_bits >> 30) & 0x1FF),
        static_cast<std::uint16_t>((virtual_bits >> 21) & 0x1FF),
        static_cast<std::uint16_t>((virtual_bits >> 12) & 0x1FF)
    };

    std::uint64_t *table = table_from_physical(read_cr3());
    if (table == nullptr) {
        return false;
    }

    for (std::size_t level = 0; level < 3; ++level) {
        std::uint64_t &entry = table[indices[level]];
        if ((entry & present) == 0) {
            const std::uint64_t next_table = pmm::allocate_zeroed_page();
            if (next_table == 0) {
                return false;
            }
            entry = next_table | present | writable;
        } else if ((entry & huge_page) != 0) {
            // Splitting firmware-created 1 GiB or 2 MiB mappings is handled
            // by the full virtual memory manager, not this MMIO bootstrap.
            return false;
        }

        table = table_from_physical(entry & address_mask);
        if (table == nullptr) {
            return false;
        }
    }

    std::uint64_t &page_entry = table[indices[3]];
    if ((page_entry & present) != 0 &&
        (page_entry & address_mask) != physical_address) {
        return false;
    }

    page_entry = physical_address | present | writable |
                 write_through | cache_disable;
    asm volatile("invlpg (%0)" : : "r"(virtual_address) : "memory");
    return true;
}

}
