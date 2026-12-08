#ifndef NOVA_PMM_HPP
#define NOVA_PMM_HPP

#include <cstddef>
#include <cstdint>
#include <limine.h>

namespace nova::pmm {

constexpr std::uint64_t page_size = 4096;

// Initialize from the memory map returned by Limine. Usable RAM above the
// allocator's 64 GiB tracking limit is left untouched.
bool initialize(const limine_memmap_response *memory_map,
                std::uint64_t hhdm_offset);

// Return a physical page address, or 0 when no tracked page is free.
std::uint64_t allocate_page();

// Allocate a physical page and clear it through the Limine HHDM mapping.
std::uint64_t allocate_zeroed_page();

// Convert a tracked physical address to its HHDM virtual address.
void *physical_to_virtual(std::uint64_t physical_address);

// Release a page previously returned by allocate_page().
bool free_page(std::uint64_t physical_address);

std::uint64_t free_page_count();
std::uint64_t total_page_count();

}

#endif
