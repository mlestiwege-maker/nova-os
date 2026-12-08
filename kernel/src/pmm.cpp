#include "pmm.hpp"

namespace {

constexpr std::uint64_t max_physical_address = 64ULL * 1024 * 1024 * 1024;
constexpr std::size_t max_pages = max_physical_address / nova::pmm::page_size;
constexpr std::size_t bitmap_bytes = (max_pages + 7) / 8;

// One bit per 4 KiB frame. A set bit means unavailable or already allocated.
std::uint8_t allocation_bitmap[bitmap_bytes];
std::uint8_t managed_bitmap[bitmap_bytes];
std::uint64_t free_pages = 0;
std::uint64_t managed_pages = 0;
std::size_t search_start = 1; // Keep physical page zero unavailable.
bool ready = false;
std::uint64_t direct_map_offset = 0;

bool bit_is_set(std::size_t page) {
    return (allocation_bitmap[page / 8] & (1U << (page % 8))) != 0;
}

void set_bit(std::size_t page) {
    allocation_bitmap[page / 8] |= static_cast<std::uint8_t>(1U << (page % 8));
}

void clear_bit(std::size_t page) {
    allocation_bitmap[page / 8] &= static_cast<std::uint8_t>(~(1U << (page % 8)));
}

void mark_managed(std::size_t page) {
    managed_bitmap[page / 8] |= static_cast<std::uint8_t>(1U << (page % 8));
}

bool is_managed(std::size_t page) {
    return (managed_bitmap[page / 8] & (1U << (page % 8))) != 0;
}

}

namespace nova::pmm {

bool initialize(const limine_memmap_response *memory_map,
                std::uint64_t hhdm_offset) {
    if (memory_map == nullptr || memory_map->entries == nullptr || ready ||
        hhdm_offset == 0) {
        return false;
    }

    direct_map_offset = hhdm_offset;

    for (std::size_t i = 0; i < bitmap_bytes; ++i) {
        allocation_bitmap[i] = 0xFF;
        managed_bitmap[i] = 0;
    }

    free_pages = 0;
    managed_pages = 0;
    search_start = 1;

    for (std::uint64_t i = 0; i < memory_map->entry_count; ++i) {
        const limine_memmap_entry *entry = memory_map->entries[i];
        if (entry == nullptr || entry->type != LIMINE_MEMMAP_USABLE || entry->length == 0) {
            continue;
        }

        // Round inward so only complete pages wholly contained in usable RAM
        // can be handed out.
        std::uint64_t first = (entry->base + page_size - 1) / page_size;
        std::uint64_t end_address = entry->base + entry->length;
        if (end_address < entry->base || entry->base >= max_physical_address) {
            continue;
        }
        if (end_address > max_physical_address) {
            end_address = max_physical_address;
        }
        const std::uint64_t end = end_address / page_size;
        if (first >= end) {
            continue;
        }

        if (first >= max_pages) {
            continue;
        }
        for (std::uint64_t page = first; page < end; ++page) {
            const auto index = static_cast<std::size_t>(page);
            if (bit_is_set(index)) {
                clear_bit(index);
                mark_managed(index);
                ++free_pages;
                ++managed_pages;
            }
        }
    }

    // Reserve the null physical page even if the firmware reports it usable.
    if (!bit_is_set(0)) {
        set_bit(0);
        --free_pages;
        --managed_pages;
    }

    ready = managed_pages != 0;
    return ready;
}

std::uint64_t allocate_page() {
    if (!ready || free_pages == 0) {
        return 0;
    }

    for (std::size_t page = search_start; page < max_pages; ++page) {
        if (!bit_is_set(page)) {
            set_bit(page);
            --free_pages;
            search_start = page + 1;
            return page * page_size;
        }
    }

    // Pages freed below the cursor become candidates on the next scan.
    for (std::size_t page = 1; page < search_start; ++page) {
        if (!bit_is_set(page)) {
            set_bit(page);
            --free_pages;
            search_start = page + 1;
            return page * page_size;
        }
    }

    return 0;
}

void *physical_to_virtual(std::uint64_t address) {
    if (!ready || address >= max_physical_address ||
        address > UINT64_MAX - direct_map_offset) {
        return nullptr;
    }
    return reinterpret_cast<void *>(direct_map_offset + address);
}

std::uint64_t allocate_zeroed_page() {
    const std::uint64_t physical_address = allocate_page();
    if (physical_address == 0) {
        return 0;
    }

    auto *bytes = static_cast<volatile std::uint8_t *>(
        physical_to_virtual(physical_address));
    if (bytes == nullptr) {
        free_page(physical_address);
        return 0;
    }

    for (std::uint64_t i = 0; i < page_size; ++i) {
        bytes[i] = 0;
    }
    return physical_address;
}

bool free_page(std::uint64_t address) {
    if (!ready || address == 0 || address % page_size != 0 ||
        address >= max_physical_address) {
        return false;
    }

    const auto page = static_cast<std::size_t>(address / page_size);
    if (!is_managed(page) || !bit_is_set(page)) {
        return false;
    }
    clear_bit(page);
    ++free_pages;
    if (page < search_start) {
        search_start = page;
    }
    return true;
}

std::uint64_t free_page_count() {
    return free_pages;
}

std::uint64_t total_page_count() {
    return managed_pages;
}

}
